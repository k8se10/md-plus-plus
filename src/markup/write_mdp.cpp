// SPDX-License-Identifier: MIT
// Writes a document tree as MDP: Markdown where it can, the HTML GitHub accepts
// where Markdown has no form, and MDP marks for colour, size and font.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "markup.h"

namespace mdpp::convert {
namespace {

bool IsAlnum(char c) { return isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }
bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

// CSS lengths to pixels; 0 if unknown.
int Pixels(std::string_view value) {
    const std::string text = Lower(value);
    char* end = nullptr;
    const double number = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || !(number > 0) || number > 1000) return 0;
    const std::string_view unit = Trim(end);
    const double scale = unit == "pt" ? 4.0 / 3 : unit == "em" || unit == "rem" ? 16 : unit == "%" ? 0.16 : unit.empty() || unit == "px" ? 1 : 0;
    return static_cast<int>(std::lround(number * scale));
}

std::string Mark(const Node& node) {
    std::string color = StyleValue(node, "color"), background = StyleValue(node, "background-color"), font = StyleValue(node, "font-family");
    int size = Pixels(StyleValue(node, "font-size"));
    if (node.Is("font")) {
        if (color.empty()) color = node.Attribute("color");
        if (font.empty()) font = node.Attribute("face");
        constexpr int kSizes[] = {10, 13, 16, 18, 24, 32, 48};
        const int old = std::atoi(std::string(node.Attribute("size")).c_str());
        if (!size && old >= 1 && old <= 7) size = kSizes[old - 1];
    }
    std::string mark;
    const auto add = [&](const std::string_view key, std::string value) {
        std::erase_if(value, [](char c) { return c == '"' || c == '\''; });
        const bool isFont = key == "font";
        if (isFont) value = Trim(std::string_view(value).substr(0, value.find(','))); // The others only stand in for it.
        const bool plain = !value.empty() && value.size() < 100 &&
                           std::ranges::all_of(value, [&](char c) { return isalnum(static_cast<unsigned char>(c)) || std::string_view(isFont ? " -_.+" : "#(),.% -").find(c) != std::string_view::npos || (isFont && static_cast<unsigned char>(c) >= 0x80); }) &&
                           value.find("--") == std::string::npos;
        if (!plain) return;
        mark += " " + std::string(key) + "=" + (value.find(' ') == std::string::npos ? value : "\"" + value + "\"");
    };
    add("color", color);
    add("background", background);
    if (size) add("size", std::to_string(size));
    add("font", font);
    return mark.empty() ? mark : "<!--mdp" + mark + "-->";
}

class Writer {
public:
    Writer(Report& report, bool keepMarkup) : report_(report), keepMarkup_(keepMarkup) {}

    // Blocks separated by one blank line.
    std::string Blocks(const std::vector<Node>& nodes) {
        std::vector<std::string> blocks;
        Collect(nodes, blocks);
        std::string out;
        for (std::size_t i = 0; i < blocks.size(); ++i) {
            if (i) out += "\n\n";
            // Two lists in a row would join into one.
            if (i && IsList(blocks[i - 1]) && IsList(blocks[i])) out += "<!-- -->\n\n";
            out += blocks[i];
        }
        return out;
    }

private:
    static bool IsList(const std::string& block) {
        return block.starts_with("- ") || (!block.empty() && isdigit(static_cast<unsigned char>(block[0])) && block.find(". ") < 11);
    }

    static bool HasBlocks(const Node& node) {
        bool afterBreak = false;
        for (const Node& child : node.children) {
            if (IsBlock(child.tag) || HasBlocks(child)) return true;
            const bool blank = child.tag.empty() && Trim(child.text).empty();
            if (child.Is("br") && afterBreak) return true;
            if (!blank) afterBreak = child.Is("br");
        }
        return false;
    }

