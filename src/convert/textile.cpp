// Textile, as used by Redmine and Textpattern.
#include <algorithm>

#include "light_markup.h"

namespace mdpp::convert {
namespace {

constexpr int kMaxNesting = 20;

bool IsWord(char c) { return isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }

std::string InlineHtml(std::string_view text, int depth = 0) {
    std::string out;
    std::size_t i = 0;
    // Positions of delimiters with no partner ahead, so that is asked only once.
    std::string hopeless;
    while (i < text.size()) {
        const char c = text[i];
        const bool starts = i == 0 || !IsWord(text[i - 1]);
        if (c == '\n') {
            out += "<br>";
            ++i;
            continue;
        }
        if (text.substr(i, 2) == "==") {
            if (const std::size_t end = text.find("==", i + 2); end != std::string_view::npos) {
                out += EscapeHtml(text.substr(i + 2, end - i - 2));
                i = end + 2;
                continue;
            }
        }
        if (c == '@' && starts) {
            if (const std::size_t end = text.find('@', i + 1); end != std::string_view::npos && end > i + 1) {
                out += "<code>" + EscapeHtml(text.substr(i + 1, end - i - 1)) + "</code>";
                i = end + 1;
                continue;
            }
        }
        if (c == '"' && starts) {
            const std::size_t end = text.substr(0, std::min(text.size(), i + 2000)).find("\":", i + 1);
            if (end != std::string_view::npos && end > i + 1) {
                std::size_t stop = std::min(text.find_first_of(" \t\n<>\"|", end + 2), text.size());
                while (stop > end + 2 && std::string_view(".,;:!?)").find(text[stop - 1]) != std::string_view::npos) --stop;
                if (stop > end + 2) {
                    std::string_view label = text.substr(i + 1, end - i - 1);
                    out += "<a href=\"" + EscapeHtml(text.substr(end + 2, stop - end - 2)) + "\">" + (depth < kMaxNesting ? InlineHtml(label, depth + 1) : EscapeHtml(label)) + "</a>";
                    i = stop;
                    continue;
                }
            }
        }
        if (c == '!' && starts) {
            const std::size_t end = text.find_first_of("! \n", i + 1);
            if (end != std::string_view::npos && text[end] == '!' && end > i + 1) {
                std::string_view source = text.substr(i + 1, end - i - 1);
                std::string alt;
                if (source.ends_with(')') && source.find('(') != std::string_view::npos) {
                    const std::size_t open = source.find('(');
                    alt = source.substr(open + 1, source.size() - open - 2);
                    source = source.substr(0, open);
                }
                out += "<img src=\"" + EscapeHtml(source) + "\" alt=\"" + EscapeHtml(alt) + "\">";
                i = end + 1;
                continue;
            }
        }
        if (c == '%' && starts && text.substr(i, 2) == "%{") {
            const std::size_t brace = text.find('}', i), end = brace == std::string_view::npos ? brace : text.find('%', brace);
            if (end != std::string_view::npos && depth < kMaxNesting) {
                out += "<span style=\"" + EscapeHtml(text.substr(i + 2, brace - i - 2)) + "\">" + InlineHtml(text.substr(brace + 1, end - brace - 1), depth + 1) + "</span>";
                i = end + 1;
                continue;
            }
        }
        struct Pair {
            std::string_view mark;
            const char* tag;
        };
        static constexpr Pair kPairs[] = {{"**", "b"}, {"__", "i"}, {"??", "cite"}, {"*", "strong"}, {"_", "em"}, {"-", "del"}, {"+", "ins"}, {"^", "sup"}, {"~", "sub"}};
        bool matched = false;
        for (const auto& [mark, tag] : kPairs) {
            if (text.substr(i, mark.size()) != mark) continue;
            const std::size_t from = i + mark.size();
            const bool allowed = starts || mark == "^" || mark == "~";
            if (!allowed || depth >= kMaxNesting || from >= text.size() || text[from] == ' ' || text[from] == '\n' || text[from] == mark[0] || hopeless.find(mark[0]) != std::string::npos) break;
            std::size_t end = from;
            while ((end = text.find(mark, end + 1)) != std::string_view::npos) {
                const bool closes = text[end - 1] != ' ' && (end + mark.size() == text.size() || !IsWord(text[end + mark.size()]) || mark == "^" || mark == "~");
                if (closes) break;
            }
            if (end == std::string_view::npos) {
                hopeless += mark[0];
                break;
            }
            out += std::string("<") + tag + ">" + InlineHtml(text.substr(from, end - from), depth + 1) + "</" + tag + ">";
            i = end + mark.size();
            matched = true;
            break;
        }
        if (matched) continue;
        out += EscapeHtml(text.substr(i, 1));
        ++i;
    }
    return out;
}

struct BlockStart {
    std::string name;
    std::string align;
    std::string language;
    std::size_t length = 0; // Up to the text; 0 if this is no block start.
    bool extended = false;
};

BlockStart ParseStart(std::string_view line) {
    BlockStart start;
    std::size_t i = 0;
    while (i < line.size() && i < 9 && isalnum(static_cast<unsigned char>(line[i]))) ++i;
    const std::string name(line.substr(0, i));
    const bool known = name == "p" || name == "bq" || name == "bc" || name == "pre" || name == "notextile" ||
                       (name.size() == 2 && name[0] == 'h' && name[1] >= '1' && name[1] <= '6');
    if (!known) return start;
    while (i < line.size() && line[i] != '.') {
        const char c = line[i];
        const char close = c == '(' ? ')' : c == '{' ? '}' : c == '[' ? ']' : '\0';
        if (close) {
            const std::size_t end = line.find(close, i);
            if (end == std::string_view::npos) return start;
            if (c == '(' && name == "bc") start.language = line.substr(i + 1, end - i - 1);
            i = end + 1;
        } else if (c == '=' || c == '>' || c == '<') {
            start.align = c == '=' ? "center" : c == '>' ? "right" : "left";
            ++i;
        } else {
            return start;
        }
    }
    if (i < line.size() && line.substr(i, 2) == "..") start.extended = true, ++i;
    if (i >= line.size() || line[i] != '.' || (i + 1 < line.size() && line[i + 1] != ' ')) return start;
    start.name = name;
    start.length = std::min(i + 2, line.size());
    return start;
}

std::size_t Marks(const std::string& line, char& kind) {
    const std::size_t count = std::min(line.find_first_not_of("*#"), line.size());
    if (count == 0 || count > kMaxNesting || count >= line.size() || line[count] != ' ') return 0;
    kind = line[count - 1];
    return count;
}

class Textile final : public LineWriter {
public:
    using LineWriter::LineWriter;

private:
    std::string Escape(const std::string& text) override {
        // Only text that would be read as markup needs protection.
        const std::string html = InlineHtml(text);
        return html == EscapeHtml(text) ? text : "==" + text + "==";
    }
    std::string Heading(int level, const std::string& text) override { return "h" + std::to_string(level) + ". " + text; }
    std::string Code(const std::string& code, const std::string& language) override {
        const bool blank = code.find("\n\n") != std::string::npos;
        return "bc" + (language.empty() ? "" : "(" + language + ")") + (blank ? ".. " : ". ") + code + (blank ? "\n\np. " : "");
    }
    std::string Quote(const Node& node) override {
        std::string out;
        for (const std::string& line : Lines(Blocks(node.children))) {
            if (!line.empty()) out += (out.empty() ? "" : "\n") + line;
        }
        return "bq. " + out;
    }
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
        std::string out;
        for (const Row& row : rows) {
            out += out.empty() ? "|" : "\n|";
            for (const Node* cell : row) {
                std::string start = cell->Is("th") ? "_" : "";
                if (!cell->Attribute("colspan").empty()) start += "\\" + std::string(cell->Attribute("colspan"));
                if (!cell->Attribute("rowspan").empty()) start += "/" + std::string(cell->Attribute("rowspan"));
                const std::string align(cell->Attribute("align"));
                if (align == "center") start += "=";
                if (align == "right") start += ">";
                out += (start.empty() ? "" : start + ". ") + InlineAll(cell->children) + "|";
            }
        }
        return out;
    }
    std::string Span(const Node& node, const std::string& inner) override {
        const std::string& tag = node.tag;
        const auto around = [&](const std::string& mark) { return mark + inner + mark; };
        if (tag == "strong" || tag == "b") return around("*");
        if (tag == "em" || tag == "i") return around("_");
        if (tag == "del" || tag == "s") return around("-");
        if (tag == "ins" || tag == "u") return around("+");
        if (tag == "sup") return around("^");
        if (tag == "sub") return around("~");
        if (tag == "code" || tag == "kbd") return around("@");
        if (tag == "a" && !node.Attribute("href").empty()) return "\"" + inner + "\":" + std::string(node.Attribute("href"));
        if (!node.Attribute("style").empty()) return "%{" + std::string(node.Attribute("style")) + "}" + inner + "%";
        return inner;
    }
    std::string Image(const std::string& source, const std::string& alt) override { return "!" + source + (alt.empty() ? "" : "(" + alt + ")") + "!"; }
    std::string Rule() override { return "<hr>"; }
    std::string Paragraph(const std::string& text, const std::string& align) override {
        if (align == "center") return "p=. " + text;
        if (align == "right") return "p>. " + text;
        return ParseStart(text).length || text[0] == '|' || text[0] == '#' ? "p. " + text : text;
    }
};

} // namespace

