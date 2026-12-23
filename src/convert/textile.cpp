// Writes Textile. The reader is src/markup/read_textile.cpp.
#include <algorithm>

#include "light_markup.h"

namespace mdpp::convert {
namespace {

class Textile final : public LineWriter {
public:
    using LineWriter::LineWriter;

private:
    std::string Escape(const std::string& text) override {
        // Only text that would be read as markup needs protection.
        return IsTextileMarkup(text) ? "==" + text + "==" : text;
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
        return StartsTextileBlock(text) || text[0] == '|' || text[0] == '#' ? "p. " + text : text;
    }
};

} // namespace

std::string WriteTextile(const Node& document, Report& report) { return Textile(report).Write(document); }

} // namespace mdpp::convert
