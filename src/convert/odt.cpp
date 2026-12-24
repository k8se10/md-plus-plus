// OpenOffice and LibreOffice documents: a zip file with the text in content.xml and the
// named styles in styles.xml.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <map>
#include <set>
#include <utility>

#include "../markup/xml.h"
#include "formats.h"
#include "office.h"
#include "zip.h"

namespace mdpp::convert {
namespace {

constexpr char kHead[] = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n";
constexpr char kType[] = "application/vnd.oasis.opendocument.text";
constexpr char kFields[] = "fields that the program fills in, such as page numbers and tables of contents";
constexpr int kPixelsPerInch = 96;
constexpr char kCellStyle[] = "MdpC"; // How the names of the cell styles written here begin.

struct Space {
    const char* prefix;
    const char* address;
};
constexpr Space kSpaces[] = {
    {"office", "urn:oasis:names:tc:opendocument:xmlns:office:1.0"}, {"style", "urn:oasis:names:tc:opendocument:xmlns:style:1.0"}, {"text", "urn:oasis:names:tc:opendocument:xmlns:text:1.0"},
    {"table", "urn:oasis:names:tc:opendocument:xmlns:table:1.0"}, {"draw", "urn:oasis:names:tc:opendocument:xmlns:drawing:1.0"}, {"fo", "urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0"},
    {"xlink", "http://www.w3.org/1999/xlink"}, {"svg", "urn:oasis:names:tc:opendocument:xmlns:svg-compatible:1.0"}};

using Entries = std::vector<ZipEntry>;

template <typename List>
auto* Find(List& entries, std::string_view name) {
    const auto found = std::ranges::find(entries, name, &ZipEntry::name);
    return found == entries.end() ? nullptr : &found->bytes;
}

int Number(std::string_view text, int least, int most) { return std::clamp(std::atoi(std::string(text.substr(0, 12)).c_str()), least, most); }

// "2.5cm" in inches.
double Inches(std::string_view length) {
    const std::string text(length.substr(0, 30));
    char* end = nullptr;
    const double number = std::strtod(text.c_str(), &end);
    const std::string_view unit = Trim(end);
    const double scale = unit == "cm" ? 1 / 2.54 : unit == "mm" ? 1 / 25.4 : unit == "pt" ? 1 / 72.0 : unit == "pc" ? 1 / 6.0 : unit == "px" ? 1.0 / kPixelsPerInch : unit == "in" ? 1 : 0;
    return std::clamp(std::isfinite(number) ? number * scale : 0, 0.0, 100.0);
}

// "Text_20_body" is "text body".
std::string NameOf(std::string_view encoded) {
    std::string name = Lower(encoded);
    ReplaceAll(name, "_20_", " ");
    return name;
}

// --- Reading -----------------------------------------------------------------

class Reader : public RichReader {
public:
    explicit Reader(const Entries& entries) : entries_(entries) {}

    bool Open() {
        const std::string *content = Find(entries_, "content.xml"), *styles = Find(entries_, "styles.xml");
        content_ = content ? ParseXml(*content) : std::nullopt;
        styles_ = styles ? ParseXml(*styles) : std::nullopt;
        const XmlNode* root = content_ ? RootOf(*content_) : nullptr;
        const XmlNode* body = root && root->Is("office:document-content") ? root->Child("office:body") : nullptr;
        text_ = body ? body->Child("office:text") : nullptr;
        if (!text_) return false;
        defaults_.size = 24;
        for (const XmlNode* each : {styles_ ? RootOf(*styles_) : nullptr, root}) {
            if (!each) continue;
            if (const XmlNode* faces = each->Child("office:font-face-decls")) {
                for (const XmlNode& face : faces->children) fonts_[std::string(face.Attribute("style:name"))] = Unquoted(face.Attribute("svg:font-family"));
            }
        }
        const auto collect = [&](const XmlNode* in, bool automatic) {
            if (!in) return;
            for (const XmlNode& each : in->children) {
                const std::string name(each.Attribute("style:name")), family(each.Attribute("style:family"));
                if (each.Is("style:style")) known_[family + "/" + name] = {&each, automatic};
                if (each.Is("style:default-style") && family == "paragraph" && each.Child("style:text-properties")) Apply(*each.Child("style:text-properties"), defaults_);
                if (each.Is("text:list-style")) lists_[name] = &each;
            }
        };
        if (styles_) collect(RootOf(*styles_)->Child("office:styles"), false);
        collect(root->Child("office:automatic-styles"), true);
        return true;
    }

    RichDocument Read(const Usual& usual) {
        counts_.clear();
        listCount_ = 0;
        Flow flow;
        Begin(usual, flow);
        for (const XmlNode& child : text_->children) {
            if (!child.IsElement()) continue;
            at_ = child.begin;
            flow.At(child.begin, child.end);
            Block(child);
        }
        RichDocument out = End(flow);
        if (out.bodyStyle.empty()) out.standard = StyleOf("paragraph", "Standard").look;
        const XmlNode* master = styles_ ? RootOf(*styles_)->Child("office:master-styles") : nullptr;
        const auto dressed = [](const XmlNode& page) { return page.Child("style:header") || page.Child("style:footer"); };
        if (master && std::ranges::any_of(master->children, dressed)) out.aside.push_back("the header and footer of the pages");
        return out;
    }

private:
    struct Known {
        const XmlNode* node = nullptr;
        bool automatic = false; // Formatting that somebody chose for one place.
    };
    struct Resolved {
        std::string kind;
        int level = 0;
        Look look;
        std::string align, name; // name: of the style that a person chose.
        bool known = true, spaced = false, breaks = false, ruled = false, head = false;
    };

    static std::string Unquoted(std::string_view font) {
        std::string name(font.substr(0, font.find(',')));
        std::erase_if(name, [](char c) { return c == '\'' || c == '"'; });
        return std::string(Trim(name));
    }

