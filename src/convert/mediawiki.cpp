// Writes MediaWiki. The reader is src/markup/read_mediawiki.cpp.
#include <algorithm>

#include "light_markup.h"

namespace mdpp::convert {
namespace {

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

std::string WriteMediaWiki(const Node& document, Report& report) { return MediaWiki(report).Write(document); }

} // namespace mdpp::convert