Node ReadTextile(std::string_view source) {
    const std::vector<std::string> lines = Lines(source);
    std::string html;
    for (std::size_t i = 0; i < lines.size();) {
        if (Trim(lines[i]).empty()) {
            ++i;
            continue;
        }
        const BlockStart start = ParseStart(lines[i]);
        std::string body = lines[i].substr(start.length);
        char kind = 0;
        if (!start.length && Marks(lines[i], kind)) {
            std::vector<char> open;
            for (; i < lines.size(); ++i) {
                const std::size_t depth = Marks(lines[i], kind);
                if (!depth) break;
                while (open.size() > depth || (open.size() == depth && open.back() != kind)) {
                    html += open.back() == '#' ? "</li></ol>" : "</li></ul>";
                    open.pop_back();
                }
                if (open.size() == depth) html += "</li>";
                while (open.size() < depth) {
                    html += kind == '#' ? "<ol>" : "<ul>";
                    open.push_back(kind);
                    if (open.size() < depth) html += "<li>";
                }
                html += "<li>" + InlineHtml(std::string_view(lines[i]).substr(depth + 1));
            }
            for (; !open.empty(); open.pop_back()) html += open.back() == '#' ? "</li></ol>" : "</li></ul>";
            continue;
        }
        if (!start.length && lines[i][0] == '|') {
            html += "<table>";
            for (; i < lines.size() && lines[i].starts_with('|'); ++i) {
                html += "<tr>";
                std::string_view row = Trim(lines[i]);
                row.remove_prefix(1);
                while (!row.empty()) {
                    const std::size_t end = std::min(row.find('|'), row.size());
                    std::string_view cell = row.substr(0, end);
                    row.remove_prefix(std::min(end + 1, row.size()));
                    std::string tag = "td", attributes;
                    const std::size_t dot = cell.find(". ");
                    if (dot != std::string_view::npos && dot > 0 && dot < 8 && cell.substr(0, dot).find_first_not_of("_\\/=<>0123456789") == std::string_view::npos) {
                        for (std::size_t j = 0; j < dot; ++j) {
                            const char c = cell[j];
                            const std::string number(cell.substr(j + 1, cell.substr(j + 1).find_first_not_of("0123456789")));
                            if (c == '_') tag = "th";
                            if (c == '=') attributes += " align=center";
                            if (c == '>') attributes += " align=right";
                            if (c == '\\') attributes += " colspan=\"" + number + "\"";
                            if (c == '/') attributes += " rowspan=\"" + number + "\"";
                        }
                        cell.remove_prefix(dot + 2);
                    }
                    html += "<" + tag + attributes + ">" + InlineHtml(Trim(cell)) + "</" + tag + ">";
                }
                html += "</tr>";
            }
            html += "</table>";
            continue;
        }
        const bool verbatim = start.name == "bc" || start.name == "pre";
        for (++i; i < lines.size(); ++i) {
            if (Trim(lines[i]).empty()) {
                // An extended block runs until the next block start.
                std::size_t next = i;
                while (next < lines.size() && Trim(lines[next]).empty()) ++next;
                if (!start.extended || next == lines.size() || ParseStart(lines[next]).length) break;
            } else if (!verbatim && (Marks(lines[i], kind) || lines[i][0] == '|')) {
                break;
            }
            body += "\n" + lines[i];
        }
        if (verbatim) html += "<pre lang=\"" + EscapeHtml(start.language) + "\">" + EscapeHtml(body) + "</pre>";
        else if (start.name == "notextile") html += "<p>" + EscapeHtml(body) + "</p>";
        else if (Trim(body) == "<hr>") html += "<hr>";
        else if (!Trim(body).empty()) {
            const std::string tag = start.name.empty() ? "p" : start.name == "bq" ? "blockquote" : start.name;
            html += "<" + tag + (start.align.empty() ? "" : " align=" + start.align) + ">" + InlineHtml(Trim(body)) + "</" + tag + ">";
        }
    }
    return ParseHtml(html);
}

std::string WriteTextile(const Node& document, Report& report) { return Textile(report).Write(document); }

} // namespace mdpp::convert
