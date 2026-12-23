// reStructuredText, as used by Sphinx and Python projects; also plain text.
#include <algorithm>
#include <map>

#include "light_markup.h"

namespace mdpp::convert {
namespace {

constexpr int kMaxNesting = 20;
constexpr std::string_view kUnderlines = "=-~^\"'#*+:.`_";

std::size_t IndentOf(std::string_view line) { return std::min(line.find_first_not_of(' '), line.size()); }

bool IsUnderline(std::string_view line) {
    line = Trim(line);
    return line.size() >= 2 && kUnderlines.find(line[0]) != std::string_view::npos && line.find_first_not_of(line[0]) == std::string_view::npos;
}

// Length of a list marker with its space, or 0. ordered says which kind.
std::size_t ListMarker(std::string_view line, bool& ordered) {
    ordered = false;
    if (line.size() > 1 && std::string_view("*-+").find(line[0]) != std::string_view::npos && line[1] == ' ') return 2;
    const std::size_t digits = line.starts_with('#') ? 1 : std::min(line.find_first_not_of("0123456789"), line.size());
    if (digits == 0 || digits > 9 || digits + 1 >= line.size() || (line[digits] != '.' && line[digits] != ')') || line[digits + 1] != ' ') return 0;
    ordered = true;
    return digits + 2;
}

std::string IndentLines(const std::string& text, const std::string& first, const std::string& rest) {
    std::string out;
    bool begun = false;
    for (const std::string& line : Lines(text)) {
        out += (!begun ? first : line.empty() ? "\n" : "\n" + rest) + line;
        begun = true;
    }
    return out;
}

class Reader {
public:
    explicit Reader(std::string_view source) : lines_(Lines(source)) {
        for (std::string& line : lines_) {
            ReplaceAll(line, "\t", "        ");
            const std::string_view trimmed = Trim(line);
            // ".. _name: address" gives a link target used elsewhere.
            if (!trimmed.starts_with(".. _")) continue;
            const std::size_t colon = trimmed.find(": ");
            if (colon == std::string_view::npos) continue;
            std::string name = Lower(trimmed.substr(4, colon - 4));
            std::erase(name, '`');
            targets_[name] = Trim(trimmed.substr(colon + 2));
        }
    }