    void Apply(const XmlNode& properties, Look& look) const {
        const int before = look.size;
        for (const auto& [key, value] : properties.attributes) {
            if (key == "fo:font-weight") look.bold = value == "bold" || Number(value, 0, 1000) >= 600;
            else if (key == "fo:font-style") look.italic = value == "italic" || value == "oblique";
            else if (key == "style:text-underline-style") look.underline = value != "none";
            else if (key == "style:text-line-through-style" || key == "style:text-line-through-type") look.strike = value != "none";
            else if (key == "style:text-position") {
                look.sup = value.starts_with("super") || (std::atoi(value.c_str()) > 0 && !value.starts_with("0"));
                look.sub = value.starts_with("sub") || value.starts_with('-');
            } else if (key == "fo:font-size") {
                const double inches = Inches(value);
                if (value.ends_with('%')) look.size = std::clamp(before * Number(value, 1, 1000) / 100, 2, 1600);
                else if (inches > 0) look.size = std::clamp(static_cast<int>(std::lround(inches * 144)), 2, 1600);
            } else if (key == "fo:color") look.color = HexColor(value);
            else if (key == "fo:background-color") look.background = HexColor(value);
            else if (key == "style:font-name" || key == "fo:font-family") {
                const auto face = fonts_.find(value);
                const std::string font = key == "style:font-name" && face != fonts_.end() ? face->second : Unquoted(value);
                if (!font.empty()) look.font = font, look.code = IsTypewriter(font);
            }
        }
    }

    // From the one it is based on to itself.
    std::vector<Known> Chain(const std::string& family, std::string name) const {
        constexpr std::size_t kLongest = 20;
        std::vector<Known> chain;
        for (auto at = known_.find(family + "/" + name); at != known_.end() && chain.size() < kLongest; at = known_.find(family + "/" + name)) {
            chain.insert(chain.begin(), at->second);
            name = at->second.node->Attribute("style:parent-style-name");
        }
        return chain;
    }

    Resolved StyleOf(const std::string& family, const std::string& name) {
        const std::string key = family + "/" + name;
        if (const auto known = resolved_.find(key); known != resolved_.end()) return known->second;
        Resolved out;
        out.look = defaults_;
        for (const Known& style : Chain(family, name)) {
            const std::string encoded(style.node->Attribute("style:name")), plain = NameOf(encoded);
            const auto is = [&](const char* kind, int level = 0) { out.kind = kind, out.level = level, out.known = true; };
            if (!style.automatic) {
                out.name = encoded;
                out.head = plain == "table heading";
                if (plain.starts_with("heading ") && plain.size() == 9 && plain[8] >= '1' && plain[8] <= '9') is("heading", std::min(plain[8] - '0', 6));
                else if (plain == "title") is("heading", 1);
                else if (plain == "quotations" || plain == "quote" || plain == "intense quote") is("quote");
                else if (plain == "preformatted text" || plain == "code" || plain == "source code") is("code");
                else if (plain.starts_with("list ") || plain == "list") is("item");
                else if (plain == "horizontal line") out.ruled = true;
                else if (plain != "standard" && plain != "normal" && plain != "text body" && plain != "footnote" && plain != "endnote" && plain != "table contents" && plain != "table heading" && plain != "caption") out.known = false;
            }
            if (const XmlNode* text = style.node->Child("style:text-properties")) Apply(*text, out.look);
            const XmlNode* paragraph = style.node->Child("style:paragraph-properties");
            if (style.automatic && !style.node->Attribute("style:master-page-name").empty()) out.breaks = true;
            if (!paragraph) continue;
            for (const auto& [property, value] : paragraph->attributes) {
                if (property == "fo:text-align") out.align = value == "center" ? "center" : value == "end" || value == "right" ? "right" : value == "justify" ? "justify" : "";
                if (property == "fo:border-bottom") out.ruled = value != "none";
                if (!style.automatic) continue;
                if (property.starts_with("fo:margin") || property.starts_with("fo:border") || property == "fo:text-indent" || property == "fo:background-color" || property == "fo:line-height") out.spaced = true;
                if ((property == "fo:break-before" || property == "fo:break-after") && value != "auto") out.breaks = true;
            }
        }
        return resolved_[key] = out;
    }

    void Inside(const XmlNode& node) {
        for (const XmlNode& child : node.children) Block(child);
    }

    void Block(const XmlNode& node) {
        if (node.Is("text:p") || node.Is("text:h")) Paragraph(node, {});
        else if (node.Is("text:list")) List(node, 0, {}, false);
        else if (node.Is("table:table")) Table(node);
        else if (node.Is("text:section") || node.Is("text:index-body") || node.Is("text:index-title")) Inside(node);
        else if (node.name.starts_with("text:") && node.Child("text:index-body")) { // A table of contents and its like.
            Lose(kFields);
            Inside(*node.Child("text:index-body"));
        } else if (node.name.starts_with("draw:")) { // Bound to the page, not to words.
            Lose("where pictures and shapes float on the page");
            BeginParagraph(StyleOf("paragraph", "Standard").look, "", "Standard");
            Inline(node, paragraph_, {});
            EndParagraph({});
        }
    }

    void Paragraph(const XmlNode& node, Shape shape) {
        const std::string name(node.Attribute("text:style-name"));
        const Resolved style = StyleOf("paragraph", name.empty() ? "Standard" : name);
        const bool heading = node.Is("text:h");
        const std::string kind = heading ? "heading" : style.kind;
        if (!shape.inList || heading) shape.kind = kind;
        shape.level = heading ? Number(node.Attribute("text:outline-level"), 1, 6) : style.level;
        shape.align = style.align;
        shape.ruled = style.ruled;
        if (heading) shape.inList = false;
        if (!inNote_) at_ = node.begin;
        if (style.spaced) Lose(kParagraphShape, true);
        if (style.breaks) Lose("page breaks", true);
        if (!style.known && kind.empty()) Lose("the names of paragraph styles", true);
        BeginParagraph(style.look, kind, style.name.empty() ? "Standard" : style.name);
        space_ = true;
        const bool head = inHead_;
        inHead_ = inHead_ || style.head;
        Inlines(node, style.look, {});
        inHead_ = head;
        EndParagraph(shape);
    }

