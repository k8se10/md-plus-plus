// BBCode, as used by phpBB, vBulletin, XenForo and Steam.
#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>

#include "formats.h"

namespace mdpp::convert {
namespace {

const std::map<std::string, std::string, std::less<>> kSimple = {
    {"b", "b"}, {"i", "i"}, {"u", "u"}, {"s", "s"}, {"strike", "s"}, {"sub", "sub"}, {"sup", "sup"}, {"center", "div"}, {"left", "div"},
    {"right", "div"}, {"justify", "div"}, {"h1", "h1"}, {"h2", "h2"}, {"h3", "h3"}, {"h4", "h4"}, {"h5", "h5"}, {"h6", "h6"}, {"table", "table"},
    {"tr", "tr"}, {"td", "td"}, {"th", "th"}, {"list", "ul"}, {"ul", "ul"}, {"ol", "ol"}, {"li", "li"}, {"*", "li"}, {"quote", "blockquote"},
    {"spoiler", "details"}, {"color", "span"}, {"size", "span"}, {"font", "span"}, {"highlight", "span"}, {"url", "a"}, {"email", "a"},
    {"code", "pre"}, {"noparse", ""}, {"icode", "code"}, {"img", "img"}, {"hr", "hr"}, {"heading", "h2"}, {"plain", ""},
};

// 1 to 7 are the old HTML sizes, and what most forums, Nexus Mods too, understand.
constexpr int kForumSizes[] = {10, 13, 16, 18, 24, 32, 48};

constexpr std::size_t kMaxTagLength = 2000; // Also keeps "[b[b[b" from taking quadratic time.

struct Tag {
    std::string name;
    std::string value; // After "=".
    std::map<std::string, std::string> options;
    bool closing = false;
    std::size_t end = 0; // Just past the "]".
};

bool ParseTag(std::string_view text, std::size_t at, Tag& tag) {
    std::size_t i = at + 1;
    tag = {};
    if (i < text.size() && text[i] == '/') tag.closing = true, ++i;
    const std::size_t begin = i;
    while (i < text.size() && i - begin < 12 && (isalnum(static_cast<unsigned char>(text[i])) || text[i] == '*')) ++i;
    tag.name = Lower(text.substr(begin, i - begin));
    if (!kSimple.contains(tag.name) || i >= text.size()) return false;
    std::size_t end = text.substr(i, kMaxTagLength).find(']');
    if (end != std::string_view::npos) end += i;
    if (end == std::string_view::npos || text.substr(i, end - i).find_first_of("\r\n") != std::string_view::npos) return false;
    std::string_view rest = text.substr(i, end - i);
    tag.end = end + 1;
    if (rest.starts_with('=')) {
        rest = Trim(rest.substr(1));
        if (rest.size() > 1 && (rest[0] == '"' || rest[0] == '\'')) rest = rest.substr(1, rest.find(rest[0], 1) - 1);
        else if (tag.name == "quote") rest = rest.substr(0, rest.find_first_of(";,"));
        tag.value = rest;
    } else if (!rest.empty()) {
        if (rest[0] != ' ') return false;
        while (!(rest = Trim(rest)).empty()) { // name=value pairs.
            const std::size_t equals = rest.find('=');
            if (equals == std::string_view::npos) break;
            const std::string key = Lower(rest.substr(0, equals));
            rest.remove_prefix(equals + 1);
            const bool quoted = !rest.empty() && rest[0] == '"';
            const std::size_t stop = std::min(quoted ? rest.find('"', 1) : rest.find(' '), rest.size());
            tag.options[key] = rest.substr(quoted ? 1 : 0, stop - (quoted ? 1 : 0));
            rest.remove_prefix(std::min(stop + (quoted ? 1 : 0), rest.size()));
        }
    }
    return true;
}

Node Make(const Tag& tag) {
    Node node = Node::Element(kSimple.at(tag.name));
    const std::string& value = tag.value;
    if (tag.name == "center" || tag.name == "left" || tag.name == "right" || tag.name == "justify") node.Set("align", tag.name);
    else if (tag.name == "color") node.Set("style", "color:" + value);
    else if (tag.name == "highlight") node.Set("style", "background-color:" + (value.empty() ? "yellow" : value));
    else if (tag.name == "font") node.Set("style", "font-family:" + value);
    else if (tag.name == "size") {
        // phpBB uses percentages; others pixels.
        const int number = std::atoi(value.c_str());
        const bool plain = value.find_first_not_of("0123456789") == std::string::npos;
        node.Set("style", "font-size:" + (plain && number >= 1 && number <= 7 ? std::to_string(kForumSizes[number - 1]) + "px"
                                          : plain && number >= 50 ? value + "%" : plain ? value + "px" : value));
    } else if (tag.name == "url") node.Set("href", value);
    else if (tag.name == "email") node.Set("href", value.empty() ? value : "mailto:" + value);
    else if (tag.name == "list" && !value.empty()) node.tag = "ol";
    else if (tag.name == "spoiler") node.children.push_back(Node::Element("summary", {Node::Text(value.empty() ? "Spoiler" : value)}));
    else if (tag.name == "quote" && !value.empty()) {
        node.children.push_back(Node::Element("p", {Node::Element("b", {Node::Text(value + " wrote:")})}));
    } else if (tag.name == "code" && !value.empty()) node.Set("lang", Lower(value));
    return node;
}

void AddText(Node& parent, std::string_view text) {
    // Between the parts of a list or table, line breaks are only layout.
    const bool structure = parent.Is("ul") || parent.Is("ol") || parent.Is("table") || parent.Is("tr");
    if (structure && Trim(text).empty()) return;
    const std::vector<std::string> lines = Lines(text);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i) parent.children.push_back(Node::Element("br"));
        if (!lines[i].empty()) parent.children.push_back(Node::Text(lines[i]));
    }
    if (!text.empty() && (text.back() == '\n' || text.back() == '\r')) parent.children.push_back(Node::Element("br"));
}