    void Collect(const std::vector<Node>& nodes, std::vector<std::string>& blocks) {
        std::vector<const Node*> run;
        const auto flush = [&] {
            // Two breaks in a row separate paragraphs.
            std::size_t begin = 0;
            int breaks = 0;
            for (std::size_t i = 0; i <= run.size(); ++i) {
                const bool isBreak = i < run.size() && run[i]->Is("br");
                if (isBreak) {
                    ++breaks;
                    continue;
                }
                if (i < run.size() && breaks && run[i]->tag.empty() && Trim(run[i]->text).empty()) continue;
                if (breaks >= 2 || i == run.size()) {
                    std::string text = Paragraph(run, begin, i);
                    if (!text.empty()) blocks.push_back(std::move(text));
                    begin = i;
                }
                breaks = 0;
            }
            run.clear();
        };
        for (const Node& node : nodes) {
            if (!IsBlock(node.tag) && !HasBlocks(node)) {
                run.push_back(&node);
                continue;
            }
            flush();
            if (IsBlock(node.tag)) {
                Block(node, blocks);
            } else {
                // Inline markup around whole blocks is applied inside each one.
                around_.push_back(&node);
                Collect(node.children, blocks);
                around_.pop_back();
            }
        }
        flush();
    }

    std::string Paragraph(const std::vector<const Node*>& run, std::size_t begin, std::size_t end) {
        std::string text;
        for (std::size_t i = begin; i < end; ++i) Inline(*run[i], text);
        text = Tidy(text);
        if (text.empty()) return text;
        for (std::size_t i = around_.size(); i-- > 0;) text = Wrap(*around_[i], text, {});
        return ProtectLineStarts(text);
    }

    // Removes breaks and spaces that would sit at either end.
    static std::string Tidy(std::string_view text) {
        for (;;) {
            text = Trim(text);
            if (text.starts_with("\\\n")) text.remove_prefix(2);
            else if (text == "\\" ) return {};
            else if (text.ends_with("\\") && !text.ends_with("\\\\")) text.remove_suffix(1);
            else return std::string(text);
        }
    }

    std::string ProtectLineStarts(const std::string& text) const {
        if (keepMarkup_) return text;
        std::string out;
        for (const std::string& line : Lines(text)) {
            if (!out.empty()) out += '\n';
            const std::string_view trimmed = Trim(line);
            const std::size_t digits = trimmed.find_first_not_of("0123456789");
            if (trimmed.empty()) continue;
            if (digits != std::string_view::npos && digits > 0 && digits < 10 && (trimmed[digits] == '.' || trimmed[digits] == ')') &&
                (digits + 1 == trimmed.size() || trimmed[digits + 1] == ' ')) {
                out.append(trimmed.substr(0, digits)).append("\\").append(trimmed.substr(digits));
                continue;
            }
            const char first = trimmed[0];
            const bool heading = first == '#' && trimmed.find_first_not_of('#') <= 6;
            const bool bullet = (first == '-' || first == '+') && (trimmed.size() == 1 || trimmed[1] == ' ' || trimmed[1] == first);
            if (heading || bullet || first == '=' || first == ':' || first == '|') out += '\\';
            out += trimmed;
        }
        return out;
    }

    std::string Escape(std::string_view text, char before) const {
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            const char left = i ? text[i - 1] : before, right = i + 1 < text.size() ? text[i + 1] : ' ';
            if (IsSpace(c)) {
                if ((out.empty() ? before : out.back()) != ' ' && (out.empty() ? before : out.back()) != '\n') out += ' ';
                continue;
            }
            const bool special = !keepMarkup_ && (std::string_view("\\`*[]<~").find(c) != std::string_view::npos || (c == '_' && !(IsAlnum(left) && IsAlnum(right))) ||
                                 (c == '&' && (isalpha(static_cast<unsigned char>(right)) || right == '#')) || (c == '|' && inTable_) || c == '$' || c == '>');
            if (special) out += '\\';
            out += c;
        }
        return out;
    }

