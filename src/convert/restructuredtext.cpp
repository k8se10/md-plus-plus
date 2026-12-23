// Writes reStructuredText, and reads and writes plain text. The reader of
// reStructuredText is src/markup/read_restructuredtext.cpp.
#include <algorithm>
#include <map>

#include "light_markup.h"

namespace mdpp::convert {
namespace {

std::string IndentLines(const std::string& text, const std::string& first, const std::string& rest) {
    std::string out;
    bool begun = false;
    for (const std::string& line : Lines(text)) {
        out += (!begun ? first : line.empty() ? "\n" : "\n" + rest) + line;
        begun = true;
    }
    return out;
}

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
