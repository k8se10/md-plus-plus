// SPDX-License-Identifier: MIT
#include "mdp_to_markdown.h"

#include "../mdp/document_type.h"
#include "../mdp/version.h"

#include <algorithm>
#include <cstddef>
#include <map>
#include <set>
#include <utility>

#include "../markdown/gfm.h"
#include "../markup/markup.h"
#include "../markup/mixed.h"

namespace mdpp::convert {
namespace {

using markdown::CodeMap;
using markdown::MapCode;

constexpr std::string_view kBom = "\xEF\xBB\xBF";
constexpr std::string_view kOpen = "<!--mdp";
constexpr std::string_view kClose = "<!--/mdp-->";
constexpr std::string_view kEnd = "-->";
constexpr std::string_view kScheme = "mdp:";

struct Mark {
    std::size_t begin = 0; // Everything removed, including a whole line.
    std::size_t end = 0;
    std::size_t tag = 0;   // Where the comment itself starts.
    std::string_view attributes;
    bool closing = false;
    bool wholeLine = false;
    std::string_view lineEnding; // Kept when a whole-line mark must stay blank.
    std::size_t strippedAt = 0;
    bool isCode = false;
    std::string replacement;
};

bool IsBlank(char c) { return c == ' ' || c == '\t'; }
bool IsEol(char c) { return c == '\n' || c == '\r'; }

std::vector<Mark> FindMarks(std::string_view text) {
    std::vector<Mark> marks;
    std::size_t at = 0;
    while ((at = text.find("<!--", at)) != std::string_view::npos) {
        Mark mark;
        std::size_t end;
        if (text.substr(at).starts_with(kClose)) {
            mark.closing = true;
            end = at + kClose.size();
        } else if (text.substr(at).starts_with(kOpen)) {
            const std::size_t inner = at + kOpen.size();
            // Stopping at the next "<" keeps this linear for repeated openers.
            std::size_t close = inner;
            while (close < text.size() && std::string_view("\r\n`<").find(text[close]) == std::string_view::npos &&
                   !text.substr(close).starts_with(kEnd)) {
                ++close;
            }
            if (!text.substr(close).starts_with(kEnd) || (close != inner && !IsBlank(text[inner]))) {
                at = inner;
                continue;
            }
            mark.attributes = text.substr(inner, close - inner);
            end = close + kEnd.size();
        } else {
            at += 4;
            continue;
        }
        mark.tag = mark.begin = at;
        mark.end = end;

        std::size_t lineBegin = at, lineEnd = end;
        while (lineBegin > 0 && IsBlank(text[lineBegin - 1])) --lineBegin;
        while (lineEnd < text.size() && IsBlank(text[lineEnd])) ++lineEnd;
        if ((lineBegin == 0 || IsEol(text[lineBegin - 1])) && (lineEnd == text.size() || IsEol(text[lineEnd]))) {
            const std::size_t eol = lineEnd;
            if (lineEnd < text.size()) {
                lineEnd += text.substr(lineEnd).starts_with("\r\n") ? 2 : 1;
            }
            mark.wholeLine = true;
            mark.begin = lineBegin;
            mark.end = lineEnd;
            mark.lineEnding = text.substr(eol, lineEnd - eol);
        }
        marks.push_back(mark);
        at = end;
    }
    return marks;
}

bool EndsWithBlankLine(std::string_view text) {
    if (text.empty()) return true;
    if (!IsEol(text.back())) return false;
    text.remove_suffix(text.ends_with("\r\n") ? 2 : 1);
    while (!text.empty() && IsBlank(text.back())) text.remove_suffix(1);
    return text.empty() || IsEol(text.back());
}

bool StartsWithBlankLine(std::string_view text) {
    std::size_t i = 0;
    while (i < text.size() && IsBlank(text[i])) ++i;
    return i == text.size() || IsEol(text[i]);
}

template <typename Replace>
std::string RemoveMarks(std::string_view text, std::vector<Mark>& marks, Replace replace) {
    std::string out;
    out.reserve(text.size());
    std::size_t from = 0;
    for (Mark& mark : marks) {
        out.append(text, from, mark.begin - from);
        mark.strippedAt = out.size();
        if (const std::string* kept = replace(mark)) {
            out += *kept;
        } else if (mark.wholeLine && !EndsWithBlankLine(out) && !StartsWithBlankLine(text.substr(mark.end))) {
            out += mark.lineEnding; // Still separates the lines around it.
        } else if (!mark.wholeLine && !out.empty() && mark.end < text.size() && out.back() == text[mark.end] &&
                   std::string_view("`*_~").find(out.back()) != std::string_view::npos) {
            out += "<!-- -->"; // Joining two delimiter runs would change their meaning.
        }
        from = mark.end;
    }
    out.append(text, from);
    return out;
}

// --- Styling ---------------------------------------------------------------

bool AllOf(std::string_view s, std::string_view extra) {
    return !s.empty() && s.size() <= 60 && std::all_of(s.begin(), s.end(), [&](char c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
               extra.find(c) != std::string_view::npos;
    });
}

// Only values that cannot break out of a style attribute or load anything.
std::string ToCss(const std::string& key, const std::string& value) {
    if (key == "color" || key == "background") {
        const bool hex = value.starts_with('#') && AllOf(std::string_view(value).substr(1), "");
        if (!hex && !AllOf(value, "")) return {};
        return (key == "color" ? "color:" : "background-color:") + value + ";";
    }
    if (key == "size") {
        if (value.empty() || value.size() > 3 || value.find_first_not_of("0123456789") != std::string::npos) return {};
        const int size = std::stoi(value);
        return size >= 6 && size <= 200 ? "font-size:" + value + "px;" : std::string{};
    }
    if (key == "font") { // Fonts have names in every script. Without brackets, quotes or a backslash it stays a name.
        const bool name = !value.empty() && value.size() <= 100 && std::ranges::all_of(value, [](char c) { return static_cast<unsigned char>(c) >= 0x80 || AllOf(std::string_view(&c, 1), " -_.+"); });
        return name ? "font-family:'" + value + "';" : std::string{};
    }
    return {};
}

// --- References ------------------------------------------------------------

bool IsUnreserved(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
           std::string_view("-._~").find(c) != std::string_view::npos;
}

std::string EncodePath(std::string_view path) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    std::string out;
    for (char c : path) {
        if (IsUnreserved(c) || c == '/') {
            out += c;
        } else {
            const auto byte = static_cast<unsigned char>(c);
            out += '%';
            out += kDigits[byte >> 4];
            out += kDigits[byte & 15];
        }
    }
    return out;
}

int HexValue(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

std::string DecodePath(std::string_view path) {
    std::string out;
    for (std::size_t i = 0; i < path.size(); ++i) {
        if (path[i] == '%' && i + 2 < path.size() && HexValue(path[i + 1]) >= 0 && HexValue(path[i + 2]) >= 0) {
            out += static_cast<char>(HexValue(path[i + 1]) * 16 + HexValue(path[i + 2]));
            i += 2;
        } else {
            out += path[i];
        }
    }
    return out;
}

// If text[at] starts an mdp: reference in a place where a URL belongs, returns
// the characters that end it; otherwise an empty view.
std::string_view ReferenceTerminators(std::string_view text, std::size_t at) {
    if (at == 0) return {};
    const char before = text[at - 1];
    if (before == '(') return at >= 2 && text[at - 2] == ']' ? ") \t\r\n" : std::string_view{};
    if (before == '<') {
        std::size_t i = at - 1;
        if (i >= 2 && text[i - 1] == '(' && text[i - 2] == ']') return ">\r\n";
        while (i > 0 && IsBlank(text[i - 1])) --i;
        return i >= 2 && text[i - 1] == ':' && text[i - 2] == ']' ? ">\r\n" : std::string_view{};
    }
    std::size_t i = at;
    while (i > 0 && IsBlank(text[i - 1])) --i;
    if (i >= 2 && text[i - 1] == ':' && text[i - 2] == ']') return " \t\r\n";

    const bool quoted = before == '"' || before == '\'';
    if (quoted) i = at - 1;
    while (i > 0 && IsBlank(text[i - 1])) --i;
    if (i == 0 || text[i - 1] != '=') return {};
    --i;
    while (i > 0 && IsBlank(text[i - 1])) --i;
    std::size_t name = i;
    while (name > 0 && AllOf(text.substr(name - 1, 1), "-:")) --name;
    static const std::set<std::string> kNames = {"src", "href", "poster"};
    if (!kNames.contains(mdp::FoldCase(text.substr(name, i - name)))) return {};
    if (!quoted) return "> \t\r\n";
    return before == '"' ? "\"" : "'";
}

// --- Drawings --------------------------------------------------------------

std::string EscapeAttribute(std::string_view text) {
    std::string out;
    for (char c : text) {
        if (c == '&') out += "&amp;";
        else if (c == '"') out += "&quot;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else out += c;
    }
    return out;
}

std::string EscapeAlt(std::string_view text) {
    std::string out;
    for (char c : text) {
        if (std::string_view("\\[]*_`<>&!").find(c) != std::string_view::npos) out += '\\';
        out += c;
    }
    return out;
}

// A standalone .svg needs a namespace that inline SVG may leave out.
bool PrepareSvg(std::string& svg) {
    std::size_t root = svg.find("<svg");
    while (root != std::string::npos && root + 4 < svg.size() && !IsBlank(svg[root + 4]) && !IsEol(svg[root + 4]) &&
           svg[root + 4] != '>' && svg[root + 4] != '/') {
        root = svg.find("<svg", root + 4);
    }
    if (root == std::string::npos) return false;
    const std::size_t close = svg.find('>', root);
    if (close == std::string::npos) return false;
    const std::string_view tag = std::string_view(svg).substr(root, close - root);
    if (tag.find("xmlns=") == std::string_view::npos) {
        svg.insert(root + 4, " xmlns=\"http://www.w3.org/2000/svg\"");
    }
    return true;
}

struct Edit {
    std::size_t begin;
    std::size_t end;
    std::string text;
};

class Converter {
public:
    explicit Converter(const MdpOptions& options) : options_(options) {}

    MdpResult Run(std::string_view source) {
        const bool bom = source.starts_with(kBom);
        if (bom) source.remove_prefix(kBom.size());

        // A file in another language: it has no data block, and its marks are in its comments.
        std::string readable;
        const auto type = mdp::ReadDocumentType(source);
        if (!type.language.empty() && type.language != "html") source = readable = mdp::ToReadable(source, type.language);
        else if (const mdp::TypeEdit line = mdp::WriteDocumentType(source, {}, {}); line.end > line.begin && type.language.empty()) {
            // About the document, not part of what it says.
            if (line.begin == 0) source.remove_prefix(line.end);
            else source = readable = std::string(source.substr(0, line.begin)) + std::string(source.substr(line.end));
        }

        mdp::SplitDocument split = mdp::SplitDataBlock(source);
        result_.warnings = std::move(split.warnings);
        if (type.version > mdp::kFormatVersion) {
            result_.warnings.push_back("This document is written in Markdown Plus v" + std::to_string(type.version) + ", which is newer than this program knows (v" + std::to_string(mdp::kFormatVersion) +
                                       "). Parts of it may be missing here.");
        }
        result_.assets = std::move(split.attachments);
        for (const auto& asset : result_.assets) paths_.emplace(mdp::FoldCase(asset.path), asset.path);

        std::string whole;
        if (!split.after.empty()) {
            whole = std::string(split.body) + "\n\n" + split.after;
            split.body = whole;
        }
        // A document that says it is MDP may mix languages; ordinary Markdown is left alone.
        std::string mixed;
        if (type.version > 0 && type.language.empty()) {
            Report report;
            mixed = ApplyMixed(split.body, report);
            for (const std::string& each : report.Take()) result_.simplified.push_back(each);
            if (!mixed.empty()) split.body = mixed;
        }
        const std::string foreign = ApplyLanguages(split.body);
        if (!foreign.empty()) split.body = foreign;
        const std::string text = ApplyStyles(split.body);
        result_.markdown = (bom ? std::string(kBom) : std::string{}) + ApplyDrawingsAndReferences(text);
        return std::move(result_);
    }

private:
    // Blocks in another language, such as mdp-bbcode, become MDP before anything else
    // is looked at. Empty if there are none.
    std::string ApplyLanguages(std::string_view text) {
        if (text.find("mdp-bbcode") == std::string_view::npos && text.find("mdp-textile") == std::string_view::npos && text.find("mdp-wiki") == std::string_view::npos &&
            text.find("mdp-mediawiki") == std::string_view::npos && text.find("mdp-rst") == std::string_view::npos && text.find("mdp-xml") == std::string_view::npos) {
            return {};
        }
        std::string out;
        std::size_t from = 0;
        for (const auto& fence : MapCode(text).fences) {
            const auto read = ReaderFor(std::string_view(fence.info).substr(0, fence.info.find_first_of(" \t")));
            if (!read || fence.range.begin < from) continue;
            Report report;
            Node document = read(fence.literal);
            RenameFootnotes(document, "b" + std::to_string(fence.range.begin) + "-");
            const std::string mdp = WriteMdp(document, report);
            for (const std::string& each : report.Take()) result_.simplified.push_back(each);
            // Inside a quote or list, every line needs what stands before the fence.
            std::size_t line = fence.range.begin;
            while (line > 0 && !IsEol(text[line - 1])) --line;
            const std::string first(text.substr(line, fence.range.begin - line));
            std::string rest = first;
            for (char& c : rest) {
                if (c != '>' && c != '\t') c = ' ';
            }
            std::string blank = rest;
            while (!blank.empty() && IsBlank(blank.back())) blank.pop_back();
            const bool marker = first.find_first_not_of(" \t>") != std::string::npos; // The fence follows a list's own mark.
            out.append(text, from, fence.range.begin - from);
            if (!marker) out += "\n" + rest;
            std::size_t begin = 0;
            while (begin < mdp.size()) {
                const std::size_t end = std::min(mdp.find('\n', begin), mdp.size());
                if (begin) out += end == begin ? blank : rest;
                out.append(mdp, begin, end - begin) += '\n';
                begin = end + 1;
            }
            out += blank;
            from = fence.range.end;
        }
        return from == 0 ? std::string{} : out.append(text, from);
    }

    std::string ApplyStyles(std::string_view text) {
        std::vector<Mark> marks = FindMarks(text);
        if (marks.empty()) return std::string(text);

        // Marks inside code are ordinary text. Removing marks can change what
        // is code (a mark at the start of a line makes that line raw HTML), so
        // check both with and without them.
        const std::string stripped = RemoveMarks(text, marks, [](const Mark&) -> const std::string* { return nullptr; });
        const CodeMap before = MapCode(text);
        const CodeMap after = MapCode(stripped);
        for (Mark& mark : marks) {
            const std::size_t at = mark.strippedAt;
            mark.isCode = before.IsCode(mark.tag) || (at > 0 && after.IsCode(at) && after.IsCode(at - 1));
        }
        PairMarks(marks);
        return RemoveMarks(text, marks, [&](Mark& mark) -> const std::string* {
            if (mark.isCode) mark.replacement = text.substr(mark.begin, mark.end - mark.begin);
            return mark.replacement.empty() ? nullptr : &mark.replacement;
        });
    }

    void PairMarks(std::vector<Mark>& marks) {
        std::vector<Mark*> open;
        std::map<std::string, int> dropped;
        std::size_t unmatched = 0;
        for (Mark& mark : marks) {
            if (mark.isCode) continue;
            if (!mark.closing) {
                open.push_back(&mark);
                continue;
            }
            if (open.empty()) {
                ++unmatched;
                continue;
            }
            Mark& start = *open.back();
            open.pop_back();
            std::string css;
            for (const auto& [key, value] : mdp::ParseAttributes(start.attributes)) {
                const std::string rule = options_.styles == StyleMode::AsHtml ? ToCss(key, value) : std::string{};
                if (rule.empty()) ++dropped[key];
                css += rule;
            }
            if (css.empty()) continue;
            if (start.wholeLine != mark.wholeLine) {
                result_.warnings.push_back("A style starts on its own line but ends inside text, or the reverse; "
                                           "it was ignored.");
                continue;
            }
            if (start.wholeLine) {
                start.replacement = "\n<div style=\"" + css + "\">\n\n";
                mark.replacement = "\n</div>\n\n";
            } else {
                start.replacement = std::string(markdown::kSpanOpens) + "style=\"" + css + "\">";
                mark.replacement = markdown::kSpanCloses;
            }
        }
        unmatched += open.size();
        if (unmatched > 0) {
            result_.warnings.push_back(std::to_string(unmatched) + " style mark(s) had no partner and were removed.");
        }
        for (const auto& [key, count] : dropped) {
            result_.simplified.push_back("Dropped '" + key + "' styling in " + std::to_string(count) + " place(s).");
        }
    }

    std::string ApplyDrawingsAndReferences(const std::string& text) {
        const CodeMap map = MapCode(text);
        std::vector<Edit> edits;
        for (const auto& fence : map.fences) {
            if (fence.info != "mdp-svg" && !fence.info.starts_with("mdp-svg ") && !fence.info.starts_with("mdp-svg\t")) continue;
            if (auto image = AddDrawing(fence); !image.empty()) {
                edits.push_back({fence.range.begin, fence.range.end, std::move(image)});
            }
        }

        const std::string_view view = text;
        for (std::size_t at = 0; (at = view.find(kScheme, at)) != std::string_view::npos;) {
            const std::size_t begin = at;
            at += kScheme.size();
            const std::string_view stop = ReferenceTerminators(view, begin);
            if (stop.empty() || map.IsCode(begin)) continue;
            const std::size_t end = std::min(view.find_first_of(stop, begin), view.size());
            at = end; // Never rescan a target, so this stays linear.
            const std::string_view target = view.substr(begin + kScheme.size(), end - begin - kScheme.size());
            const std::size_t suffix = std::min(target.find_first_of("?#"), target.size());
            const std::string path = DecodePath(target.substr(0, suffix));
            const auto found = paths_.find(mdp::FoldCase(path));
            if (found == paths_.end()) {
                result_.warnings.push_back("Attachment '" + path.substr(0, 100) + "' is linked but not in the document.");
                continue;
            }
            edits.push_back({begin, end, Url(found->second) + std::string(target.substr(suffix))});
        }

        std::sort(edits.begin(), edits.end(), [](const Edit& a, const Edit& b) { return a.begin < b.begin; });
        std::string out;
        std::size_t from = 0;
        for (const Edit& edit : edits) {
            if (edit.begin < from) continue;
            out.append(text, from, edit.begin - from);
            out += edit.text;
            from = edit.end;
        }
        out.append(text, from);
        return out;
    }

    std::string Url(std::string_view path) const {
        return EncodePath(options_.assetFolder) + "/" + EncodePath(path);
    }

    std::string AddDrawing(const markdown::FencedBlock& fence) {
        const auto attributes = mdp::ParseAttributes(std::string_view(fence.info).substr(std::string_view("mdp-svg").size()));
        const auto attribute = [&](const char* key) {
            const auto it = attributes.find(key);
            return it == attributes.end() ? std::string{} : it->second;
        };
        std::string svg = fence.literal;
        if (!PrepareSvg(svg)) {
            result_.warnings.push_back("A drawing has no complete <svg> element and was left as code.");
            return {};
        }
        std::string name = attribute("name");
        if (name.empty()) name = "drawing";
        if (name.find('/') != std::string::npos || !mdp::IsSafePath(name + ".svg")) {
            result_.warnings.push_back("Drawing name '" + name + "' is not allowed; used 'drawing' instead.");
            name = "drawing";
        }
        std::string path = name + ".svg";
        int& number = lastNumber_[mdp::FoldCase(name)];
        while (!paths_.emplace(mdp::FoldCase(path), path).second) {
            number = std::max(number + 1, 2);
            path = name + "-" + std::to_string(number) + ".svg";
        }
        result_.assets.push_back({path, std::move(svg)});

        const std::string alt = attribute("alt");
        const std::string width = attribute("width");
        if (width.empty()) return "![" + EscapeAlt(alt) + "](" + Url(path) + ")";
        return "<p><img src=\"" + Url(path) + "\" alt=\"" + EscapeAttribute(alt) + "\" width=\"" + EscapeAttribute(width) + "\"></p>";
    }

    const MdpOptions& options_;
    MdpResult result_;
    std::map<std::string, std::string> paths_; // Folded path to real path.
    std::map<std::string, int> lastNumber_;    // Per drawing name.
};

} // namespace

MdpResult ConvertMdp(std::string_view source, const MdpOptions& options) { return Converter(options).Run(source); }

} // namespace mdpp::convert