    void Inline(const Node& node, std::string& out) {
        if (node.tag.empty()) {
            out += Escape(node.text, out.empty() ? ' ' : out.back());
            return;
        }
        if (node.Is("br")) {
            while (out.ends_with(" ")) out.pop_back();
            out += oneLine_ ? "<br>" : "\\\n";
            return;
        }
        if (node.Is("img")) {
            Image(node, out);
            return;
        }
        if (node.Is("input")) {
            if (node.Attribute("type") == "checkbox") {
                const bool checked = std::ranges::any_of(node.attributes, [](const auto& a) { return a.first == "checked"; });
                out += checked ? "[x] " : "[ ] ";
            }
            return;
        }
        if (node.Is("fnref")) {
            const std::string name = FootnoteName(node);
            if (!name.empty()) out += "[^" + name + "]";
            return;
        }
        if (node.Is("code") || node.Is("tt") || node.Is("samp")) {
            Code(PlainText(node), out);
            return;
        }
        std::string inner;
        for (const Node& child : node.children) Inline(child, inner);
        out += Wrap(node, inner, out);
    }

    static std::string FootnoteName(const Node& node) {
        std::string name(node.Attribute("name"));
        std::erase_if(name, [](char c) { return !isalnum(static_cast<unsigned char>(c)) && c != '-' && c != '_'; });
        return name;
    }

    void Code(std::string text, std::string& out) const {
        std::ranges::replace(text, '\n', ' ');
        std::ranges::replace(text, '\r', ' ');
        if (Trim(text).empty()) {
            out += text;
            return;
        }
        if (inTable_) ReplaceAll(text, "|", "\\|");
        std::size_t longest = 0, current = 0;
        for (const char c : text) longest = std::max(longest, current = c == '`' ? current + 1 : 0);
        const std::string fence(longest + 1, '`');
        const bool pad = text.front() == '`' || text.back() == '`' || (text.front() == ' ' && text.back() == ' ');
        out += fence + (pad ? " " : "") + text + (pad ? " " : "") + fence;
    }

    static std::string Destination(const std::string& url) {
        std::string out;
        constexpr char kHex[] = "0123456789ABCDEF";
        for (const char c : url) {
            if (std::string_view(" ()<>\\\"").find(c) != std::string_view::npos) out += {'%', kHex[c >> 4], kHex[c & 15]};
            else out += c;
        }
        return out;
    }

    static std::string Title(std::string_view title) {
        if (title.empty()) return {};
        std::string safe;
        for (const char c : title) {
            if (c == '"' || c == '\\') safe += '\\';
            safe += c == '\n' || c == '\r' ? ' ' : c;
        }
        return " \"" + safe + "\"";
    }

    void Image(const Node& node, std::string& out) {
        const std::string url = SafeUrl(node.Attribute("src"));
        std::string alt(node.Attribute("alt"));
        std::ranges::replace(alt, '\n', ' ');
        if (url.empty()) {
            out += Escape(alt, ' ');
            return;
        }
        if (!node.Attribute("width").empty() || !node.Attribute("height").empty()) {
            Node image = Node::Element("img");
            image.Set("src", url).Set("alt", alt);
            for (const char* key : {"width", "height"}) {
                if (!node.Attribute(key).empty()) image.Set(key, std::string(node.Attribute(key)));
            }
            out += WriteHtml(image);
            return;
        }
        out += "![" + Escape(alt, ' ') + "](" + Destination(url) + Title(node.Attribute("title")) + ")";
    }