    void List(const XmlNode& node, int depth, std::string style, bool inner) {
        constexpr int kDeepest = 9;
        if (depth > kDeepest) depth = kDeepest;
        if (const std::string_view own = node.Attribute("text:style-name"); !own.empty()) style = own;
        bool ordered = false;
        int number = 1;
        if (const auto known = lists_.find(style); known != lists_.end()) {
            for (const XmlNode& level : known->second->children) {
                if (Number(level.Attribute("text:level"), 0, 100) != depth + 1) continue;
                ordered = level.Is("text:list-level-style-number") && !level.Attribute("style:num-format").empty();
                if (!level.Attribute("text:start-value").empty()) number = Number(level.Attribute("text:start-value"), 0, 99999999);
            }
        }
        const auto key = std::pair{style, depth};
        const bool goesOn = node.Attribute("text:continue-numbering") == "true" || !node.Attribute("text:continue-list").empty();
        if (!inner && !goesOn) ++listCount_;
        if (goesOn && counts_.contains(key)) number = counts_[key] + 1;
        for (const XmlNode& item : node.children) {
            const bool header = item.Is("text:list-header");
            if (!item.Is("text:list-item") && !header) continue;
            if (!item.Attribute("text:start-value").empty()) number = Number(item.Attribute("text:start-value"), 0, 99999999);
            bool first = !header;
            for (const XmlNode& child : item.children) {
                if (child.Is("text:list")) {
                    List(child, depth + 1, style, true);
                } else if (child.Is("text:p") || child.Is("text:h")) {
                    Shape shape;
                    if (first) {
                        shape.inList = true;
                        shape.ordered = ordered;
                        shape.depth = depth;
                        shape.number = number;
                        shape.list = listCount_;
                    } else {
                        shape.kind = "item"; // Goes on with the item before.
                    }
                    Paragraph(child, shape);
                    first = false;
                } else {
                    Block(child);
                }
            }
            if (header) continue;
            counts_[key] = number;
            ++number;
        }
    }

    // Spaces and line breaks in the file count as one space, and as none at the start.
    std::string Collapsed(std::string_view text) {
        std::string out;
        for (const char c : text) {
            const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
            if (!space || !space_) out += space ? ' ' : c;
            space_ = space;
        }
        return out;
    }

    void Inlines(const XmlNode& node, const Look& look, const std::string& link) {
        for (const XmlNode& child : node.children) {
            if (child.name.empty()) Put(look, Node::Text(Collapsed(child.text)), link);
            else if (child.IsElement()) Inline(child, look, link);
        }
    }

    void Inline(const XmlNode& node, const Look& look, const std::string& link) {
        const bool code = code_ || look.code;
        const auto plain = [&](std::string words) {
            space_ = false;
            Put(look, Node::Text(std::move(words)), link);
        };
        if (node.Is("text:span")) {
            Look own = look;
            for (const Known& style : Chain("text", std::string(node.Attribute("text:style-name")))) {
                const XmlNode* text = style.node->Child("style:text-properties");
                if (!text) continue;
                Apply(*text, own);
                if (NameOf(style.node->Attribute("style:name")) == "source text") own.code = true;
                if (text->Attribute("text:display") == "none") {
                    Lose("hidden text");
                    return;
                }
                const std::string_view caps = text->Attribute("fo:text-transform"), small = text->Attribute("fo:font-variant");
                if ((!caps.empty() && caps != "none") || small == "small-caps") Lose("effects on letters, such as small capitals");
            }
            Inlines(node, own, link);
        } else if (node.Is("text:a")) {
            const std::string address(node.Attribute("xlink:href"));
            if (address.starts_with('#')) Lose("links to places in the same document");
            Inlines(node, look, address.starts_with('#') ? link : address);
        } else if (node.Is("text:s")) {
            plain(std::string(static_cast<std::size_t>(node.Attribute("text:c").empty() ? 1 : Number(node.Attribute("text:c"), 1, 1000)), ' '));
        } else if (node.Is("text:tab")) {
            if (!code) Lose("tabs, which became spaces");
            plain(code ? "\t" : " ");
        } else if (node.Is("text:line-break")) {
            space_ = true;
            Put(look, code ? Node::Text("\n") : Node::Element("br"), link);
        } else if (node.Is("text:note")) {
            if (const XmlNode* body = node.Child("text:note-body")) PutNote([&] { Inside(*body); });
            space_ = false;
        } else if (node.Is("draw:frame")) {
            Frame(node, link);
        } else if (node.Is("draw:a")) {
            Inlines(node, look, std::string(node.Attribute("xlink:href")));
        } else if (node.name.starts_with("draw:")) {
            Lose("charts, shapes and diagrams");
        } else if (node.Is("office:annotation")) {
            Lose("comments", true);
        } else if (node.name.starts_with("text:change")) {
            Lose("tracked changes");
        } else if (node.Is("text:ruby")) {
            if (const XmlNode* base = node.Child("text:ruby-base")) Inlines(*base, look, link);
        } else if (node.Is("text:meta") || node.Is("text:hidden-text")) {
            Inlines(node, look, link);
        } else if (!node.children.empty() && node.name.starts_with("text:")) { // Dates, page numbers, references.
            Lose(kFields);
            plain(XmlText(node));
        }
    }