class Writer {
public:
    explicit Writer(Report& report) : report_(report) {}

    std::string Blocks(const std::vector<Node>& nodes) {
        std::string out, run;
        const auto flush = [&] {
            const std::string_view text = Trim(run);
            if (!text.empty()) out.append(out.empty() ? "" : "\n\n").append(text);
            run.clear();
        };
        for (const Node& node : nodes) {
            if (IsBlock(node.tag)) {
                flush();
                const std::string block = Block(node);
                if (!block.empty()) out += (out.empty() ? "" : "\n\n") + block;
            } else {
                Inline(node, run);
            }
        }
        flush();
        return out;
    }

private:
    std::string Block(const Node& node) {
        const std::string& tag = node.tag;
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
            // Few forums have heading tags; size and bold work everywhere.
            constexpr const char* kSizes[] = {"6", "5", "4", "4", "3", "3"};
            report_.Add("headings became large bold text");
            return std::string("[size=") + kSizes[tag[1] - '1'] + "][b]" + Blocks(node.children) + "[/b][/size]";
        }
        if (tag == "hr") return "[hr]";
        if (tag == "pre") {
            std::string code = PlainText(node);
            while (code.ends_with('\n')) code.pop_back();
            ReportCode(node, report_);
            return "[code]\n" + code + "\n[/code]";
        }
        if (tag == "blockquote") return "[quote]\n" + Blocks(node.children) + "\n[/quote]";
        if (tag == "ul" || tag == "ol") {
            std::string out = tag == "ul" ? "[list]" : "[list=1]";
            for (const Node& item : node.children) {
                if (!item.tag.empty()) out += "\n[*]" + Blocks(item.children);
            }
            return out + "\n[/list]";
        }
        if (tag == "table" || tag == "thead" || tag == "tbody" || tag == "tr") {
            const bool group = tag == "thead" || tag == "tbody";
            std::string out = group ? "" : "[" + tag + "]";
            for (const Node& child : node.children) {
                if (child.Is("td") || child.Is("th")) out += "[" + child.tag + "]" + Blocks(child.children) + "[/" + child.tag + "]";
                else if (IsBlock(child.tag)) out += (tag == "tr" || out.empty() ? "" : "\n") + Block(child);
            }
            return group ? out : out + (tag == "table" ? "\n[/table]" : "[/tr]");
        }
        if (tag == "details") {
            std::string title;
            std::vector<Node> body;
            for (const Node& child : node.children) {
                if (child.Is("summary")) title = Trim(PlainText(child));
                else body.push_back(child);
            }
            return "[spoiler" + (title.empty() || title == "Spoiler" ? "" : "=" + title) + "]" + Blocks(body) + "[/spoiler]";
        }
        const std::string inner = Blocks(node.children);
        const std::string align = Lower(node.Attribute("align"));
        if (!inner.empty() && (align == "center" || align == "right" || align == "justify")) return "[" + align + "]" + inner + "[/" + align + "]";
        return inner;
    }

    void Inline(const Node& node, std::string& out) {
        if (node.tag.empty()) {
            bool space = !out.empty() && (out.back() == ' ' || out.back() == '\n');
            for (const char c : node.text) {
                const bool blank = c == ' ' || c == '\n' || c == '\r' || c == '\t';
                if (!blank || !space) out += blank ? ' ' : c;
                space = blank;
            }
            return;
        }
        if (node.Is("br")) {
            out += '\n';
            return;
        }
        if (node.Is("img")) {
            ReportAddress(node.Attribute("src"), true, report_);
            if (!Trim(node.Attribute("alt")).empty()) report_.Add("descriptions of pictures were left out");
            out += "[img]" + std::string(node.Attribute("src")) + "[/img]";
            return;
        }
        if (node.Is("input")) {
            const bool checked = std::ranges::any_of(node.attributes, [](const auto& a) { return a.first == "checked"; });
            out += checked ? "[x] " : "[ ] ";
            report_.Add("checkboxes became text");
            return;
        }
        std::string inner;
        for (const Node& child : node.children) {
            if (IsBlock(child.tag)) inner += Block(child);
            else Inline(child, inner);
        }
        if (Trim(inner).empty()) {
            out += inner;
            return;
        }
        static const std::map<std::string, std::string, std::less<>> kTags = {
            {"b", "b"}, {"strong", "b"}, {"i", "i"}, {"em", "i"}, {"u", "u"}, {"ins", "u"}, {"s", "s"}, {"del", "s"}, {"sub", "sub"}, {"sup", "sup"}};
        if (const auto found = kTags.find(node.tag); found != kTags.end()) {
            out += "[" + found->second + "]" + inner + "[/" + found->second + "]";
            return;
        }
        if (node.Is("code") || node.Is("kbd")) {
            out += "[font=monospace]" + inner + "[/font]";
            return;
        }
        if (node.Is("a") && !node.Attribute("href").empty()) {
            ReportAddress(node.Attribute("href"), false, report_);
            out += "[url=" + std::string(node.Attribute("href")) + "]" + inner + "[/url]";
            return;
        }
        std::string open, close;
        const auto style = [&](const char* property, const std::string& name, bool number) {
            std::string value = StyleValue(node, property);
            if (value.empty()) return;
            if (number) {
                const double given = std::atof(value.c_str()), pixels = value.ends_with("pt") ? given * 4 / 3 : value.ends_with("em") ? given * 16 : value.ends_with('%') ? given * 0.16 : given;
                const auto nearest = std::ranges::min_element(kForumSizes, {}, [&](int each) { return std::abs(each - pixels); });
                value = std::to_string(nearest - std::begin(kForumSizes) + 1);
                if (*nearest != pixels) report_.Add("text sizes became the nearest of the seven that forums have");
            }
            open += "[" + name + "=" + value + "]";
            close = "[/" + name + "]" + close;
        };
        style("color", "color", false);
        style("font-size", "size", true);
        style("font-family", "font", false);
        style("background-color", "highlight", false);
        out += open + inner + close;
    }

    Report& report_;
};

} // namespace