    // Puts a delimiter around text, with spaces moved outside. Where Markdown
    // would not recognise it, uses the HTML element instead.
    static std::string Delimit(const std::string& inner, std::string_view delimiter, const std::string& element, std::string_view before) {
        // A line break at either end stays outside: its backslash would take the element's end for text.
        const auto endsInBreak = [&](std::string_view text) {
            const std::size_t last = text.find_last_not_of('\\'), slashes = text.size() - (last == std::string_view::npos ? 0 : last + 1);
            const std::size_t end = static_cast<std::size_t>(text.data() - inner.data()) + text.size();
            return slashes % 2 == 1 && end < inner.size() && inner[end] == '\n';
        };
        std::string_view core = Trim(inner);
        while (core.starts_with("\\\n")) core = Trim(core.substr(2));
        while (endsInBreak(core)) core = Trim(core.substr(0, core.size() - 1));
        if (core.empty()) return inner;
        const std::size_t lead = static_cast<std::size_t>(core.data() - inner.data());
        const bool plain = IsAlnum(core.front()) && IsAlnum(core.back()) && !before.ends_with(delimiter[0]) && core.find('\n') == std::string_view::npos;
        std::string out = inner.substr(0, lead);
        if (plain) out.append(delimiter).append(core).append(delimiter);
        else out.append("<" + element + ">").append(core).append("</" + element + ">");
        return out + inner.substr(lead + core.size());
    }

    std::string Wrap(const Node& node, const std::string& inner, std::string_view before) {
        if (Trim(inner).empty()) return inner;
        std::string out;
        if (node.Is("b") || node.Is("strong")) out = Delimit(inner, "**", "strong", before);
        else if (node.Is("i") || node.Is("em") || node.Is("cite") || node.Is("dfn") || node.Is("var")) out = Delimit(inner, "*", "em", before);
        else if (node.Is("s") || node.Is("strike") || node.Is("del")) out = Delimit(inner, "~~", "del", before);
        else if (node.Is("u") || node.Is("ins")) out = "<ins>" + inner + "</ins>";
        else if (node.Is("sub") || node.Is("sup") || node.Is("kbd") || node.Is("q")) out = "<" + node.tag + ">" + inner + "</" + node.tag + ">";
        else if (node.Is("small")) out = "<!--mdp size=13-->" + inner + "<!--/mdp-->";
        else if (node.Is("big")) out = "<!--mdp size=20-->" + inner + "<!--/mdp-->";
        else if (node.Is("mark")) out = "<!--mdp background=yellow-->" + inner + "<!--/mdp-->";
        else if (node.Is("a")) {
            const std::string url = SafeUrl(node.Attribute("href"));
            if (url.empty()) {
                if (!node.Attribute("href").empty()) report_.Add("a link with an unsafe address became plain text");
                return inner;
            }
            // The link text loses line breaks and outer spaces.
            const std::string text = Tidy(inner);
            const bool space = inner.ends_with(' ');
            out = "[" + text + "](" + Destination(url) + Title(node.Attribute("title")) + ")" + (space ? " " : "");
        } else {
            out = inner;
        }
        const std::string mark = Mark(node);
        return mark.empty() ? out : mark + out + "<!--/mdp-->";
    }

    static std::string Indent(const std::string& text, const std::string& first, const std::string& rest) {
        std::string out;
        bool start = true;
        for (const std::string& line : Lines(text)) {
            if (!start) out += '\n';
            const std::string& prefix = start ? first : rest;
            out += line.empty() ? std::string(prefix.substr(0, prefix.find_last_not_of(' ') + 1)) : prefix + line;
            start = false;
        }
        return start ? std::string(Trim(first)) : out;
    }

    static std::string Fence(std::string code, std::string_view language) {
        if (!code.empty() && code.back() == '\n') code.pop_back();
        std::size_t longest = 2, current = 0;
        for (const char c : code) longest = std::max(longest, current = c == '`' ? current + 1 : 0);
        const std::string fence(longest + 1, '`');
        std::string info;
        for (const char c : language) {
            if (isalnum(static_cast<unsigned char>(c)) || std::string_view("+#-._").find(c) != std::string_view::npos) info += c;
        }
        std::string out = fence + info + "\n";
        for (const std::string& line : Lines(code)) out += line + "\n";
        return out + fence;
    }