    void Frame(const XmlNode& frame, const std::string& link) {
        const int width = static_cast<int>(std::lround(Inches(frame.Attribute("svg:width")) * kPixelsPerInch));
        const XmlNode* description = frame.Child("svg:desc");
        if (!description) description = frame.Child("svg:title");
        const std::string_view anchor = frame.Attribute("text:anchor-type");
        if (!anchor.empty() && anchor != "as-char") Lose("where pictures and shapes float on the page");
        if (const XmlNode* box = frame.Child("draw:text-box")) {
            PutTextBox([&] { Inside(*box); });
            return;
        }
        if (frame.Child("draw:object") || frame.Child("draw:object-ole")) Lose("objects from other programs");
        bool any = false;
        for (const XmlNode& image : frame.children) { // Several are the same picture in other formats.
            if (!image.Is("draw:image") || any) continue;
            std::string path(image.Attribute("xlink:href"));
            if (path.starts_with("./")) path.erase(0, 2);
            const std::string* bytes = Find(entries_, path);
            if (!bytes && path.find("://") == std::string::npos) continue;
            any = true;
            space_ = false;
            PutPicture(path, bytes, width, description ? XmlText(*description) : std::string(), link);
        }
        if (!any) Lose("charts, shapes and diagrams");
    }

    void Table(const XmlNode& node) {
        at_ = node.begin;
        if (!node.Attribute("table:style-name").empty()) Lose(kTableShape, true);
        constexpr int kMostRepeated = 100; // Files say "a million empty rows" this way.
        std::vector<Node> rows;
        const auto line = [&](const XmlNode& row, bool head) {
            const auto before = [&](const XmlNode& cell) { // Its paragraphs may be of the style for headings.
                const XmlNode* first = cell.Child("text:p");
                return first && StyleOf("paragraph", std::string(first->Attribute("text:style-name"))).head;
            };
            const auto isCell = [](const XmlNode& each) { return each.Is("table:table-cell"); };
            head = rows.empty() && (head || (std::ranges::any_of(row.children, isCell) && std::ranges::all_of(row.children, [&](const XmlNode& each) { return !isCell(each) || before(each); })));
            Node out = Node::Element("tr");
            for (const XmlNode& cell : row.children) {
                if (!isCell(cell)) continue;
                const std::string_view style = cell.Attribute("table:style-name");
                if (!style.empty() && !style.starts_with(kCellStyle)) {
                    at_ = cell.begin;
                    Lose(kTableShape, true);
                }
                const bool outer = std::exchange(inHead_, head), outerCell = std::exchange(inCell_, true);
                std::vector<Node> inside = Apart([&] { Inside(cell); });
                at_ = cell.begin;
                Node made = Cell(head, std::move(inside), cell.Attribute("table:number-columns-spanned").empty() ? 1 : Number(cell.Attribute("table:number-columns-spanned"), 1, 100), Fill(std::string(cell.Attribute("table:style-name"))));
                inHead_ = outer;
                inCell_ = outerCell;
                const int down = Number(cell.Attribute("table:number-rows-spanned"), 0, 1000);
                if (down > 1) made.Set("rowspan", std::to_string(down));
                const int times = made.children.empty() ? 1 : Number(cell.Attribute("table:number-columns-repeated"), 1, 20);
                for (int i = 1; i < times; ++i) out.children.push_back(made);
                out.children.push_back(std::move(made));
            }
            const int times = PlainText(out).empty() ? 1 : Number(row.Attribute("table:number-rows-repeated"), 1, kMostRepeated);
            for (int i = 1; i < times; ++i) rows.push_back(out);
            rows.push_back(std::move(out));
        };
        const auto lines = [&](const auto& self, const XmlNode& in, bool head) -> void {
            for (const XmlNode& child : in.children) {
                if (child.Is("table:table-row")) line(child, head);
                else if (child.Is("table:table-header-rows")) self(self, child, true);
                else if (child.Is("table:table-rows") || child.Is("table:table-row-group")) self(self, child, head);
            }
        };
        lines(lines, node, false);
        AddTable(std::move(rows));
    }

    std::string Fill(const std::string& name) const {
        const auto style = known_.find("table-cell/" + name);
        const XmlNode* properties = style == known_.end() ? nullptr : style->second.node->Child("style:table-cell-properties");
        return properties ? HexColor(properties->Attribute("fo:background-color")) : std::string();
    }