    std::string Read() { return Blocks(lines_, 0); }

private:
    std::string Inline(std::string_view text) const {
        std::string out;
        for (std::size_t i = 0; i < text.size();) {
            const std::string_view rest = text.substr(i);
            const bool starts = i == 0 || std::string_view(" \n'\"([{<-/:").find(text[i - 1]) != std::string_view::npos;
            const auto pair = [&](std::string_view mark, const char* open, const char* close) {
                if (!starts || !rest.starts_with(mark) || rest.size() <= mark.size() || rest[mark.size()] == ' ') return false;
                const std::size_t end = rest.substr(0, 5000).find(mark, mark.size() + 1);
                if (end == std::string_view::npos || rest[end - 1] == ' ') return false;
                out += open + EscapeHtml(rest.substr(mark.size(), end - mark.size())) + close;
                i += end + mark.size();
                return true;
            };
            if (rest[0] == '\\' && rest.size() > 1) {
                if (rest[1] != ' ' && rest[1] != '\n') out += EscapeHtml(rest.substr(1, 1));
                i += 2;
                continue;
            }
            if (pair("``", "<code>", "</code>") || pair("**", "<b>", "</b>")) continue;
            if (!rest.starts_with("**") && pair("*", "<i>", "</i>")) continue;
            if (starts && rest[0] == ':') { // A role, such as :sub:`2`.
                const std::size_t end = rest.substr(0, 40).find(":`", 1);
                if (end != std::string_view::npos && rest.substr(1, end - 1).find_first_of(" \n") == std::string_view::npos) {
                    const std::size_t stop = rest.substr(0, 5000).find('`', end + 2);
                    if (stop != std::string_view::npos) {
                        const std::string role(rest.substr(1, end - 1)), inner = EscapeHtml(rest.substr(end + 2, stop - end - 2));
                        const std::string tag = role == "sub" || role == "sup" ? role : role == "strong" ? "b" : role == "emphasis" ? "i" : "code";
                        out += "<" + tag + ">" + inner + "</" + tag + ">";
                        i += stop + 1;
                        continue;
                    }
                }
            }
            if (starts && rest[0] == '`') {
                const std::size_t end = rest.substr(0, 5000).find('`', 1);
                if (end != std::string_view::npos) {
                    std::string_view inner = rest.substr(1, end - 1);
                    std::size_t after = end + 1;
                    while (after < rest.size() && rest[after] == '_') ++after;
                    std::string address;
                    const std::size_t open = inner.rfind('<');
                    if (inner.ends_with('>') && open != std::string_view::npos) {
                        address = inner.substr(open + 1, inner.size() - open - 2);
                        inner = Trim(inner.substr(0, open));
                    } else if (const auto target = targets_.find(Lower(inner)); target != targets_.end()) {
                        address = target->second;
                    }
                    const std::string label = EscapeHtml(inner);
                    if (after > end + 1) out += address.empty() ? label : "<a href=\"" + EscapeHtml(address) + "\">" + label + "</a>";
                    else out += "<cite>" + label + "</cite>";
                    i += after;
                    continue;
                }
            }
            if (starts && isalpha(static_cast<unsigned char>(rest[0]))) { // A reference, such as Python_.
                const std::size_t end = std::min(rest.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-."), rest.size());
                if (end < rest.size() && rest[end] == '_') {
                    if (const auto target = targets_.find(Lower(rest.substr(0, end))); target != targets_.end()) {
                        out += "<a href=\"" + EscapeHtml(target->second) + "\">" + EscapeHtml(rest.substr(0, end)) + "</a>";
                        i += end + 1;
                        continue;
                    }
                }
                out += EscapeHtml(rest.substr(0, end));
                i += end;
                continue;
            }
            out += rest[0] == '\n' ? " " : EscapeHtml(rest.substr(0, 1));
            ++i;
        }
        return out;
    }

    // The lines from "at" that are indented by at least "indent", dedented.
    static std::vector<std::string> Indented(const std::vector<std::string>& lines, std::size_t& at, std::size_t indent) {
        std::vector<std::string> inner;
        for (; at < lines.size() && (Trim(lines[at]).empty() || IndentOf(lines[at]) >= indent); ++at) {
            inner.push_back(Trim(lines[at]).empty() ? std::string{} : lines[at].substr(indent));
        }
        while (!inner.empty() && inner.back().empty()) inner.pop_back();
        return inner;
    }

    static std::string Verbatim(const std::vector<std::string>& lines, std::string_view language) {
        std::string code;
        for (const std::string& line : lines) code += line + "\n";
        return "<pre lang=\"" + EscapeHtml(language) + "\">" + EscapeHtml(code) + "</pre>";
    }

    static std::string LiteralAfter(const std::vector<std::string>& lines, std::size_t& at) {
        while (at < lines.size() && Trim(lines[at]).empty()) ++at;
        if (at >= lines.size() || IndentOf(lines[at]) == 0) return {};
        return Verbatim(Indented(lines, at, IndentOf(lines[at])), "");
    }

    std::string Directive(const std::vector<std::string>& lines, std::size_t& at, int depth) {
        const std::string_view line = Trim(lines[at]);
        const std::size_t begin = at++;
        const std::size_t colons = line.find("::");
        std::size_t next = at;
        while (next < lines.size() && Trim(lines[next]).empty()) ++next;
        const std::size_t indent = next < lines.size() ? IndentOf(lines[next]) : 0;
        std::vector<std::string> body = indent > IndentOf(lines[begin]) ? Indented(lines, at, indent) : std::vector<std::string>{};
        const std::string name = colons == std::string_view::npos ? std::string{} : Lower(Trim(line.substr(2, colons - 2)));
        if (name.empty() || name.find(' ') != std::string::npos) return {}; // A comment or link target.
        const std::string argument(Trim(line.substr(colons + 2)));
        std::map<std::string, std::string> options;
        while (!body.empty() && body[0].starts_with(':') && body[0].find(':', 1) != std::string::npos) {
            const std::size_t end = body[0].find(':', 1);
            options[body[0].substr(1, end - 1)] = Trim(std::string_view(body[0]).substr(end + 1));
            body.erase(body.begin());
        }
        while (!body.empty() && body[0].empty()) body.erase(body.begin());
        if (name == "code-block" || name == "code" || name == "sourcecode") return Verbatim(body, argument == "text" ? "" : argument);
        if (name == "image" || name == "figure") {
            std::string html = "<p><img src=\"" + EscapeHtml(argument) + "\" alt=\"" + EscapeHtml(options["alt"]) + "\"";
            if (!options["width"].empty()) html += " width=\"" + EscapeHtml(options["width"]) + "\"";
            return html + "></p>" + Nested(body, depth);
        }
        if (name == "list-table") return ListTable(body, options["header-rows"] == "1");
        static const std::map<std::string, std::string> kAlerts = {{"note", "NOTE"}, {"seealso", "NOTE"}, {"tip", "TIP"}, {"hint", "TIP"}, {"important", "IMPORTANT"},
            {"attention", "WARNING"}, {"warning", "WARNING"}, {"caution", "CAUTION"}, {"danger", "CAUTION"}, {"error", "CAUTION"}};
        if (const auto alert = kAlerts.find(name); alert != kAlerts.end()) {
            if (!argument.empty()) body.insert(body.begin(), argument);
            return "<blockquote alert=" + alert->second + ">" + Nested(body, depth) + "</blockquote>";
        }
        if (name == "rubric" || name == "topic" || name == "sidebar") return "<p><b>" + Inline(argument) + "</b></p>" + Nested(body, depth);
        // Anything else keeps its source.
        std::vector<std::string> source(lines.begin() + static_cast<std::ptrdiff_t>(begin), lines.begin() + static_cast<std::ptrdiff_t>(at));
        while (!source.empty() && Trim(source.back()).empty()) source.pop_back();
        return Verbatim(source, "rst");
    }

    std::string Nested(const std::vector<std::string>& lines, int depth) { return depth < kMaxNesting ? Blocks(lines, depth + 1) : Verbatim(lines, ""); }

    std::string ListTable(const std::vector<std::string>& lines, bool header) const {
        std::string html = "<table>", cell;
        bool row = false, open = false;
        const char* tag = header ? "th" : "td";
        const auto endCell = [&] {
            if (open) html += std::string("<") + tag + ">" + Inline(Trim(cell)) + "</" + tag + ">";
            open = false;
            cell.clear();
        };
        for (const std::string& line : lines) {
            std::string_view text = Trim(line);
            const bool newRow = line.starts_with("* ");
            if (newRow) {
                endCell();
                if (row) html += "</tr>", tag = "td";
                html += "<tr>";
                row = true;
                text = Trim(text.substr(1));
            }
            if ((newRow || IndentOf(line) == 2) && (text.starts_with("- ") || text == "-")) {
                endCell();
                open = true;
                text.remove_prefix(1);
            }
            cell += std::string(Trim(text)) + "\n";
        }
        endCell();
        return html + (row ? "</tr></table>" : "</table>");
    }

    // "=====  =====" borders with columns between them.
    std::string SimpleTable(const std::vector<std::string>& lines, std::size_t& at) const {
        const std::string& border = lines[at];
        std::vector<std::pair<std::size_t, std::size_t>> columns;
        for (std::size_t i = 0; columns.size() < 200 && (i = border.find('=', i)) != std::string::npos;) {
            const std::size_t end = std::min(border.find(' ', i), border.size());
            columns.emplace_back(i, end);
            i = end;
        }
        std::vector<std::vector<std::string>> rows;
        std::size_t header = 0, borders = 1, i = at + 1;
        for (; i < lines.size() && borders < 3; ++i) {
            if (Trim(lines[i]).empty()) {
                if (borders == 2) break;
                continue;
            }
            if (lines[i].find_first_not_of("= ") == std::string::npos) {
                if (++borders == 2) header = rows.size();
                continue;
            }
            std::vector<std::string> row;
            for (std::size_t c = 0; c < columns.size(); ++c) {
                const std::size_t from = std::min(columns[c].first, lines[i].size());
                const std::size_t to = c + 1 < columns.size() ? columns[c + 1].first : lines[i].size();
                row.emplace_back(Trim(std::string_view(lines[i]).substr(from, to > from ? to - from : 0)));
            }
            if (!rows.empty() && row[0].empty()) {
                for (std::size_t c = 0; c < row.size(); ++c) rows.back()[c] += " " + row[c];
            } else {
                rows.push_back(std::move(row));
            }
        }
        at = i;
        if (borders < 3) header = 0; // Two borders only: no header row.
        std::string html = "<table>";
        for (std::size_t r = 0; r < rows.size(); ++r) {
            html += "<tr>";
            for (const std::string& cell : rows[r]) html += (r < header ? "<th>" : "<td>") + Inline(Trim(cell)) + (r < header ? "</th>" : "</td>");
            html += "</tr>";
        }
        return html + "</table>";
    }

    std::string Blocks(const std::vector<std::string>& lines, int depth) {
        std::string html;
        for (std::size_t i = 0; i < lines.size();) {
            const std::string_view line = Trim(lines[i]);
            if (line.empty()) {
                ++i;
                continue;
            }
            const std::size_t indent = IndentOf(lines[i]);
            const bool over = IsUnderline(line) && indent == 0 && i + 2 < lines.size() && !Trim(lines[i + 1]).empty() && Trim(lines[i + 2]) == line;
            if (over || (i + 1 < lines.size() && indent == 0 && IsUnderline(lines[i + 1]) && !IsUnderline(line) && Trim(lines[i + 1]).size() + 2 >= line.size())) {
                const std::string style = std::string(1, over ? line[0] : Trim(lines[i + 1])[0]) + (over ? "o" : "");
                auto level = std::ranges::find(styles_, style);
                if (level == styles_.end()) level = styles_.insert(styles_.end(), style);
                const std::string number = std::to_string(std::min<std::ptrdiff_t>(level - styles_.begin() + 1, 6));
                html += "<h" + number + ">" + Inline(over ? Trim(lines[i + 1]) : line) + "</h" + number + ">";
                i += over ? 3 : 2;
                continue;
            }
            if (line.size() >= 4 && IsUnderline(line)) {
                html += "<hr>";
                ++i;
                continue;
            }
            if (line.starts_with("==") && line.find(" ==") != std::string_view::npos && line.find_first_not_of("= ") == std::string_view::npos) {
                html += SimpleTable(lines, i);
                continue;
            }
            if (line.starts_with("+--") && line.ends_with("+")) { // Grid tables keep their drawing.
                std::vector<std::string> grid;
                for (; i < lines.size() && !Trim(lines[i]).empty(); ++i) grid.push_back(lines[i]);
                html += Verbatim(grid, "");
                continue;
            }
            if (line == ".." || line.starts_with(".. ")) {
                html += Directive(lines, i, depth);
                continue;
            }
            bool ordered = false;
            if (std::size_t marker = ListMarker(lines[i], ordered)) {
                const bool kind = ordered;
                html += kind ? "<ol>" : "<ul>";
                while (i < lines.size() && (marker = ListMarker(lines[i], ordered)) != 0 && ordered == kind) {
                    std::vector<std::string> item{lines[i].substr(marker)};
                    ++i;
                    for (std::string& more : Indented(lines, i, marker)) item.push_back(std::move(more));
                    std::string inner = Nested(item, depth);
                    if (inner.starts_with("<p>") && inner.find("<p>", 3) == std::string::npos) {
                        const std::size_t end = inner.find("</p>");
                        inner = inner.substr(3, end - 3) + inner.substr(end + 4); // Tight items need no paragraph.
                    }
                    html += "<li>" + inner + "</li>";
                }
                html += kind ? "</ol>" : "</ul>";
                continue;
            }
            if (indent > 0) {
                html += "<blockquote>" + Nested(Indented(lines, i, indent), depth) + "</blockquote>";
                continue;
            }
            std::string paragraph(line);
            for (++i; i < lines.size() && !Trim(lines[i]).empty(); ++i) paragraph += "\n" + std::string(Trim(lines[i]));
            const bool literal = paragraph.ends_with("::");
            if (literal) paragraph.resize(paragraph.size() - (paragraph == "::" || paragraph.ends_with(" ::") ? 2 : 1));
            if (!Trim(paragraph).empty()) html += "<p>" + Inline(Trim(paragraph)) + "</p>";
            if (literal) html += LiteralAfter(lines, i);
        }
        return html;
    }

    std::vector<std::string> lines_;
    std::map<std::string, std::string, std::less<>> targets_;
    std::vector<std::string> styles_; // Heading underlines in order of first use.
};

class ReStructuredText final : public LineWriter {
public:
    using LineWriter::LineWriter;

private:
    static std::size_t Width(std::string_view text) {
        // Wide characters take two columns; an underline may be too long.
        std::size_t width = 0;
        for (const char c : text) width += (c & 0xC0) == 0x80 ? 0 : static_cast<unsigned char>(c) >= 0xE0 ? 2 : 1;
        return width;
    }
    std::string Escape(const std::string& text) override {
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i) {
            const char c = text[i];
            const bool risky = c == '*' || c == '`' || c == '\\' || c == '|' || (c == '_' && (i + 1 == text.size() || !isalnum(static_cast<unsigned char>(text[i + 1]))));
            if (risky) out += '\\';
            out += c;
        }
        return out;
    }
    std::string Heading(int level, const std::string& text) override {
        return text + "\n" + std::string(std::max<std::size_t>(Width(text), 3), "=-~^\"'"[level - 1]);
    }
    std::string Code(const std::string& code, const std::string& language) override {
        return ".. code-block:: " + (language.empty() ? "text" : language) + "\n\n" + IndentLines(code, "   ", "   ");
    }
    std::string Quote(const Node& node) override {
        const std::string alert = Lower(node.Attribute("alert"));
        if (!alert.empty()) return ".. " + alert + "::\n\n" + IndentLines(Blocks(node.children), "   ", "   ");
        return IndentLines(Blocks(node.children), "    ", "    ");
    }
    std::string List(const Node& node) override {
        std::string out;
        int number = 1;
        for (const Node* item : Items(node)) {
            const std::string marker = node.Is("ol") ? std::to_string(number++) + ". " : "- ";
            const std::string text = Blocks(item->children);
            out += (out.empty() ? "" : text.find("\n\n") == std::string::npos ? "\n" : "\n\n") + IndentLines(text, marker, std::string(marker.size(), ' '));
        }
        return out;
    }
    std::string Table(const std::vector<Row>& rows) override {
        std::string out = ".. list-table::\n";
        const bool header = std::ranges::all_of(rows[0], [](const Node* cell) { return cell->Is("th"); });
        if (header) out += "   :header-rows: 1\n";
        std::size_t columns = 0;
        for (const Row& row : rows) columns = std::max(columns, row.size());
        for (const Row& row : rows) {
            for (std::size_t c = 0; c < columns; ++c) out += std::string("\n   ") + (c ? "  - " : "* - ") + (c < row.size() ? InlineAll(row[c]->children) : "");
        }
        return out;
    }
    std::string Span(const Node& node, const std::string& inner) override {
        const std::string& tag = node.tag;
        // reStructuredText cannot nest inline markup.
        const bool nested = inner.find_first_of("*`") != std::string::npos && tag != "code";
        if (nested && tag != "span") report_.Add("nested formatting was reduced to one level");
        if (!node.Attribute("style").empty()) report_.Add("colours, sizes and fonts were dropped");
        if (nested) return tag == "sub" || tag == "sup" ? "\\ " + inner + "\\ " : inner;
        if (tag == "strong" || tag == "b") return "**" + inner + "**";
        if (tag == "em" || tag == "i") return "*" + inner + "*";
        if (tag == "code" || tag == "kbd") return "``" + inner + "``";
        if (tag == "sub" || tag == "sup") return "\\ :" + tag + ":`" + inner + "`\\ ";
        if (tag == "a" && !node.Attribute("href").empty()) return "`" + inner + " <" + std::string(node.Attribute("href")) + ">`__";
        if (tag == "ins" || tag == "u" || tag == "del" || tag == "s") report_.Add("underline and strikethrough were dropped");
        return inner;
    }
    std::string Image(const std::string& source, const std::string& alt) override { return "\n\n.. image:: " + source + (alt.empty() ? "" : "\n   :alt: " + alt) + "\n\n"; }
    std::string Break() override {
        report_.Add("line breaks inside paragraphs were joined");
        return " ";
    }
};

class PlainTextWriter final : public LineWriter {
public:
    using LineWriter::LineWriter;

private:
    std::string Escape(const std::string& text) override { return text; }
    std::string Heading(int, const std::string& text) override { return text; }
    std::string Code(const std::string& code, const std::string& language) override {
        if (!language.empty()) report_.Add("the languages of code blocks were left out");
        return code;
    }
    std::string Quote(const Node& node) override { return IndentLines(Blocks(node.children), "    ", "    "); }
    std::string List(const Node& node) override {
        std::string out;
        int number = 1;
        for (const Node* item : Items(node)) {
            const std::string marker = node.Is("ol") ? std::to_string(number++) + ". " : "- ";
            std::string text = Blocks(item->children);
            ReplaceAll(text, "\n\n", "\n");
            out += (out.empty() ? "" : "\n") + IndentLines(text, marker, std::string(marker.size(), ' '));
        }
        return out;
    }
    std::string Table(const std::vector<Row>& rows) override {
        std::string out;
        for (std::size_t r = 0; r < rows.size(); ++r) {
            if (r) out += '\n';
            for (std::size_t c = 0; c < rows[r].size(); ++c) out += (c ? "\t" : "") + InlineAll(rows[r][c]->children);
        }
        return out;
    }
    std::string Span(const Node& node, const std::string& inner) override {
        report_.Add("formatting was dropped");
        const std::string href(node.Attribute("href"));
        return node.Is("a") && !href.empty() && !href.starts_with('#') && href != inner ? inner + " (" + href + ")" : inner;
    }
    std::string Image(const std::string&, const std::string& alt) override {
        report_.Add("pictures were replaced by their descriptions");
        return alt;
    }
};

} // namespace

Node ReadReStructuredText(std::string_view source) { return ParseHtml(Reader(source).Read()); }
std::string WriteReStructuredText(const Node& document, Report& report) { return ReStructuredText(report).Write(document); }

Node ReadPlainText(std::string_view source) {
    std::string html;
    bool inside = false;
    for (const std::string& line : Lines(source)) {
        if (Trim(line).empty()) {
            if (inside) html += "</p>";
            inside = false;
        } else {
            html += (inside ? "<br>" : "<p>") + EscapeHtml(line);
            inside = true;
        }
    }
    return ParseHtml(html);
}
std::string WritePlainText(const Node& document, Report& report) { return PlainTextWriter(report).Write(document); }

} // namespace mdpp::convert
