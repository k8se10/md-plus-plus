#include "lessons.h"

#include <algorithm>
#include <functional>
#include <optional>
#include <regex>

#include "../convert/formats.h"
#include "../markdown/gfm.h"
#include "../markup/document_tree.h"
#include "../markup/xml.h"
#include "../mdp/document_type.h"
#include "data_text.h"

namespace mdpp::learn {
namespace {

using convert::Format;
using convert::Node;

constexpr std::size_t kMostText = 100000;

std::optional<Format> FormatOf(Subject subject) {
    switch (subject) {
    case Subject::BBCode: return Format::BBCode;
    case Subject::MediaWiki: return Format::MediaWiki;
    case Subject::Textile: return Format::Textile;
    case Subject::ReStructuredText: return Format::ReStructuredText;
    default: return {};
    }
}

bool IsData(Subject subject) { return subject == Subject::Json || subject == Subject::Yaml || subject == Subject::Ini || subject == Subject::Xml; }

Data DataOf(Subject subject, std::string_view text) {
    return subject == Subject::Json ? ReadJson(text) : subject == Subject::Yaml ? ReadYaml(text) : subject == Subject::Ini ? ReadIni(text) : ReadXmlData(text);
}

// As the page shows it, other languages in the middle of the text included.
std::string AsMdp(const Course& course, std::string_view text) {
    if (const auto format = FormatOf(course.subject)) return convert::ToMdp(text, *format).text;
    std::string mdp(text);
    if (const auto edit = mdp::StateVersion(mdp, "\n")) mdp.replace(edit->begin, edit->end - edit->begin, edit->text);
    return mdp;
}

Node TreeOf(const Course& course, std::string_view text) {
    if (course.subject == Subject::Html || course.subject == Subject::Css) return convert::ParseHtml(text);
    return convert::ParseHtml(convert::FromMdp(AsMdp(course, text), Format::Html).text);
}

Node FromXml(const convert::XmlNode& xml, int depth = 0) {
    Node node;
    node.tag = xml.name == "!" ? "" : xml.name;
    node.text = xml.name.empty() ? xml.text : "";
    node.attributes = xml.attributes;
    for (const convert::XmlNode& child : xml.children) {
        if (depth < convert::kMaxDepth) node.children.push_back(FromXml(child, depth + 1));
    }
    return node;
}

// --- Finding elements --------------------------------------------------------------

struct Step { // "a[href=x]"
    std::string tag, attribute, value;
    bool exact = false;
};

std::vector<Step> StepsOf(const std::string& path) {
    std::vector<Step> steps;
    for (std::size_t at = 0; at < path.size();) {
        const std::size_t end = std::min(path.find(' ', at), path.size());
        std::string word = path.substr(at, end - at);
        at = end + 1;
        Step step;
        if (const std::size_t open = word.find('['); open != std::string::npos) {
            step.attribute = word.substr(open + 1, word.size() - open - 2);
            if (const std::size_t equals = step.attribute.find('='); equals != std::string::npos) {
                step.exact = true;
                step.value = step.attribute.substr(equals + 1);
                step.attribute.resize(equals);
            }
            word.resize(open);
        }
        step.tag = word;
        steps.push_back(std::move(step));
    }
    return steps;
}

bool Fits(const Node& node, const Step& step) {
    if (node.tag.empty() || (!step.tag.empty() && node.tag != step.tag)) return false;
    if (step.attribute.empty()) return true;
    const bool there = std::ranges::any_of(node.attributes, [&](const auto& each) { return each.first == step.attribute; });
    const std::string_view value = node.Attribute(step.attribute);
    return there && (step.exact ? value == step.value : step.attribute == "checked" || !convert::Trim(value).empty());
}

void Collect(const Node& node, const std::vector<Step>& steps, std::size_t at, std::vector<const Node*>& found) {
    const bool fits = at < steps.size() && Fits(node, steps[at]);
    if (fits && at + 1 == steps.size()) found.push_back(&node);
    for (const Node& child : node.children) Collect(child, steps, fits && at + 1 < steps.size() ? at + 1 : at, found);
}

std::vector<const Node*> Find(const Node& tree, const std::string& path) {
    std::vector<const Node*> found;
    Collect(tree, StepsOf(path), 0, found);
    return found;
}

bool HasContent(const Node& node) {
    static constexpr std::string_view kEmpty[] = {"img", "hr", "br", "input", "rect", "circle", "ellipse", "line", "path", "animate", "animateTransform"};
    return std::ranges::find(kEmpty, node.tag) != std::end(kEmpty) || !convert::Trim(convert::PlainText(node)).empty();
}

std::string LowerAscii(std::string text) {
    for (char& c : text) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return text;
}

int CountIn(const Node& tree, const Need& need) {
    return static_cast<int>(std::ranges::count_if(Find(tree, need.what), [&](const Node* node) {
        return HasContent(*node) && (need.more.empty() || LowerAscii(convert::PlainText(*node)).find(need.more) != std::string::npos);
    }));
}

bool AnyLook(const Node& node, const Need& need) {
    if (!node.tag.empty() && !convert::StyleValue(node, need.what).empty() && !convert::Trim(convert::PlainText(node)).empty()) return true;
    return std::ranges::any_of(node.children, [&](const Node& child) { return AnyLook(child, need); });
}

// --- Style sheets ------------------------------------------------------------------

bool HasRule(std::string_view html, const Need& need) {
    const std::string text = LowerAscii(std::string(html));
    std::size_t at = text.find("<style");
    if (at == std::string::npos || (at = text.find('>', at)) == std::string::npos) return false;
    std::string sheet = text.substr(at + 1, std::min(text.find("</style", at), text.size()) - at - 1);
    for (std::size_t open; (open = sheet.find("/*")) != std::string::npos;) {
        const std::size_t end = sheet.find("*/", open + 2);
        sheet.erase(open, end == std::string::npos ? end : end + 2 - open);
    }
    int found = 0;
    for (std::size_t from = 0; from < sheet.size();) {
        const std::size_t open = sheet.find('{', from), close = sheet.find('}', from);
        if (open == std::string::npos || close == std::string::npos || close < open) break;
        const std::string_view selector = convert::Trim(std::string_view(sheet).substr(from, open - from));
        std::string_view body = std::string_view(sheet).substr(open + 1, close - open - 1);
        from = close + 1;
        if (selector != need.what || body.find('{') != std::string_view::npos) continue;
        while (!body.empty()) {
            const std::size_t end = std::min(body.find(';'), body.size()), colon = body.find(':');
            if (colon < end && convert::Trim(body.substr(0, colon)) == need.more && !convert::Trim(body.substr(colon + 1, end - colon - 1)).empty()) ++found;
            body.remove_prefix(std::min(end + 1, body.size()));
        }
    }
    return found >= need.count;
}

// --- Patterns ----------------------------------------------------------------------

struct Match {
    std::size_t begin, end;
};
struct Search {
    std::string pattern;
    std::vector<std::string> lines;
    std::vector<std::vector<Match>> matches; // In each line.
    std::string problem;
};

// The same rules as the Find bar. Lines are short and few, so no pattern can take long.
Search SearchIn(std::string_view text) {
    constexpr std::size_t kLines = 20, kLongest = 80;
    Search search;
    search.lines = convert::Lines(text);
    if (!search.lines.empty()) {
        search.pattern = search.lines[0].substr(0, kLongest);
        search.lines.erase(search.lines.begin());
    }
    if (search.lines.size() > kLines) search.lines.resize(kLines);
    search.matches.resize(search.lines.size());
    if (search.pattern.empty()) {
        search.problem = "The first line is empty. Write there what to look for.";
        return search;
    }
    try {
        const std::regex pattern(search.pattern, std::regex::ECMAScript);
        for (std::size_t i = 0; i < search.lines.size(); ++i) {
            std::string& line = search.lines[i];
            if (line.size() > kLongest) line.resize(kLongest);
            for (std::sregex_iterator each(line.begin(), line.end(), pattern), end; each != end; ++each) {
                if (each->length() > 0) search.matches[i].push_back({static_cast<std::size_t>(each->position()), static_cast<std::size_t>(each->position() + each->length())});
            }
        }
    } catch (const std::regex_error&) {
        for (auto& each : search.matches) each.clear();
        search.problem = "This is not a complete pattern yet. A bracket may be missing.";
    }
    return search;
}

// A browser forgives a missing </b>, but whoever learns to write it should not be told
// that all is well in the middle of a word.
bool Closed(const std::string& html, const std::string& path) {
    const std::string text = LowerAscii(html);
    return std::ranges::all_of(StepsOf(path), [&](const Step& step) {
        if (step.tag.empty() || convert::IsVoid(step.tag)) return true;
        int open = 0, close = 0;
        for (std::size_t at = 0; (at = text.find(step.tag, at)) != std::string::npos; at += step.tag.size()) {
            const char after = at + step.tag.size() < text.size() ? text[at + step.tag.size()] : ' ';
            if (after != '>' && after != ' ' && after != '\n') continue;
            if (at > 0 && text[at - 1] == '<') ++open;
            else if (at > 1 && text[at - 1] == '/' && text[at - 2] == '<') ++close;
        }
        return open == close;
    });
}

std::string FoundBy(const Search& search) {
    std::string found;
    for (std::size_t i = 0; i < search.lines.size(); ++i) {
        for (const Match& each : search.matches[i]) found += (found.empty() ? "" : "|") + search.lines[i].substr(each.begin, each.end - each.begin);
    }
    return found;
}

// Patterns of our own, over what the learner typed.
bool Matches(const std::string& text, const std::string& pattern) {
    try {
        return std::regex_search(text, std::regex(pattern, std::regex::ECMAScript));
    } catch (const std::regex_error&) { // Too much text to search.
        return false;
    }
}

std::string FenceOf(const std::string& text, const std::string& kind) {
    for (const auto& fence : markdown::MapCode(text).fences) {
        if (fence.info == kind || fence.info.starts_with(kind + " ")) return fence.literal;
    }
    return {};
}

std::string Plain(std::string_view text) { // Without Windows' line endings.
    std::string plain(text.substr(0, kMostText));
    std::erase(plain, '\r');
    return plain;
}

std::string Cell(std::string_view text) {
    std::string cell = convert::EscapeHtml(text);
    std::ranges::replace(cell, '\n', ' ');
    return cell;
}

} // namespace

const Course* CourseNamed(std::string_view id) {
    const auto found = std::ranges::find_if(Courses(), [&](const Course& each) { return id == each.id; });
    return found == Courses().end() ? nullptr : &*found;
}

std::string Beginning(const Task& task, std::string_view before) {
    if (!task.start.empty()) return task.start;
    std::string text(before);
    while (text.ends_with('\n') || text.ends_with(' ')) text.pop_back();
    return text.empty() ? text : text + "\n\n";
}

std::string Solved(const Task& task, std::string_view beginning) { return task.start.empty() ? std::string(beginning) + task.answer : task.answer; }

bool Done(const Course& course, const Task& task, std::string_view given) {
    if (given.size() > kMostText) return false;
    const std::string text = Plain(given);
    std::optional<Node> tree; // Made once, and only if something asks for it.
    const auto page = [&]() -> const Node& { return tree ? *tree : tree.emplace(TreeOf(course, text)); };
    return std::ranges::all_of(task.needs, [&](const Need& need) {
        switch (need.kind) {
        case Need::Kind::Element: return (course.subject != Subject::Html || Closed(text, need.what)) && CountIn(page(), need) >= need.count;
        case Need::Kind::Look: return AnyLook(page(), need);
        case Need::Kind::Rule: return HasRule(text, need);
        case Need::Kind::Drawn: {
            const auto drawing = convert::ParseXml(convert::Trim(FenceOf(text, "mdp-svg")));
            return drawing && CountIn(FromXml(*drawing), need) >= need.count;
        }
        case Need::Kind::Fence: return Matches(FenceOf(text, need.what), need.more);
        case Need::Kind::Source: return Matches(text, need.what);
        case Need::Kind::Value: {
            const Data data = DataOf(course.subject, text);
            return std::ranges::any_of(data.entries, [&](const Entry& each) { return each.path == need.what && (need.more.empty() ? each.value != "\"\"" && each.value != "null" : each.value == need.more); });
        }
        case Need::Kind::Finds: return FoundBy(SearchIn(text)) == need.what;
        }
        return false;
    });
}

Page PageOf(const Course& course, std::string_view given) {
    const std::string text = Plain(given);
    if (course.subject == Subject::Html || course.subject == Subject::Css) return {"<style>body { margin: 16px }</style>" + text, true};
    if (course.subject == Subject::Patterns) {
        const Search search = SearchIn(text);
        std::size_t count = 0;
        std::string lines;
        for (std::size_t i = 0; i < search.lines.size(); ++i) {
            std::size_t at = 0;
            for (const Match& each : search.matches[i]) {
                lines += convert::EscapeHtml(search.lines[i].substr(at, each.begin - at)) + "<mark>" + convert::EscapeHtml(search.lines[i].substr(each.begin, each.end - each.begin)) + "</mark>";
                at = each.end;
                ++count;
            }
            lines += convert::EscapeHtml(search.lines[i].substr(at)) + "\n";
        }
        const std::string title = !search.problem.empty() ? search.problem : count == 0 ? "Nothing found yet" : "Found " + std::to_string(count);
        return {"### " + title + "\n\n<pre>" + lines + "</pre>\n"};
    }
    if (IsData(course.subject)) {
        const Data data = DataOf(course.subject, text);
        if (!data.problem.empty()) return {"### Not quite yet\n\n<p>" + Cell(data.problem) + "</p>\n"};
        std::string page = "### What a program reads\n\n<table><tr><th>Name</th><th>Value</th></tr>";
        for (const Entry& each : data.entries) page += "<tr><td>" + Cell(each.path) + "</td><td><code>" + Cell(each.value) + "</code></td></tr>";
        return {page + "</table>\n"};
    }
    return {AsMdp(course, text)};
}

} // namespace mdpp::learn