    const Entries& entries_;
    std::optional<XmlNode> content_, styles_;
    const XmlNode* text_ = nullptr;
    Look defaults_;
    std::map<std::string, std::string> fonts_;
    std::map<std::string, Known> known_; // By family and name.
    std::map<std::string, Resolved> resolved_;
    std::map<std::string, const XmlNode*> lists_;
    std::map<std::pair<std::string, int>, int> counts_;
    int listCount_ = 0;
    bool space_ = true; // The text so far ends with a space, or has not begun.
};

// --- Writing -----------------------------------------------------------------

struct StyleText {
    std::string_view name;
    const char* family;
    std::string_view rest; // After the name and family.
};
#define HEADING(level, before, after, look)                                                                                                        \
    " style:parent-style-name=\"Standard\" style:next-style-name=\"Standard\" style:default-outline-level=\"" level                                 \
    "\" style:class=\"text\"><style:paragraph-properties fo:margin-top=\"" before "in\" fo:margin-bottom=\"" after "in\" fo:keep-with-next=\"always\"/>" \
    "<style:text-properties fo:font-weight=\"bold\"" look "/></style:style>"
constexpr StyleText kStyles[] = {
    {"Standard", "paragraph", " style:class=\"text\"/>"},
    {"Heading_20_1", "paragraph", HEADING("1", "0.25", "0.08", " fo:font-size=\"20pt\"")},
    {"Heading_20_2", "paragraph", HEADING("2", "0.21", "0.07", " fo:font-size=\"16pt\"")},
    {"Heading_20_3", "paragraph", HEADING("3", "0.17", "0.06", " fo:font-size=\"13pt\"")},
    {"Heading_20_4", "paragraph", HEADING("4", "0.14", "0.06", " fo:font-size=\"11pt\"")},
    {"Heading_20_5", "paragraph", HEADING("5", "0.11", "0.04", " fo:font-size=\"10pt\"")},
    {"Heading_20_6", "paragraph", HEADING("6", "0.11", "0.04", " fo:font-size=\"10pt\" fo:color=\"#666666\"")},
    {"Quotations", "paragraph", " style:parent-style-name=\"Standard\" style:class=\"html\"><style:paragraph-properties fo:margin-left=\"0.25in\" fo:padding-left=\"0.12in\" fo:border-left=\"2pt solid #d0d7de\"/><style:text-properties fo:color=\"#59636e\"/></style:style>"},
    {"Preformatted_20_Text", "paragraph", " style:parent-style-name=\"Standard\" style:class=\"html\"><style:paragraph-properties fo:background-color=\"#f6f8fa\" fo:padding=\"0.06in\"/><style:text-properties fo:font-family=\"Consolas\" fo:font-size=\"10pt\"/></style:style>"},
    {"Horizontal_20_Line", "paragraph", " style:parent-style-name=\"Standard\" style:class=\"html\"><style:paragraph-properties fo:margin-bottom=\"0.12in\" fo:border-bottom=\"1pt solid #d0d7de\"/></style:style>"},
    {"Footnote", "paragraph", " style:parent-style-name=\"Standard\" style:class=\"extra\"><style:text-properties fo:font-size=\"9pt\"/></style:style>"},
    {"Source_20_Text", "text", "><style:text-properties fo:font-family=\"Consolas\" fo:font-size=\"10pt\"/></style:style>"},
};
#undef HEADING

// Puts text at the end of an element, which may still be empty: <a/>.
bool InsertInto(std::string& part, const std::string& element, const std::string& text) {
    const std::size_t end = part.rfind("</" + element + ">");
    if (end != std::string::npos) {
        part.insert(end, text);
        return true;
    }
    const std::size_t open = part.find("<" + element + "/>");
    if (open == std::string::npos) return false;
    part.replace(open, element.size() + 3, "<" + element + ">" + text + "</" + element + ">");
    return true;
}

// Names every prefix that this file writes with.
void DeclareSpaces(std::string& part, const std::string& root) {
    const std::size_t at = part.find("<" + root);
    if (at == std::string::npos) return;
    const std::string tag = part.substr(at, part.find('>', at) - at);
    std::string missing;
    for (const Space& space : kSpaces) {
        const std::string name = std::string("xmlns:") + space.prefix + "=";
        if (tag.find(name) == std::string::npos) missing += " " + name + "\"" + space.address + "\"";
    }
    part.insert(at + 1 + root.size(), missing);
}

class Writer : public RichWriter {
public:
    Writer(Entries& entries, Report& report) : RichWriter(report), entries_(entries) {
        for (const char* part : {"styles.xml", "content.xml"}) {
            const std::string* text = Find(entries_, part);
            const auto xml = text ? ParseXml(*text) : std::nullopt;
            if (!xml) continue;
            const auto collect = [&](const auto& self, const XmlNode& in) -> void {
                for (const XmlNode& each : in.children) {
                    if (const std::string_view name = each.Attribute("style:name"); !name.empty()) names_.emplace(name);
                    if (each.Is("office:styles") || each.Is("office:automatic-styles")) self(self, each);
                }
            };
            collect(collect, *RootOf(*xml));
        }
        // Styles that begin a new page.
        const std::string* content = Find(entries_, "content.xml");
        const auto xml = content ? ParseXml(*content) : std::nullopt;
        const XmlNode* automatic = xml ? RootOf(*xml)->Child("office:automatic-styles") : nullptr;
        if (!automatic) return;
        for (const XmlNode& style : automatic->children) {
            const XmlNode* paragraph = style.Child("style:paragraph-properties");
            const bool breaks = paragraph && (!paragraph->Attribute("fo:break-before").empty() || !paragraph->Attribute("fo:break-after").empty());
            if (breaks || !style.Attribute("style:master-page-name").empty()) breaking_.emplace(style.Attribute("style:name"));
        }
    }

    std::string bodyStyle = "Standard";

    void Finish(std::string& content) {
        DeclareSpaces(content, "office:document-content");
        if (!InsertInto(content, "office:automatic-styles", automatic_)) {
            const std::size_t body = content.find("<office:body");
            if (body != std::string::npos) content.insert(body, "<office:automatic-styles>" + automatic_ + "</office:automatic-styles>");
        }
        if (!named_.empty()) {
            if (!Find(entries_, "styles.xml")) {
                entries_.push_back({"styles.xml", std::string(kHead) + "<office:document-styles office:version=\"1.3\"><office:styles></office:styles></office:document-styles>"});
                manifest_ += "<manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/>";
            }
            std::string& styles = *Find(entries_, "styles.xml");
            DeclareSpaces(styles, "office:document-styles");
            InsertInto(styles, "office:styles", named_);
        }
        if (std::string* manifest = Find(entries_, "META-INF/manifest.xml")) InsertInto(*manifest, "manifest:manifest", manifest_);
    }

protected:
    // --- Of the old file

    bool Paragraphs(const XmlNode& in, std::vector<const XmlNode*>& out, const XmlNode*& list) const override {
        if (in.Is("text:p") || in.Is("text:h")) {
            out.push_back(&in);
            return true;
        }
        if (!in.Is("text:list") || list) return false;
        list = &in;
        const auto items = [&](const auto& self, const XmlNode& from) -> bool {
            return std::ranges::all_of(from.children, [&](const XmlNode& item) {
                if (!item.IsElement()) return true;
                return (item.Is("text:list-item") || item.Is("text:list-header")) && std::ranges::all_of(item.children, [&](const XmlNode& each) {
                    if (each.Is("text:list")) return self(self, each);
                    if (each.Is("text:p") || each.Is("text:h")) out.push_back(&each);
                    return !each.IsElement() || each.Is("text:p") || each.Is("text:h");
                });
            });
        };
        return items(items, in);
    }

    bool Fits(const Paragraph& paragraph, const XmlNode& old) const override { return (paragraph.kind == Kind::Heading) == old.Is("text:h"); }
    bool MayCopy(const XmlNode& old) const override { return !breaking_.contains(old.Attribute("text:style-name")); }

