// MediaWiki markup, as used by Wikipedia and Fandom.
#include <algorithm>

#include "light_markup.h"

namespace mdpp::convert {
namespace {

constexpr int kMaxNesting = 20;
constexpr int kMaxUnclosed = 100;

std::string InlineHtml(std::string_view text, int depth = 0);

// Finds the end of nested {{ }} or [[ ]]; npos if it never closes.
std::size_t Closing(std::string_view text, std::size_t at, std::string_view open, std::string_view close) {
    int level = 0;
    for (std::size_t i = at; i + 1 < text.size() && i < at + 20000;) {
        if (text.substr(i, 2) == open) ++level, i += 2;
        else if (text.substr(i, 2) == close) {
            i += 2;
            if (--level == 0) return i;
        } else ++i;
    }
    return std::string_view::npos;
}

std::string Link(std::string_view inner, int depth) {
    const std::size_t bar = inner.find('|');
    const std::string target(Trim(inner.substr(0, bar)));
    const std::string lower = Lower(target);
    if (lower.starts_with("file:") || lower.starts_with("image:")) {
        std::string alt, width;
        for (std::string_view rest = bar == std::string_view::npos ? std::string_view{} : inner.substr(bar + 1); !rest.empty();) {
            const std::size_t end = std::min(rest.find('|'), rest.size());
            const std::string option(Trim(rest.substr(0, end)));
            rest.remove_prefix(std::min(end + 1, rest.size()));
            if (option.ends_with("px") && option.find_first_not_of("0123456789px") == std::string::npos) width = option.substr(0, option.size() - 2);
            else if (option != "thumb" && option != "frame" && option != "left" && option != "right" && option != "center" && option != "frameless") alt = option;
        }
        return "<img src=\"" + EscapeHtml(target.substr(target.find(':') + 1)) + "\" alt=\"" + EscapeHtml(alt) + "\"" + (width.empty() ? "" : " width=" + width) + ">";
    }
    if (lower.starts_with("category:")) return {};
    const std::string_view label = bar == std::string_view::npos ? std::string_view(target) : inner.substr(bar + 1);
    std::string address = target;
    std::ranges::replace(address, ' ', '_');
    return "<a href=\"" + EscapeHtml(address) + "\">" + (depth < kMaxNesting ? InlineHtml(label, depth + 1) : EscapeHtml(label)) + "</a>";
}

std::string InlineHtml(std::string_view text, int depth) {
    std::string out;
    bool bold = false, italic = false;
    int unclosed = 0; // Each failed search looks far ahead, so stop after a few.
    for (std::size_t i = 0; i < text.size();) {
        const std::string_view rest = text.substr(i);
        if (rest.starts_with("''")) {
            const std::size_t count = std::min<std::size_t>(rest.find_first_not_of('\''), rest.size());
            const auto toggle = [&](bool& on, const char* tag) { out += std::string(on ? "</" : "<") + tag + ">", on = !on; };
            if (count >= 5) {
                if (bold && italic) toggle(italic, "i"), toggle(bold, "b");
                else toggle(bold, "b"), toggle(italic, "i");
                i += 5;
            } else if (count >= 3) {
                toggle(bold, "b");
                i += 3;
            } else {
                toggle(italic, "i");
                i += 2;
            }
            continue;
        }
        if (rest.starts_with("[[") && unclosed < kMaxUnclosed) {
            if (const std::size_t end = Closing(text, i, "[[", "]]"); end != std::string_view::npos) {
                out += Link(text.substr(i + 2, end - i - 4), depth);
                i = end;
                continue;
            }
            ++unclosed;
        }
        if (rest.starts_with("{{") && unclosed < kMaxUnclosed) {
            if (const std::size_t end = Closing(text, i, "{{", "}}"); end != std::string_view::npos) {
                out += "<code>" + EscapeHtml(text.substr(i, end - i)) + "</code>"; // Templates stay as their source.
                i = end;
                continue;
            }
            ++unclosed;
        }
        if (rest.starts_with("[http") || rest.starts_with("[mailto:")) {
            const std::size_t end = rest.find_first_of("]\n");
            if (end != std::string_view::npos && rest[end] == ']') {
                const std::string_view inner = rest.substr(1, end - 1);
                const std::size_t space = std::min(inner.find(' '), inner.size());
                const std::string_view label = space < inner.size() ? inner.substr(space + 1) : inner;
                out += "<a href=\"" + EscapeHtml(inner.substr(0, space)) + "\">" + (depth < kMaxNesting ? InlineHtml(label, depth + 1) : EscapeHtml(label)) + "</a>";
                i += end + 1;
                continue;
            }
        }
        if (rest.starts_with("<nowiki>")) {
            const std::size_t end = std::min(rest.find("</nowiki>"), rest.size());
            out += EscapeHtml(rest.substr(8, end - 8));
            i += std::min(end + 9, rest.size());
            continue;
        }
        if (rest[0] == '<') { // MediaWiki allows HTML; the parser sorts it out.
            const std::size_t end = rest.substr(0, 2000).find('>');
            const bool tag = end != std::string_view::npos && end > 1 && (isalpha(static_cast<unsigned char>(rest[1])) || rest[1] == '/' || rest[1] == '!');
            out += tag ? std::string(rest.substr(0, end + 1)) : "&lt;";
            i += tag ? end + 1 : 1;
            continue;
        }
        if (rest[0] == '&') {
            out += '&';
        } else {
            out += rest[0] == '\n' ? " " : EscapeHtml(rest.substr(0, 1));
        }
        ++i;
    }
    if (italic) out += "</i>";
    if (bold) out += "</b>";
    return out;
}

class MediaWiki final : public LineWriter {
public:
    using LineWriter::LineWriter;

private:
    std::string Escape(const std::string& text) override {
        const bool risky = text.find("''") != std::string::npos || text.find("[[") != std::string::npos || text.find("{{") != std::string::npos ||
                           text.find('<') != std::string::npos || text.find("[http") != std::string::npos || text.find("&") != std::string::npos;
        return risky ? "<nowiki>" + text + "</nowiki>" : text;
    }
    std::string Heading(int level, const std::string& text) override {
        const std::string marks(static_cast<std::size_t>(level), '=');
        return marks + " " + text + " " + marks;
    }
    std::string Code(const std::string& code, const std::string& language) override {
        return "<syntaxhighlight lang=\"" + (language.empty() ? "text" : language) + "\">\n" + code + "\n</syntaxhighlight>";
    }
    std::string Quote(const Node& node) override { return "<blockquote>\n" + Blocks(node.children) + "\n</blockquote>"; }
    std::string List(const Node& node) override { return Nested(node, ""); }
    std::string Nested(const Node& node, const std::string& marks) {
        const std::string mine = marks + (node.Is("ol") ? "#" : "*");
        std::string out;
        for (const Node* item : Items(node)) {
            std::vector<Node> words;
            std::string below;
            for (const Node& child : item->children) {
                if (child.Is("ul") || child.Is("ol")) below += "\n" + Nested(child, mine);
                else words.push_back(child);
            }
            out += (out.empty() ? "" : "\n") + mine + " " + InlineAll(words) + below;
        }
        return out;
    }
    std::string Table(const std::vector<Row>& rows) override {
        std::string out = "{| class=\"wikitable\"";
        for (std::size_t i = 0; i < rows.size(); ++i) {
            if (i) out += "\n|-";
            for (const Node* cell : rows[i]) {
                std::string attributes;
                for (const char* key : {"colspan", "rowspan"}) {
                    if (!cell->Attribute(key).empty()) attributes += std::string(key) + "=\"" + std::string(cell->Attribute(key)) + "\" ";
                }
                if (!cell->Attribute("align").empty()) attributes += "style=\"text-align:" + std::string(cell->Attribute("align")) + "\" ";
                std::string text;
                int links = 0; // The bar inside [[page|words]] belongs to the link.
                for (const char c : InlineAll(cell->children)) {
                    if (c == '[') ++links;
                    if (c == ']') --links;
                    if (c == '|' && links < 2) text += "&#124;";
                    else text += c;
                }
                out += std::string("\n") + (cell->Is("th") ? "! " : "| ") + (attributes.empty() ? "" : attributes + "| ") + text;
            }
        }
        return out + "\n|}";
    }
    std::string Span(const Node& node, const std::string& inner) override {
        const std::string& tag = node.tag;
        if (tag == "strong" || tag == "b") return "'''" + inner + "'''";
        if (tag == "em" || tag == "i") return "''" + inner + "''";
        if (tag == "code") return "<code><nowiki>" + inner + "</nowiki></code>";
        if (tag == "a" && !node.Attribute("href").empty()) {
            const std::string href(node.Attribute("href"));
            if (href.find(':') != std::string::npos) return "[" + href + " " + inner + "]";
            return "[[" + href + "|" + inner + "]]";
        }
        if (tag == "del" || tag == "s" || tag == "ins" || tag == "u" || tag == "sub" || tag == "sup" || tag == "kbd") return "<" + tag + ">" + inner + "</" + tag + ">";
        if (!node.Attribute("style").empty()) return "<span style=\"" + EscapeHtml(node.Attribute("style")) + "\">" + inner + "</span>";
        return inner;
    }
    std::string Image(const std::string& source, const std::string& alt) override {
        const bool web = source.find("://") != std::string::npos;
        if (web && !alt.empty()) report_.Add("descriptions of pictures were left out");
        return web ? source : "[[File:" + source + (alt.empty() ? "" : "|" + alt) + "]]";
    }
    std::string Break() override { return "<br>"; }
    std::string Paragraph(const std::string& text, const std::string& align) override {
        const bool risky = std::string_view("*#:;=|! ").find(text.empty() ? 'a' : text[0]) != std::string_view::npos;
        const std::string safe = risky ? "<nowiki/>" + text : text;
        return align.empty() || align == "left" || text.empty() ? safe : "<div align=\"" + align + "\">" + safe + "</div>";
    }
};

} // namespace

Node ReadMediaWiki(std::string_view source) {
    std::string text(source);
    ReplaceAll(text, "\r\n", "\n");
    std::vector<std::string> lines = Lines(text);
    std::string html, paragraph;
    std::string open; // Current list markers, such as "*#".
    const auto flush = [&] {
        if (!Trim(paragraph).empty()) html += "<p>" + InlineHtml(Trim(paragraph)) + "</p>";
        paragraph.clear();
    };
    const auto closeTo = [&](std::size_t depth) {
        while (open.size() > depth) {
            const char kind = open.back();
            html += kind == '#' ? "</li></ol>" : kind == '*' ? "</li></ul>" : kind == ':' ? "</blockquote>" : "</dl>";
            open.pop_back();
        }
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const std::string_view trimmed = Trim(line);
        const std::size_t marks = std::min(line.find_first_not_of("*#:"), line.size());
        if (marks > 0 && marks <= kMaxNesting && marks < line.size()) {
            flush();
            const std::string wanted = line.substr(0, marks);
            std::size_t same = 0;
            while (same < open.size() && same < marks && open[same] == wanted[same]) ++same;
            closeTo(same);
            if (same == marks && wanted.back() != ':') html += "</li><li>";
            while (open.size() < marks) {
                const char kind = wanted[open.size()];
                html += kind == '#' ? "<ol><li>" : kind == '*' ? "<ul><li>" : "<blockquote>";
                open += kind;
            }
            html += wanted.back() == ':' ? "<p>" + InlineHtml(Trim(std::string_view(line).substr(marks))) + "</p>" : InlineHtml(Trim(std::string_view(line).substr(marks)));
            continue;
        }
        closeTo(0);
        if (trimmed.empty()) {
            flush();
            continue;
        }
        const std::size_t equals = std::min(trimmed.find_first_not_of('='), trimmed.size());
        if (equals > 0 && equals <= 6 && trimmed.size() > equals * 2 && trimmed.ends_with(std::string(equals, '='))) {
            flush();
            const std::string level = std::to_string(equals);
            html += "<h" + level + ">" + InlineHtml(Trim(trimmed.substr(equals, trimmed.size() - equals * 2))) + "</h" + level + ">";
            continue;
        }
        if (trimmed.starts_with("----") && trimmed.find_first_not_of('-') == std::string_view::npos) {
            flush();
            html += "<hr>";
            continue;
        }
        bool verbatim = false;
        for (const std::string tag : {"syntaxhighlight", "source", "pre"}) {
            if (!trimmed.starts_with("<" + tag) || trimmed.size() < tag.size() + 2 || (trimmed[tag.size() + 1] != ' ' && trimmed[tag.size() + 1] != '>')) continue;
            flush();
            const std::size_t end = trimmed.find('>');
            if (end == std::string_view::npos) break;
            const Node opening = ParseHtml(std::string(trimmed.substr(0, end + 1)));
            std::string code(trimmed.substr(end + 1));
            const std::string close = "</" + tag + ">";
            while (code.find(close) == std::string::npos && i + 1 < lines.size()) code += "\n" + lines[++i];
            code = code.substr(0, code.find(close));
            if (code.starts_with('\n')) code.erase(0, 1);
            const std::string language(opening.children.empty() ? std::string_view{} : opening.children[0].Attribute("lang"));
            html += "<pre lang=\"" + EscapeHtml(language == "text" ? "" : language) + "\">" + EscapeHtml(code) + "</pre>";
            verbatim = true;
            break;
        }
        if (verbatim) continue;
        if (trimmed.starts_with("{|")) {
            flush();
            html += "<table>";
            bool row = false;
            for (++i; i < lines.size() && !Trim(lines[i]).starts_with("|}"); ++i) {
                std::string_view cells = Trim(lines[i]);
                if (cells.starts_with("|+")) {
                    html += "<caption>" + InlineHtml(Trim(cells.substr(2))) + "</caption>";
                } else if (cells.starts_with("|-")) {
                    html += row ? "</tr><tr>" : "<tr>";
                    row = true;
                } else if (cells.starts_with('|') || cells.starts_with('!')) {
                    if (!row) html += "<tr>", row = true;
                    const bool header = cells[0] == '!';
                    const std::string_view separator = header ? "!!" : "||";
                    cells.remove_prefix(1);
                    for (;;) {
                        const std::size_t end = std::min(cells.find(separator), cells.size());
                        std::string_view cell = cells.substr(0, end);
                        std::string attributes;
                        const std::size_t bar = cell.find('|');
                        if (bar != std::string_view::npos && cell.substr(0, bar).find("[[") == std::string_view::npos && cell.substr(0, bar).find('=') != std::string_view::npos) {
                            attributes = " " + std::string(Trim(cell.substr(0, bar)));
                            std::erase(attributes, '>');
                            std::erase(attributes, '<');
                            cell.remove_prefix(bar + 1);
                        }
                        html += (header ? "<th" : "<td") + attributes + ">" + InlineHtml(Trim(cell)) + (header ? "</th>" : "</td>");
                        if (end == cells.size()) break;
                        cells.remove_prefix(end + 2);
                    }
                } else if (!cells.empty()) {
                    html += InlineHtml(cells);
                }
            }
            html += "</tr></table>";
            continue;
        }
        if (trimmed.starts_with("{{") && paragraph.empty()) {
            // A template on its own lines keeps its source, marked as wiki markup.
            std::string whole(trimmed);
            std::size_t next = i;
            while (Closing(whole, 0, "{{", "}}") == std::string_view::npos && next + 1 < lines.size() && next < i + 200) whole += "\n" + lines[++next];
            if (Closing(whole, 0, "{{", "}}") == whole.size()) {
                html += "<pre lang=mediawiki>" + EscapeHtml(whole) + "</pre>";
                i = next;
                continue;
            }
        }
        paragraph += line + "\n";
    }
    closeTo(0);
    flush();
    return ParseHtml(html);
}

std::string WriteMediaWiki(const Node& document, Report& report) { return MediaWiki(report).Write(document); }

} // namespace mdpp::convert