Node ReadBBCode(std::string_view source) {
    // Tags only count if they are closed later; anything else is just text.
    std::map<std::string, std::size_t, std::less<>> lastClose;
    Tag tag;
    for (std::size_t at = 0; (at = source.find("[/", at)) != std::string_view::npos; ++at) {
        if (ParseTag(source, at, tag)) lastClose[tag.name] = at;
    }
    std::vector<Node> open;
    std::vector<std::string> names;
    open.push_back(Node::Element("body"));
    names.emplace_back();
    const auto close = [&] {
        Node done = std::move(open.back());
        open.pop_back();
        names.pop_back();
        open.back().children.push_back(std::move(done));
    };
    std::size_t text = 0, at = 0;
    const auto flush = [&](std::size_t end) { AddText(open.back(), source.substr(text, end - text)); };
    while ((at = source.find('[', at)) != std::string_view::npos) {
        if (!ParseTag(source, at, tag)) {
            ++at;
            continue;
        }
        const bool single = tag.name == "hr" || tag.name == "*";
        if (!tag.closing && !single && !(lastClose.contains(tag.name) && lastClose[tag.name] >= tag.end)) {
            ++at;
            continue;
        }
        if (tag.closing) {
            auto match = std::ranges::find(names.rbegin(), names.rend(), tag.name);
            if (match == names.rend()) {
                ++at;
                continue;
            }
            flush(at);
            const auto keep = static_cast<std::size_t>(names.rend() - match) - 1;
            while (open.size() > keep) close();
            at = text = tag.end;
            continue;
        }
        flush(at);
        at = text = tag.end;
        if (tag.name == "hr") {
            open.back().children.push_back(Node::Element("hr"));
            continue;
        }
        if (tag.name == "*") {
            const auto list = std::ranges::find_if(names.rbegin(), names.rend(), [](const std::string& n) { return n == "list" || n == "ul" || n == "ol"; });
            if (list == names.rend()) {
                AddText(open.back(), "[*]");
                continue;
            }
            const auto keep = static_cast<std::size_t>(names.rend() - list);
            while (open.size() > keep) close();
        }
        const bool verbatim = tag.name == "code" || tag.name == "icode" || tag.name == "noparse" || tag.name == "plain" || tag.name == "img" ||
                              ((tag.name == "url" || tag.name == "email") && tag.value.empty());
        if (verbatim) {
            Tag end;
            std::size_t stop = at;
            while ((stop = source.find("[/", stop)) != std::string_view::npos && !(ParseTag(source, stop, end) && end.name == tag.name)) ++stop;
            if (stop == std::string_view::npos) continue;
            const std::string inner(source.substr(at, stop - at));
            at = text = end.end;
            Node node = Make(tag);
            if (tag.name == "noparse" || tag.name == "plain") {
                AddText(open.back(), inner);
                continue;
            }
            if (tag.name == "img") {
                node.Set("src", std::string(Trim(inner))).Set("alt", tag.options["alt"]);
                for (const char* key : {"width", "height"}) {
                    if (!tag.options[key].empty()) node.Set(key, tag.options[key]);
                }
                if (const std::size_t x = tag.value.find('x'); x != std::string::npos) node.Set("width", tag.value.substr(0, x)).Set("height", tag.value.substr(x + 1));
            } else if (tag.name == "code") {
                std::string code = inner;
                if (code.starts_with("\r\n")) code.erase(0, 2);
                else if (code.starts_with('\n')) code.erase(0, 1);
                node.children.push_back(Node::Text(code));
            } else {
                if (tag.name != "icode") node.attributes = {{"href", (tag.name == "email" ? "mailto:" : "") + std::string(Trim(inner))}};
                node.children.push_back(Node::Text(inner));
            }
            open.back().children.push_back(std::move(node));
            continue;
        }
        if (open.size() >= static_cast<std::size_t>(kMaxDepth)) continue;
        open.push_back(Make(tag));
        names.push_back(tag.name);
    }
    flush(source.size());
    while (open.size() > 1) close();
    return std::move(open.front());
}

std::string WriteBBCode(const Node& document, Report& report) {
    const std::string text = Writer(report).Blocks(document.children);
    return text.empty() ? text : text + "\n";
}

} // namespace mdpp::convert