    Grid OldTable(const XmlNode& table) const override {
        Grid grid;
        const auto rows = [&](const auto& self, const XmlNode& in) -> void {
            for (const XmlNode& child : in.children) {
                if (child.Is("table:table-header-rows") || child.Is("table:table-rows") || child.Is("table:table-row-group")) self(self, child);
                if (!child.Is("table:table-row")) continue;
                grid.push_back({&child, {}});
                for (const XmlNode& cell : child.children) {
                    if (cell.Is("table:table-cell")) grid.back().cells.push_back(&cell);
                }
            }
        };
        rows(rows, table);
        return grid;
    }

    // The start of an old element, without what only one place can have or what the words no longer bear out.
    static std::string Opened(const XmlNode& old, bool copy, std::string_view styleKey = {}, const std::string& style = {}) {
        std::string out = "<" + old.name;
        for (const auto& [name, value] : old.attributes) {
            if (name.starts_with("office:") || name.starts_with("calcext:") || name == "table:formula" || name == styleKey || (copy && (name == "xml:id" || name == "text:id"))) continue;
            out += " " + name + "=\"" + EscapeXml(value) + "\"";
        }
        return styleKey.empty() ? out : out + " " + std::string(styleKey) + "=\"" + style + "\"";
    }

    std::string OldRow(const XmlNode& row, const std::string& cells) override { return Opened(row, true) + ">" + cells + "</" + row.name + ">"; }

    std::string OldCell(const XmlNode& cell, const std::string& content, const std::string& fill, bool refilled) override {
        partly_ = refilled; // The colour is part of a style, which other cells may have too.
        return (refilled ? Opened(cell, false, "table:style-name", CellStyle(fill)) : Opened(cell, false)) + ">" + content + "</" + cell.name + ">";
    }

    std::string LikeOld(const Paragraph& paragraph, const std::string& words) {
        const XmlNode& old = *paragraph.like;
        std::string before, after;
        const auto collect = [&](const auto& self, const XmlNode& in) -> void { // Where links and tables of contents lead, and comments.
            for (const XmlNode& each : in.children) {
                if (each.Is("text:bookmark") || each.Is("text:bookmark-start") || each.Is("office:annotation")) before += Source(each);
                else if (each.Is("text:bookmark-end") || each.Is("office:annotation-end")) after += Source(each);
                else if (!each.name.starts_with("draw:") && !each.Is("text:note")) self(self, each);
            }
        };
        if (!paragraph.copy) collect(collect, old);
        return Opened(old, paragraph.copy) + ">" + before + words + after + "</" + old.name + ">";
    }

    // --- New

    std::string WriteParagraph(const Paragraph& paragraph, const std::string& words) override {
        if (paragraph.like && !paragraph.turned) {
            afterCode_ = paragraph.kind == Kind::Code;
            return LikeOld(paragraph, words);
        }
        if (paragraph.like) partly_ = true; // Its alignment is part of a style with the rest.
        std::string style = "Standard", open = "text:p", more;
        switch (paragraph.kind) {
        case Kind::Heading:
            style = Named("Heading_20_" + std::to_string(paragraph.level));
            open = "text:h";
            more = " text:outline-level=\"" + std::to_string(paragraph.level) + "\"";
            break;
        case Kind::Quote: style = Named("Quotations"); break;
        case Kind::Code: style = Named("Preformatted_20_Text"); break;
        case Kind::Rule: style = Named("Horizontal_20_Line"); break;
        case Kind::Note: style = Named("Footnote"); break;
        case Kind::Body: style = bodyStyle; break;
        case Kind::Item:
        case Kind::ItemMore: Named("Standard"); break;
        }
        style = EscapeXml(style);
        if (!paragraph.align.empty()) {
            const std::string align = paragraph.align == "right" ? "end" : paragraph.align;
            style = Automatic("MdpP", " style:family=\"paragraph\" style:parent-style-name=\"" + style + "\"><style:paragraph-properties fo:text-align=\"" + align + "\"/></style:style>");
        }
        // Two blocks of code in a row would read as one.
        const bool isCode = paragraph.kind == Kind::Code, apart = std::exchange(afterCode_, isCode) && isCode;
        return (apart ? "<text:p text:style-name=\"" + EscapeXml(bodyStyle) + "\"/>" : "") + "<" + open + " text:style-name=\"" + style + "\"" + more + ">" + words + "</" + open + ">";
    }

    std::string WriteWords(const Look& look, std::string_view words) override {
        std::string text;
        bool start = look.code; // Where spaces would vanish.
        while (!words.empty()) {
            const std::size_t end = std::min(words.find_first_of("\n\t "), words.size());
            if (end) text += EscapeXml(words.substr(0, end)), start = false;
            words.remove_prefix(end);
            if (words.empty()) break;
            if (words[0] == ' ') {
                std::size_t count = std::min(words.find_first_not_of(' '), words.size());
                words.remove_prefix(count);
                if (!start) text += ' ', --count;
                if (count) text += "<text:s text:c=\"" + std::to_string(count) + "\"/>";
            } else {
                text += words[0] == '\n' ? "<text:line-break/>" : "<text:tab/>";
                start = true;
                words.remove_prefix(1);
            }
        }
        std::string shape;
        if (look.bold) shape += " fo:font-weight=\"bold\"";
        if (look.italic) shape += " fo:font-style=\"italic\"";
        if (look.underline) shape += " style:text-underline-style=\"solid\" style:text-underline-width=\"auto\" style:text-underline-color=\"font-color\"";
        if (look.strike) shape += " style:text-line-through-style=\"solid\"";
        if (look.sub || look.sup) shape += std::string(" style:text-position=\"") + (look.sup ? "super" : "sub") + " 58%\"";
        if (look.size) shape += " fo:font-size=\"" + std::to_string(look.size / 2) + (look.size % 2 ? ".5" : "") + "pt\"";
        if (!look.color.empty()) shape += " fo:color=\"#" + look.color + "\"";
        if (!look.background.empty()) shape += " fo:background-color=\"#" + look.background + "\"";
        if (!look.font.empty() && !look.code) shape += " fo:font-family=\"" + EscapeXml("'" + look.font + "'") + "\"";
        if (!shape.empty()) text = "<text:span text:style-name=\"" + Automatic("MdpT", " style:family=\"text\"><style:text-properties" + shape + "/></style:style>") + "\">" + text + "</text:span>";
        if (look.code) text = "<text:span text:style-name=\"" + Named("Source_20_Text") + "\">" + text + "</text:span>";
        return text;
    }

