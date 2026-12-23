// SPDX-License-Identifier: MIT
// reStructuredText, as used by Sphinx and Python projects.
#include <algorithm>
#include <map>
#include <utility>

#include "markup.h"

namespace mdpp::convert {
namespace {

constexpr int kMaxNesting = 20;
constexpr std::string_view kUnderlines = "=-~^\"'#*+:.`_";

std::size_t IndentOf(std::string_view line) { return std::min(line.find_first_not_of(' '), line.size()); }

bool IsUnderline(std::string_view line) {
    line = Trim(line);
    return line.size() >= 2 && kUnderlines.find(line[0]) != std::string_view::npos && line.find_first_not_of(line[0]) == std::string_view::npos;
}

// Where a column of a drawn table is in this line, in bytes: letters take one to
// four, and those of East Asia fill two columns.
std::size_t At(std::string_view line, std::size_t column) {
    std::size_t i = 0;
    for (std::size_t at = 0; i < line.size() && at < column; ++at) {
        const auto lead = static_cast<unsigned char>(line[i]);
        const std::size_t length = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
        const bool wide = length == 4 || (length == 3 && ((lead >= 0xE3 && lead <= 0xED && !(lead == 0xED && line.size() > i + 1 && static_cast<unsigned char>(line[i + 1]) >= 0x9F)) ||
                          (lead == 0xEF && line.size() > i + 1 && static_cast<unsigned char>(line[i + 1]) >= 0xBC)));
        if (wide) ++at;
        i = std::min(i + length, line.size());
    }
    return i;
}

// The end of ":Name:" at the start of a line, or 0.
std::size_t Field(std::string_view line) {
    if (line.size() < 3 || line[0] != ':' || line[1] == ':' || line[1] == ' ') return 0;
    const std::size_t end = line.substr(0, 100).find(':', 1);
    return end != std::string_view::npos && line.substr(0, end).find('`') == std::string_view::npos && (end + 1 == line.size() || line[end + 1] == ' ') ? end + 1 : 0;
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
            // docutils does the same. Trim drops them, so a line would not be what it is taken for, forever.
            std::ranges::replace_if(line, [](char c) { return c == '\f' || c == '\v'; }, ' ');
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

    Node Read() {
        Node document = ParseHtml(Blocks(lines_, 0) + notes_);
        SettleFootnotes(document);
        return document;
    }

private:
    // The name of a footnote by what stands in its brackets; empty if it is none.
    // "#" and "*" count up, once for the references and once for the notes.
    static std::string NoteName(std::string_view label, int (&counted)[2]) {
        if (label == "#") return "auto" + std::to_string(++counted[0]);
        if (label == "*") return "mark" + std::to_string(++counted[1]);
        if (label.starts_with('#')) label.remove_prefix(1);
        const bool plain = !label.empty() && label.size() < 40 && std::ranges::all_of(label, [](unsigned char c) { return isalnum(c) || c == '-' || c == '_' || c == '.'; });
        std::string name(plain ? label : std::string_view{});
        std::ranges::replace(name, '.', '-');
        return name;
    }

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
            if (rest[0] == '[') {
                const std::size_t end = rest.substr(0, 45).find("]_");
                if (end != std::string_view::npos) {
                    if (const std::string name = NoteName(rest.substr(1, end - 1), references_); !name.empty()) {
                        if (out.ends_with(' ')) out.pop_back(); // It is raised, right after the word.
                        out += "<fnref name=" + name + "></fnref>";
                        i += end + 2;
                        continue;
                    }
                }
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
        if (line.starts_with(".. [")) { // A footnote or citation.
            const std::size_t end = line.substr(0, 50).find(']');
            const std::string note = end == std::string_view::npos ? std::string{} : NoteName(line.substr(4, end - 4), given_);
            if (!note.empty()) {
                body.insert(body.begin(), std::string(Trim(line.substr(end + 1))));
                notes_ += "<fnote name=" + note + ">" + Nested(body, depth) + "</fnote>";
                return {};
            }
        }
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
                const std::size_t from = At(lines[i], columns[c].first);
                const std::size_t to = c + 1 < columns.size() ? At(lines[i], columns[c + 1].first) : lines[i].size();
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

    // One block that is only a paragraph, without the paragraph.
    static std::string Unwrapped(std::string inner) {
        if (inner.starts_with("<p>") && inner.find("<p>", 3) == std::string::npos) {
            const std::size_t end = inner.find("</p>");
            inner = inner.substr(3, end - 3) + inner.substr(end + 4);
        }
        return inner;
    }

    // Drawn with + - | and =. Cells that span others leave gaps in the grid: then empty.
    std::string GridTable(const std::vector<std::string>& grid, int depth) {
        std::vector<std::size_t> edges;
        for (std::size_t i = 0; i < grid[0].size() && edges.size() < 200; ++i) {
            if (grid[0][i] == '+') edges.push_back(i);
        }
        std::string rows;
        std::vector<std::vector<std::string>> cells(edges.size() - 1);
        bool header = false;
        for (std::size_t r = 1; r < grid.size(); ++r) {
            const std::string_view line = grid[r];
            const bool border = line.starts_with('+');
            for (std::size_t c = 0; c < edges.size(); ++c) {
                const std::size_t at = At(line, edges[c]);
                if (at >= line.size() || line[at] != (border ? '+' : '|')) return {};
                if (!c) continue;
                const std::size_t from = At(line, edges[c - 1]) + 1;
                const std::string_view cell = line.substr(from, at - from);
                if (border && cell.find_first_not_of("-=") != std::string_view::npos) return {};
                if (!border) cells[c - 1].emplace_back(cell.starts_with(' ') ? cell.substr(1, cell.find_last_not_of(' ')) : Trim(cell));
            }
            if (!border) continue;
            const bool heads = line.find('=') != std::string_view::npos && !header && rows.empty();
            header = header || heads;
            const std::string tag = heads ? "th>" : "td>";
            rows += "<tr>";
            for (std::vector<std::string>& cell : cells) rows += "<" + tag + Unwrapped(Nested(std::exchange(cell, {}), depth)) + "</" + tag;
            rows += "</tr>";
        }
        return "<table>" + rows + "</table>";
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
            if (line.starts_with("+--") && line.ends_with("+")) {
                std::vector<std::string> grid;
                for (; i < lines.size() && !Trim(lines[i]).empty(); ++i) grid.emplace_back(Trim(lines[i]));
                const std::string table = grid.back().starts_with('+') ? GridTable(grid, depth) : std::string{};
                html += table.empty() ? Verbatim(grid, "") : table; // One that is not understood keeps its drawing.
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
                    html += "<li>" + Unwrapped(Nested(item, depth)) + "</li>"; // Tight items need no paragraph.
                }
                html += kind ? "</ol>" : "</ul>";
                continue;
            }
            if (indent > 0) {
                html += "<blockquote>" + Nested(Indented(lines, i, indent), depth) + "</blockquote>";
                continue;
            }
            if (Field(line)) { // ":Name: words", one under the other.
                std::string fields;
                for (std::size_t end; i < lines.size() && (end = Field(lines[i])) != 0;) {
                    std::string words(Trim(std::string_view(lines[i]).substr(end)));
                    const std::string name = Inline(std::string_view(lines[i]).substr(1, end - 2));
                    ++i;
                    for (const std::string& more : Indented(lines, i, 1)) words += " " + std::string(Trim(more));
                    fields += (fields.empty() ? "<b>" : "<br><b>") + name + ":</b> " + Inline(Trim(words));
                }
                html += "<p>" + fields + "</p>";
                continue;
            }
            const auto defines = [&](std::size_t at) { // A term, and its meaning indented right below.
                return at + 1 < lines.size() && !Trim(lines[at]).empty() && IndentOf(lines[at]) == 0 && !Trim(lines[at + 1]).empty() && IndentOf(lines[at + 1]) > 0 && !lines[at].ends_with("::") && !lines[at].starts_with("..");
            };
            if (defines(i)) {
                html += "<dl>";
                while (defines(i)) {
                    html += "<dt>" + Inline(Trim(lines[i])) + "</dt>";
                    ++i;
                    html += "<dd>" + Unwrapped(Nested(Indented(lines, i, IndentOf(lines[i])), depth)) + "</dd>";
                }
                html += "</dl>";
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
    std::string notes_;
    mutable int references_[2] = {};
    int given_[2] = {};
};

} // namespace

Node ReadReStructuredText(std::string_view source) { return Reader(source).Read(); }

} // namespace mdpp::convert