    void Block(const Node& node, std::vector<std::string>& blocks) {
        const std::string& tag = node.tag;
        const auto add = [&](std::string text) {
            if (!text.empty()) blocks.push_back(std::move(text));
        };
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
            oneLine_ = true;
            std::string text;
            for (const Node& child : node.children) Inline(child, text);
            oneLine_ = false;
            text = Tidy(text);
            for (std::size_t i = around_.size(); i-- > 0;) text = Wrap(*around_[i], text, {});
            if (text.ends_with('#')) text.insert(text.size() - 1, "\\");
            if (!text.empty()) add(std::string(static_cast<std::size_t>(tag[1] - '0'), '#') + " " + text);
        } else if (tag == "hr") {
            add("---");
        } else if (tag == "pre") {
            std::string_view language = node.Attribute("lang");
            for (const Node& child : node.children) {
                const std::string_view name = child.Attribute("class");
                if (child.Is("code") && name.starts_with("language-")) language = name.substr(9, name.find(' ') - 9);
            }
            add(Fence(PlainText(node), language));
        } else if (tag == "blockquote") {
            const std::string inner = Blocks(node.children);
            const std::string_view alert = node.Attribute("alert"); // One of GitHub's five kinds.
            if (!inner.empty()) add((alert.empty() ? "" : "> [!" + std::string(alert) + "]\n") + Indent(inner, "> ", "> "));
        } else if (tag == "ul" || tag == "ol") {
            List(node, blocks);
        } else if (tag == "table") {
            Table(node, blocks);
        } else if (tag == "details") {
            std::string summary = "Details";
            std::vector<Node> body;
            for (const Node& child : node.children) {
                if (child.Is("summary")) summary = Trim(PlainText(child));
                else body.push_back(child);
            }
            add("<details>\n<summary>" + EscapeHtml(summary) + "</summary>\n\n" + Blocks(body) + "\n\n</details>");
        } else if (tag == "fnote") {
            const std::string name = FootnoteName(node), inner = Blocks(node.children);
            if (!name.empty() && !inner.empty()) add(Indent(inner, "[^" + name + "]: ", "    "));
        } else if (tag == "dl") {
            add(OneLine(node));
        } else {
            std::string align = Lower(tag == "center" ? std::string("center") : std::string(node.Attribute("align")));
            if (align.empty()) align = Lower(StyleValue(node, "text-align"));
            const bool aligned = align == "center" || align == "right" || align == "justify";
            const bool styled = !Mark(node).empty();
            if (styled) around_.push_back(&node);
            if (aligned) {
                const std::string inner = Blocks(node.children);
                if (!inner.empty()) add("<div align=\"" + align + "\">\n\n" + inner + "\n\n</div>");
            } else {
                Collect(node.children, blocks);
            }
            if (styled) around_.pop_back();
        }
    }

    void List(const Node& node, std::vector<std::string>& blocks) {
        const bool ordered = node.Is("ol");
        long number = std::atol(std::string(node.Attribute("start")).c_str());
        if (number < 1 || number > 99999999) number = 1;
        std::vector<std::string> items;
        bool loose = false;
        for (const Node& child : node.children) {
            if (child.tag.empty() && Trim(child.text).empty()) continue;
            const std::string marker = ordered ? std::to_string(number++) + ". " : "- ";
            const std::vector<Node> alone{child};
            std::vector<std::string> parts;
            Collect(child.Is("li") ? child.children : alone, parts);
            std::string text;
            for (std::size_t i = 0; i < parts.size(); ++i) {
                // A nested list directly after one paragraph stays tight.
                const bool tight = i == 1 && IsList(parts[1]);
                if (i && !tight) loose = true;
                if (i) text += tight ? "\n" : "\n\n";
                text += parts[i];
            }
            items.push_back(Indent(text, marker, std::string(marker.size(), ' ')));
        }
        std::string out;
        for (const std::string& item : items) out += (out.empty() ? "" : loose ? "\n\n" : "\n") + item;
        if (!out.empty()) blocks.push_back(std::move(out));
    }

    static void Rows(const Node& node, std::vector<const Node*>& rows) {
        for (const Node& child : node.children) {
            if (child.Is("tr")) rows.push_back(&child);
            else if (child.Is("thead") || child.Is("tbody") || child.Is("tfoot")) Rows(child, rows);
        }
    }

    // Raw HTML must not contain a blank line, or Markdown would end it there.
    std::string OneLine(const Node& node) {
        std::string html = WriteHtml(node);
        std::string out;
        for (const std::string& line : Lines(html)) {
            if (!Trim(line).empty()) out += (out.empty() ? "" : "\n") + line;
        }
        return out;
    }

    void Table(const Node& node, std::vector<std::string>& blocks) {
        std::vector<const Node*> rows;
        Rows(node, rows);
        std::size_t columns = 0;
        bool simple = true;
        for (const Node* row : rows) {
            std::size_t count = 0;
            for (const Node& cell : row->children) {
                if (!cell.Is("td") && !cell.Is("th")) continue;
                ++count;
                const auto spans = [&](const char* key) { return std::atoi(std::string(cell.Attribute(key)).c_str()) > 1; };
                bool wide = false;
                for (const Node& child : cell.children) wide = wide || (IsBlock(child.tag) && !child.Is("p") && !child.Is("div")) || (child.Is("p") && &child != &cell.children.front());
                if (spans("colspan") || spans("rowspan") || wide) simple = false;
            }
            columns = std::max(columns, count);
        }
        for (const Node& child : node.children) {
            if (child.Is("caption")) blocks.push_back("**" + Escape(Trim(PlainText(child)), ' ') + "**");
        }
        if (columns == 0) return;
        if (!simple) {
            blocks.push_back(OneLine(node));
            return;
        }
        inTable_ = oneLine_ = true;
        std::string out;
        std::vector<std::string> aligns(columns, "---");
        const auto line = [&](const Node* row) {
            std::string text = "|";
            std::size_t column = 0;
            for (const Node& cell : row->children) {
                if (!cell.Is("td") && !cell.Is("th")) continue;
                std::string content;
                if (Mark(cell).empty()) {
                    for (const Node& child : cell.children) Inline(child, content);
                } else { // A mark around all of a cell is the look of the cell. One is enough.
                    Node all = Node::Element("span", cell.children);
                    std::string style(cell.Attribute("style"));
                    if (all.children.size() == 1 && all.children[0].Is("span")) {
                        style = std::string(all.children[0].Attribute("style")) + ";" + style; // The first of a kind counts.
                        std::vector<Node> inside = std::move(all.children[0].children);
                        all.children = std::move(inside);
                    }
                    all.Set("style", style);
                    Inline(all, content);
                }
                text += " " + Tidy(content) + " |";
                std::string align = Lower(cell.Attribute("align"));
                if (align.empty()) align = Lower(StyleValue(cell, "text-align"));
                if (align == "center") aligns[column] = ":---:";
                else if (align == "right") aligns[column] = "---:";
                else if (align == "left") aligns[column] = ":---";
                ++column;
            }
            for (; column < columns; ++column) text += "  |";
            return text;
        };
        const bool header = std::ranges::any_of(rows[0]->children, [](const Node& cell) { return cell.Is("th"); });
        std::string body, top = "|";
        if (header) top = line(rows[0]);
        else for (std::size_t i = 0; i < columns; ++i) top += "  |";
        for (std::size_t i = header ? 1 : 0; i < rows.size(); ++i) body += "\n" + line(rows[i]);
        out = top + "\n|";
        for (const std::string& align : aligns) out += " " + align + " |";
        inTable_ = oneLine_ = false;
        blocks.push_back(out + body);
    }

    Report& report_;
    bool keepMarkup_;
    std::vector<const Node*> around_; // Inline elements that contain the current blocks.
    bool inTable_ = false;
    bool oneLine_ = false; // Inside a heading or table cell.
};

} // namespace

std::string WriteMdp(const Node& document, Report& report, bool keepMarkup) {
    std::string text = Writer(report, keepMarkup).Blocks(document.children);
    return text.empty() ? text : text + "\n";
}

} // namespace mdpp::convert