    std::string WriteLink(const std::string& address, const std::string& words) override { return "<text:a xlink:type=\"simple\" xlink:href=\"" + EscapeXml(address) + "\">" + words + "</text:a>"; }

    std::string WritePicture(const Picture& picture, Size size, std::string_view description) override {
        const std::string& extension = picture.extension;
        if (extension == "avif" || extension == "webp") return {}; // Only newer programs read these.
        std::string& path = known_[picture.bytes];
        if (path.empty()) {
            std::string free;
            for (int i = 1; free.empty() || Find(entries_, free); ++i) free = "Pictures/mdp" + std::to_string(i) + "." + extension;
            entries_.push_back({free, picture.bytes, true});
            path = free;
            const std::string type = extension == "jpg" ? "jpeg" : extension == "svg" ? "svg+xml" : extension;
            manifest_ += "<manifest:file-entry manifest:full-path=\"" + path + "\" manifest:media-type=\"image/" + type + "\"/>";
        }
        const auto inches = [](int pixels) { return std::to_string(static_cast<double>(pixels) / kPixelsPerInch) + "in"; };
        return "<draw:frame draw:name=\"MdpPicture" + std::to_string(++drawings_) + "\" text:anchor-type=\"as-char\" svg:width=\"" + inches(size.width) + "\" svg:height=\"" + inches(size.height) + "\"><draw:image xlink:href=\"" + path +
               "\" xlink:type=\"simple\" xlink:show=\"embed\" xlink:actuate=\"onLoad\"/>" + (description.empty() ? "" : "<svg:desc>" + EscapeXml(description) + "</svg:desc>") + "</draw:frame>";
    }

    std::string WriteNote(const Node& note) override {
        const std::string number = std::to_string(++notes_);
        std::string text = NoteBlocks(note);
        if (text.empty()) text = "<text:p/>";
        return "<text:note text:id=\"mdpnote" + number + "\" text:note-class=\"footnote\"><text:note-citation>" + number + "</text:note-citation><text:note-body>" + text + "</text:note-body></text:note>";
    }

    int BeginList(bool, int, int) override {
        ++open_;
        return 0;
    }
    std::string EndList(int, int, bool ordered, int start, const std::vector<std::string>& items) override {
        --open_;
        std::string out = listLike_ ? (open_ ? "<text:list>" : Opened(*listLike_, false) + ">") : "<text:list text:style-name=\"" + ListStyle(ordered) + "\">";
        for (std::size_t i = 0; i < items.size(); ++i) {
            out += i == 0 && ordered && start != 1 ? "<text:list-item text:start-value=\"" + std::to_string(start) + "\">" : "<text:list-item>";
            out += items[i] + "</text:list-item>";
        }
        out += "</text:list>";
        return open_ ? out : out + std::exchange(after_, {});
    }

    std::string WriteTable(const std::vector<std::vector<Cell>>& rows, std::size_t columns) override {
        std::string name;
        do name = "MdpTable" + std::to_string(++tables_);
        while (Find(entries_, "content.xml")->find("\"" + name + "\"") != std::string::npos);
        std::string out = "<table:table table:name=\"" + name + "\"><table:table-column table:number-columns-repeated=\"" + std::to_string(columns) + "\"/>";
        std::map<std::size_t, int> down; // Rows still covered from above, by column.
        for (std::size_t i = 0; i < rows.size(); ++i) {
            const bool head = i == 0 && std::ranges::any_of(rows[0], &Cell::head);
            out += head ? "<table:table-header-rows><table:table-row>" : "<table:table-row>";
            std::size_t column = 0;
            const auto covered = [&] {
                for (; down[column] > 0; ++column) {
                    --down[column];
                    out += "<table:covered-table-cell/>";
                }
            };
            for (const Cell& cell : rows[i]) {
                covered();
                const int reach = std::min<int>(cell.rows, static_cast<int>(rows.size() - i));
                out += "<table:table-cell table:style-name=\"" + CellStyle(cell.fill) + "\"";
                if (cell.columns > 1 || reach > 1) out += " table:number-columns-spanned=\"" + std::to_string(cell.columns) + "\" table:number-rows-spanned=\"" + std::to_string(reach) + "\"";
                out += ">" + cell.content + "</table:table-cell>";
                for (int k = 0; k < cell.columns; ++k, ++column) {
                    if (k) out += "<table:covered-table-cell/>";
                    down[column] = reach - 1;
                }
            }
            covered();
            for (; column < columns; ++column) out += "<table:table-cell table:style-name=\"" + CellStyle({}) + "\"><text:p/></table:table-cell>";
            out += head ? "</table:table-row></table:table-header-rows>" : "</table:table-row>";
        }
        out += "</table:table>";
        afterCode_ = false;
        if (!open_) return out;
        report_.Add("tables inside lists stand after them"); // These files allow no other place.
        after_ += out;
        return {};
    }

private:
    // One of the program's own styles, added if the document has not used it yet.
    std::string Named(const std::string& name) {
        if (!names_.insert(name).second) return name;
        const auto style = std::ranges::find(kStyles, name, &StyleText::name);
        std::string shown = name;
        ReplaceAll(shown, "_20_", " ");
        if (style != std::end(kStyles)) named_ += "<style:style style:name=\"" + name + "\" style:display-name=\"" + shown + "\" style:family=\"" + style->family + "\"" + std::string(style->rest);
        return name;
    }

    std::string Automatic(const std::string& prefix, const std::string& rest) {
        std::string& name = made_[rest];
        for (int i = static_cast<int>(made_.size()); name.empty(); ++i) {
            if (names_.insert(prefix + std::to_string(i)).second) name = prefix + std::to_string(i);
        }
        if (automatic_.find("style:name=\"" + name + "\"") == std::string::npos) automatic_ += "<style:style style:name=\"" + name + "\"" + rest;
        return name;
    }

    std::string CellStyle(const std::string& fill) {
        return Automatic(kCellStyle, " style:family=\"table-cell\"><style:table-cell-properties fo:padding=\"0.05in\" fo:border=\"0.5pt solid #d0d7de\"" + (fill.empty() ? "" : " fo:background-color=\"#" + fill + "\"") + "/></style:style>");
    }

    std::string ListStyle(bool ordered) {
        std::string& name = listStyles_[ordered];
        if (!name.empty()) return name;
        name = ordered ? "MdpNumbers" : "MdpBullets";
        while (!names_.insert(name).second) name += "x";
        constexpr const char* kFormats[] = {"1", "a", "i"};
        constexpr const char* kBullets[] = {"\xE2\x80\xA2", "\xE2\x97\xA6", "\xE2\x96\xAA"};
        automatic_ += "<text:list-style style:name=\"" + name + "\">";
        for (std::size_t level = 0; level < 10; ++level) {
            const std::string kind = ordered ? "text:list-level-style-number" : "text:list-level-style-bullet", left = std::to_string(0.25 * static_cast<double>(level + 1)) + "in";
            automatic_ += "<" + kind + " text:level=\"" + std::to_string(level + 1) + "\" " + (ordered ? std::string("style:num-suffix=\".\" style:num-format=\"") + kFormats[level % 3] : std::string("text:bullet-char=\"") + kBullets[level % 3]) +
                          "\"><style:list-level-properties text:list-level-position-and-space-mode=\"label-alignment\"><style:list-level-label-alignment text:label-followed-by=\"listtab\" text:list-tab-stop-position=\"" + left +
                          "\" fo:text-indent=\"-0.25in\" fo:margin-left=\"" + left + "\"/></style:list-level-properties></" + kind + ">";
        }
        automatic_ += "</text:list-style>";
        return name;
    }

    Entries& entries_;
    std::set<std::string, std::less<>> names_, breaking_;
    std::map<std::string, std::string> made_;  // Automatic styles, by what they say.
    std::map<std::string, std::string> known_; // Pictures added already, by their bytes.
    std::map<bool, std::string> listStyles_;
    std::string automatic_, named_, manifest_, after_;
    int notes_ = 0, drawings_ = 0, tables_ = 0, open_ = 0;
    bool afterCode_ = false;
};

} // namespace

std::optional<RichDocument> ReadOdt(std::string_view file) {
    const auto entries = ReadZip(file);
    if (!entries) return std::nullopt;
    Reader reader(*entries);
    if (!reader.Open()) return std::nullopt;
    reader.Read({}); // First to see which size and font most of it has.
    return reader.Read(reader.Most());
}

std::string WriteOdt(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, Report& report, Carried& carried) {
    auto entries = ReadZip(old);
    if (!entries || !Find(*entries, "content.xml")) return {};
    Writer writer(*entries, report);
    if (!document.bodyStyle.empty()) writer.bodyStyle = document.bodyStyle;
    writer.Follow(document);
    const std::string part = *Find(*entries, "content.xml");
    const std::size_t close = part.rfind("</office:text>");
    if (close == std::string::npos) return {}; // <office:text/> has no room for text.
    const std::size_t begin = document.units.empty() ? close : document.units.front().begin, end = document.units.empty() ? close : document.units.back().end;
    const auto xml = ParseXml(part);
    const XmlNode* body = xml ? RootOf(*xml)->Child("office:body") : nullptr;
    const XmlNode* all = body ? body->Child("office:text") : nullptr;
    if (!all) return {};
    writer.Open(part, *all);
    const std::string text = Assemble(part, document, steps, writer);
    carried = std::move(writer.carried);
    std::string content = part.substr(0, begin) + text + part.substr(end);
    writer.Finish(content);
    *Find(*entries, "content.xml") = std::move(content);
    return WriteZip(*entries);
}

std::string EmptyOdt(const std::string& font) {
    std::string spaces;
    for (const Space& space : kSpaces) spaces += std::string(" xmlns:") + space.prefix + "=\"" + space.address + "\"";
    const std::string open = spaces + " office:version=\"1.3\">";
    return WriteZip({
        {"mimetype", kType, true}, // First and as it is, so that programs can tell what the file is.
        {"META-INF/manifest.xml", std::string(kHead) + "<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.3\"><manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.3\" manifest:media-type=\"" + kType +
            "\"/><manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/><manifest:file-entry manifest:full-path=\"styles.xml\" manifest:media-type=\"text/xml\"/></manifest:manifest>"},
        {"content.xml", std::string(kHead) + "<office:document-content" + open + "<office:automatic-styles></office:automatic-styles><office:body><office:text></office:text></office:body></office:document-content>"},
        {"styles.xml", std::string(kHead) + "<office:document-styles" + open + "<office:styles><style:default-style style:family=\"paragraph\"><style:paragraph-properties fo:margin-bottom=\"0.1in\" fo:line-height=\"115%\"/><style:text-properties fo:font-family=\"" +
            EscapeXml("'" + font + "'") + "\" fo:font-size=\"11pt\"/></style:default-style><style:style style:name=\"Standard\" style:family=\"paragraph\" style:class=\"text\"/></office:styles>"
            "<office:automatic-styles><style:page-layout style:name=\"Page\"><style:page-layout-properties fo:page-width=\"8.268in\" fo:page-height=\"11.693in\" fo:margin-top=\"1in\" fo:margin-bottom=\"1in\" fo:margin-left=\"1in\" fo:margin-right=\"1in\"/></style:page-layout></office:automatic-styles>"
            "<office:master-styles><style:master-page style:name=\"Standard\" style:page-layout-name=\"Page\"/></office:master-styles></office:document-styles>"},
    });
}

} // namespace mdpp::convert
