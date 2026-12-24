// Word documents: a zip file with the text in word/document.xml.
#include <algorithm>
#include <array>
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

constexpr int kTwipsPerInch = 1440, kEmuPerPixel = 9525;
constexpr std::size_t kLevels = 9;
constexpr char kHead[] = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n";
constexpr char kWordSpace[] = "http://schemas.openxmlformats.org/wordprocessingml/2006/main";
constexpr char kRelSpace[] = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
constexpr char kFields[] = "fields that Word fills in, such as page numbers and tables of contents";

using Entries = std::vector<ZipEntry>;

template <typename List>
auto* Find(List& entries, std::string_view name) {
    const auto found = std::ranges::find(entries, name, &ZipEntry::name);
    return found == entries.end() ? nullptr : &found->bytes;
}

std::string FolderOf(const std::string& path) { return path.substr(0, path.rfind('/') + 1); }
std::string RelationsOf(const std::string& path) { return FolderOf(path) + "_rels/" + path.substr(path.rfind('/') + 1) + ".rels"; }

// A target is relative to the part that names it, or starts at the root.
std::string Resolve(const std::string& folder, std::string target) {
    if (target.starts_with('/')) return target.substr(1);
    std::string base = folder;
    while (target.starts_with("../")) {
        target.erase(0, 3);
        base = base.empty() ? base : FolderOf(base.substr(0, base.size() - 1));
    }
    return base + target;
}

struct Relation {
    std::string type, target; // type: only its last word, such as "image".
    bool external = false;
};
using Relations = std::map<std::string, Relation, std::less<>>;

Relations ReadRelations(const Entries& entries, const std::string& part) {
    Relations relations;
    const std::string* text = Find(entries, RelationsOf(part));
    const auto xml = text ? ParseXml(*text) : std::nullopt;
    if (!xml) return relations;
    for (const XmlNode& each : RootOf(*xml)->children) {
        if (!each.Is("Relationship")) continue;
        const std::string_view type = each.Attribute("Type");
        const bool external = each.Attribute("TargetMode") == "External";
        const std::string target(each.Attribute("Target"));
        relations[std::string(each.Attribute("Id"))] = {std::string(type.substr(type.rfind('/') + 1)), external ? target : Resolve(FolderOf(part), target), external};
    }
    return relations;
}

std::string MainPart(const Entries& entries) {
    for (const auto& [id, relation] : ReadRelations(entries, "")) {
        if (relation.type == "officeDocument") return relation.target;
    }
    return "word/document.xml";
}

std::string PartOf(const Relations& relations, std::string_view type) {
    const auto found = std::ranges::find_if(relations, [&](const auto& each) { return each.second.type == type; });
    return found == relations.end() ? std::string() : found->second.target;
}

std::string_view Value(const XmlNode* node) { return node ? node->Attribute("w:val") : std::string_view{}; }
int Number(std::string_view text) { return std::atoi(std::string(text.substr(0, 12)).c_str()); }
bool IsOn(const XmlNode& node) {
    const std::string_view value = Value(&node);
    return !(value == "0" || value == "false" || value == "none" || value == "off");
}

constexpr std::pair<std::string_view, const char*> kHighlights[] = {{"yellow", "ffff00"}, {"green", "00ff00"}, {"cyan", "00ffff"}, {"magenta", "ff00ff"}, {"blue", "0000ff"}, {"red", "ff0000"},
    {"darkBlue", "000080"}, {"darkCyan", "008080"}, {"darkGreen", "008000"}, {"darkMagenta", "800080"}, {"darkRed", "800000"}, {"darkYellow", "808000"}, {"darkGray", "808080"},
    {"lightGray", "c0c0c0"}, {"black", "000000"}, {"white", "ffffff"}};

// --- Reading -----------------------------------------------------------------

class Reader : public RichReader {
public:
    explicit Reader(const Entries& entries) : entries_(entries), main_(MainPart(entries)), relations_(ReadRelations(entries, main_)) {}

    bool Open() {
        const std::string* text = Find(entries_, main_);
        document_ = text ? ParseXml(*text) : std::nullopt;
        const XmlNode* root = document_ ? RootOf(*document_) : nullptr;
        body_ = root && root->Is("w:document") ? root->Child("w:body") : nullptr;
        if (!body_) return false;
        ReadTheme();
        ReadStyles();
        ReadNumbering();
        footnotes_ = ReadNotes("footnotes", "w:footnote");
        endnotes_ = ReadNotes("endnotes", "w:endnote");
        return true;
    }

    RichDocument Read(const Usual& usual) {
        counters_.clear();
        overridden_.clear();
        fields_.clear();
        Flow flow;
        Begin(usual, flow);
        for (const XmlNode& child : body_->children) {
            if (!child.IsElement() || child.Is("w:sectPr")) continue;
            at_ = child.begin;
            flow.At(child.begin, child.end);
            Block(child);
            if (!fields_.empty()) flow.JoinNext();
        }
        looks_.emplace("", standard_);
        RichDocument out = End(flow);
        const bool dressed = std::ranges::any_of(relations_, [](const auto& each) { return each.second.type == "header" || each.second.type == "footer"; });
        if (dressed) out.aside.push_back("the header and footer of the pages");
        return out;
    }

private:
    struct Style {
        std::string name; // In small letters; Word writes the English one in every language.
        std::string basedOn;
        const XmlNode* node = nullptr;
    };
    struct Resolved {
        std::string kind; // "heading", "quote", "code", "item" or empty.
        int level = 0;
        Look look;
        std::string align;
        int list = 0, listLevel = 0;
        bool known = true; // One that MDP can say.
    };
    struct ListLevel {
        bool ordered = false, none = false;
        int start = 1;
    };
    struct Numbered {
        std::string source; // The abstract list, which counts for all that share it.
        std::map<int, int> starts;
    };
    struct Field {
        std::string instruction, link;
        bool shows = false; // Past the instruction.
    };

    const XmlNode* Load(const std::string& type) {
        const std::string* text = Find(entries_, PartOf(relations_, type));
        auto parsed = text ? ParseXml(*text) : std::nullopt;
        if (!parsed) return nullptr;
        return RootOf(parts_[type] = std::move(*parsed));
    }

    void ReadTheme() {
        const XmlNode* theme = Load("theme");
        const XmlNode* elements = theme ? theme->Child("a:themeElements") : nullptr;
        const XmlNode* fonts = elements ? elements->Child("a:fontScheme") : nullptr;
        const auto face = [&](const char* which) {
            const XmlNode* font = fonts ? fonts->Child(which) : nullptr;
            const XmlNode* latin = font ? font->Child("a:latin") : nullptr;
            return std::string(latin ? latin->Attribute("typeface") : std::string_view{});
        };
        major_ = face("a:majorFont");
        minor_ = face("a:minorFont");
    }

    void ReadStyles() {
        standard_.size = 20; // What Word uses where nothing is said.
        const XmlNode* styles = Load("styles");
        if (!styles) {
            defaults_ = standard_;
            return;
        }
        if (const XmlNode* defaults = styles->Child("w:docDefaults")) {
            const XmlNode* run = defaults->Child("w:rPrDefault");
            if (run && run->Child("w:rPr")) Apply(*run->Child("w:rPr"), standard_);
        }
        for (const XmlNode& each : styles->children) {
            if (!each.Is("w:style")) continue;
            const std::string id(each.Attribute("w:styleId"));
            styles_[id] = {Lower(Value(each.Child("w:name"))), std::string(Value(each.Child("w:basedOn"))), &each};
            const std::string_view isDefault = each.Attribute("w:default");
            if (each.Attribute("w:type") == "paragraph" && (isDefault == "1" || isDefault == "true")) defaultStyle_ = id;
        }
        defaults_ = standard_;
        standard_ = StyleOf(defaultStyle_).look;
    }

    // From the one it is based on to itself.
    std::vector<const Style*> Chain(const std::string& id) const {
        constexpr std::size_t kLongest = 20;
        std::vector<const Style*> chain;
        for (auto at = styles_.find(id); at != styles_.end() && chain.size() < kLongest; at = styles_.find(at->second.basedOn)) chain.insert(chain.begin(), &at->second);
        return chain;
    }

    Resolved StyleOf(const std::string& id) {
        if (const auto known = resolved_.find(id); known != resolved_.end()) return known->second;
        Resolved out;
        out.look = defaults_;
        for (const Style* style : Chain(id)) {
            const std::string& name = style->name;
            const auto is = [&](const char* kind, int level = 0) { out.kind = kind, out.level = level, out.known = true; };
            if (name.starts_with("heading ") && name.size() == 9 && name[8] >= '1' && name[8] <= '9') is("heading", std::min(name[8] - '0', 6));
            else if (name == "title") is("heading", 1);
            else if (name == "quote" || name == "intense quote" || name == "block text") is("quote");
            else if (name == "code" || name == "source code" || name == "html preformatted" || name == "macro text") is("code");
            else if (name == "list paragraph" || name.starts_with("list bullet") || name.starts_with("list number") || name.starts_with("list continue")) is("item");
            else if (name != "normal" && name != "body text" && name != "footnote text" && name != "endnote text" && name != "no spacing" && name != "normal (web)") out.known = false;
            if (const XmlNode* run = style->node->Child("w:rPr")) Apply(*run, out.look);
            const XmlNode* paragraph = style->node->Child("w:pPr");
            if (!paragraph) continue;
            if (const XmlNode* outline = paragraph->Child("w:outlineLvl"); outline && out.kind.empty() && Number(Value(outline)) < 6) is("heading", std::max(0, Number(Value(outline))) + 1);
            if (const XmlNode* align = paragraph->Child("w:jc")) out.align = Align(Value(align));
            ReadList(*paragraph, out.list, out.listLevel);
        }
        return resolved_[id] = out;
    }

    static std::string Align(std::string_view value) { return value == "center" ? "center" : value == "right" || value == "end" ? "right" : value == "both" || value == "distribute" ? "justify" : ""; }

    static void ReadList(const XmlNode& paragraph, int& list, int& level) {
        const XmlNode* numbering = paragraph.Child("w:numPr");
        if (!numbering) return;
        if (const XmlNode* id = numbering->Child("w:numId")) list = Number(Value(id));
        if (const XmlNode* at = numbering->Child("w:ilvl")) level = std::clamp(Number(Value(at)), 0, static_cast<int>(kLevels) - 1);
    }

    void Apply(const XmlNode& properties, Look& look) {
        if (const XmlNode* style = properties.Child("w:rStyle")) {
            for (const Style* each : Chain(std::string(Value(style)))) {
                const XmlNode* run = each->node->Child("w:rPr");
                if (run && !run->Child("w:rStyle")) Apply(*run, look);
                if (each->name == "html code" || each->name == "code char" || each->name == "verbatim char") look.code = true;
            }
        }
        for (const XmlNode& each : properties.children) {
            const std::string_view value = Value(&each);
            if (each.Is("w:b")) look.bold = IsOn(each);
            else if (each.Is("w:i")) look.italic = IsOn(each);
            else if (each.Is("w:strike") || each.Is("w:dstrike")) look.strike = IsOn(each);
            else if (each.Is("w:u")) look.underline = IsOn(each);
            else if (each.Is("w:vertAlign")) look.sup = value == "superscript", look.sub = value == "subscript";
            else if (each.Is("w:sz")) look.size = std::clamp(Number(value), 2, 1600);
            else if (each.Is("w:color")) look.color = value == "auto" ? std::string() : HexColor("#" + std::string(value));
            else if (each.Is("w:highlight")) {
                const auto known = std::ranges::find(kHighlights, value, &std::pair<std::string_view, const char*>::first);
                look.background = known == std::end(kHighlights) ? "" : known->second;
            } else if (each.Is("w:shd")) {
                const std::string_view fill = each.Attribute("w:fill");
                look.background = fill.empty() || fill == "auto" ? std::string() : HexColor("#" + std::string(fill));
            } else if (each.Is("w:rFonts")) {
                const std::string_view theme = each.Attribute(each.Attribute("w:asciiTheme").empty() ? "w:hAnsiTheme" : "w:asciiTheme");
                const std::string_view named = each.Attribute(each.Attribute("w:ascii").empty() ? "w:hAnsi" : "w:ascii");
                const std::string font = theme.starts_with("major") ? major_ : theme.starts_with("minor") ? minor_ : std::string(named);
                if (!font.empty()) look.font = font, look.code = IsTypewriter(font);
            }
        }
    }

    void ReadNumbering() {
        const XmlNode* numbering = Load("numbering");
        if (!numbering) return;
        for (const XmlNode& each : numbering->children) {
            if (each.Is("w:abstractNum")) {
                auto& levels = lists_[std::string(each.Attribute("w:abstractNumId"))];
                for (const XmlNode& level : each.children) {
                    const int index = level.Is("w:lvl") ? Number(level.Attribute("w:ilvl")) : -1;
                    if (index < 0 || index >= static_cast<int>(kLevels)) continue;
                    const std::string_view format = Value(level.Child("w:numFmt"));
                    const XmlNode* start = level.Child("w:start");
                    levels[static_cast<std::size_t>(index)] = {format != "bullet" && format != "none", format == "none", start ? std::clamp(Number(Value(start)), 0, 99999999) : 1};
                }
            } else if (each.Is("w:num")) {
                Numbered& number = numbers_[Number(each.Attribute("w:numId"))];
                number.source = Value(each.Child("w:abstractNumId"));
                for (const XmlNode& change : each.children) {
                    if (const XmlNode* start = change.Is("w:lvlOverride") ? change.Child("w:startOverride") : nullptr) number.starts[Number(change.Attribute("w:ilvl"))] = std::clamp(Number(Value(start)), 0, 99999999);
                }
            }
        }
    }

    using Notes = std::map<std::string, const XmlNode*, std::less<>>;
    Notes ReadNotes(const std::string& type, std::string_view element) {
        Notes notes;
        const XmlNode* all = Load(type);
        if (!all) return notes;
        for (const XmlNode& each : all->children) {
            if (each.Is(element) && each.Attribute("w:type").empty()) notes[std::string(each.Attribute("w:id"))] = &each;
        }
        return notes;
    }

    void Block(const XmlNode& node) {
        if (node.Is("w:p")) Paragraph(node);
        else if (node.Is("w:tbl")) Table(node);
        else if (node.Is("w:sdt")) {
            if (const XmlNode* content = node.Child("w:sdtContent")) Inside(*content);
        } else if (node.Is("w:customXml") || node.Is("w:ins") || node.Is("w:moveTo")) Inside(node);
        else if (node.Is("w:altChunk")) Lose("a document inside the document");
        else if (node.Is("w:del") || node.Is("w:moveFrom")) Lose("tracked changes");
    }
    void Inside(const XmlNode& node) {
        for (const XmlNode& child : node.children) Block(child);
    }

    std::vector<Node> Blocks(const XmlNode& node) {
        const std::vector<Field> fields = std::exchange(fields_, {});
        std::vector<Node> blocks = Apart([&] { Inside(node); });
        fields_ = fields;
        return blocks;
    }

    void Paragraph(const XmlNode& node) {
        if (!inNote_) at_ = node.begin;
        static const XmlNode kNone;
        const XmlNode* found = node.Child("w:pPr");
        const XmlNode& properties = found ? *found : kNone;
        const XmlNode* style = properties.Child("w:pStyle");
        const std::string id = style ? std::string(Value(style)) : defaultStyle_;
        const Resolved named = StyleOf(id);
        int list = named.list;
        Shape shape{named.kind, named.level, named.align};
        shape.depth = named.listLevel;
        ReadList(properties, list, shape.depth);
        const auto number = numbers_.find(list);
        if (list > 0 && number != numbers_.end() && named.kind != "heading") {
            const ListLevel& level = lists_[number->second.source][static_cast<std::size_t>(shape.depth)];
            shape.inList = !level.none;
            shape.ordered = level.ordered;
            shape.list = list;
            shape.number = Count(number->second, list, shape.depth);
        }
        if (const XmlNode* align = properties.Child("w:jc")) shape.align = Align(Value(align));
        const XmlNode* border = properties.Child("w:pBdr");
        shape.ruled = border && (border->Child("w:bottom") || border->Child("w:top"));

        for (const std::string_view each : {"w:ind", "w:spacing", "w:tabs", "w:shd", "w:framePr"}) {
            if (properties.Child(each) && !(each == "w:ind" && (shape.inList || named.kind == "item"))) {
                Lose(kParagraphShape, true);
                break;
            }
        }
        if (!named.known && named.kind.empty()) Lose("the names of paragraph styles", true);
        if (properties.Child("w:sectPr")) Lose("a section with its own page setup", true);
        if (const XmlNode* page = properties.Child("w:pageBreakBefore"); page && IsOn(*page)) Lose("page breaks", true);
        BeginParagraph(named.look, named.kind, id);
        Runs(node, {});
        EndParagraph(shape);
    }

    int Count(const Numbered& number, int list, int level) {
        auto& counts = counters_[number.source];
        const auto at = static_cast<std::size_t>(level);
        const auto change = number.starts.find(level);
        if (change != number.starts.end() && overridden_.insert({list, level}).second) counts[at] = change->second;
        else counts[at] = counts[at] < 0 ? lists_[number.source][at].start : counts[at] + 1;
        for (std::size_t deeper = at + 1; deeper < counts.size(); ++deeper) counts[deeper] = -1;
        return counts[at];
    }

    void Runs(const XmlNode& node, const std::string& link) {
        for (const XmlNode& child : node.children) {
            if (child.Is("w:r")) {
                OneRun(child, link);
            } else if (child.Is("w:hyperlink")) {
                const auto relation = relations_.find(child.Attribute("r:id"));
                const std::string_view anchor = child.Attribute("w:anchor");
                std::string address = relation == relations_.end() ? std::string() : relation->second.target;
                if (address.empty() && !anchor.empty()) Lose("links to places in the same document");
                if (!address.empty() && !anchor.empty()) address += "#" + std::string(anchor);
                Runs(child, address.empty() ? link : address);
            } else if (child.Is("w:fldSimple")) {
                const std::string address = LinkIn(child.Attribute("w:instr"));
                if (address.empty()) Lose(kFields);
                Runs(child, address.empty() ? link : address);
            } else if (child.Is("w:sdt")) {
                if (const XmlNode* content = child.Child("w:sdtContent")) Runs(*content, link);
            } else if (child.Is("w:ins") || child.Is("w:moveTo")) {
                Lose("tracked changes");
                Runs(child, link);
            } else if (child.Is("w:del") || child.Is("w:moveFrom")) {
                Lose("tracked changes");
            } else if (child.Is("w:smartTag") || child.Is("w:customXml") || child.Is("w:bdo") || child.Is("w:dir")) {
                Runs(child, link);
            } else if (child.Is("m:oMath") || child.Is("m:oMathPara")) {
                Lose("the layout of formulas");
                Put(paragraph_, Node::Text(XmlText(child)), link);
            } else if (child.Is("w:commentRangeStart")) {
                Lose("comments", true);
            }
        }
    }

    static std::string LinkIn(std::string_view instruction) {
        const std::size_t at = instruction.find("HYPERLINK");
        const std::size_t open = at == std::string_view::npos ? at : instruction.find('"', at), close = open == std::string_view::npos ? open : instruction.find('"', open + 1);
        if (close == std::string_view::npos || instruction.substr(at, open - at).find("\\l") != std::string_view::npos) return {};
        return std::string(instruction.substr(open + 1, close - open - 1));
    }

    void OneRun(const XmlNode& run, const std::string& link) {
        Look look = paragraph_;
        if (const XmlNode* properties = run.Child("w:rPr")) {
            Apply(*properties, look);
            if (const XmlNode* hidden = properties->Child("w:vanish"); hidden && IsOn(*hidden)) {
                Lose("hidden text");
                return;
            }
            for (const std::string_view each : {"w:caps", "w:smallCaps", "w:outline", "w:shadow", "w:emboss", "w:imprint", "w:bdr", "w:effect"}) {
                const XmlNode* effect = properties->Child(each);
                if (effect && IsOn(*effect)) Lose("effects on letters, such as small capitals");
            }
        }
        RunContent(run, look, link);
    }

    void RunContent(const XmlNode& run, const Look& look, const std::string& given) {
        const bool code = code_ || look.code;
        for (const XmlNode& child : run.children) {
            if (child.Is("w:fldChar")) {
                constexpr std::size_t kDeepest = 50;
                const std::string_view type = child.Attribute("w:fldCharType");
                if (type == "begin" && fields_.size() < kDeepest) {
                    fields_.push_back({});
                } else if (type == "separate" && !fields_.empty()) {
                    Field& field = fields_.back();
                    field.shows = true;
                    field.link = LinkIn(field.instruction);
                    if (field.link.empty()) Lose(kFields);
                } else if (type == "end" && !fields_.empty()) {
                    if (!fields_.back().shows) Lose(kFields);
                    fields_.pop_back();
                }
                continue;
            }
            if (child.Is("w:instrText")) {
                if (!fields_.empty() && !fields_.back().shows) fields_.back().instruction += XmlText(child);
                continue;
            }
            if (std::ranges::any_of(fields_, [](const Field& field) { return !field.shows; })) continue;
            std::string link = given;
            for (const Field& field : fields_) {
                if (!field.link.empty()) link = field.link;
            }
            if (child.Is("w:t")) {
                Put(look, Node::Text(XmlText(child)), link);
            } else if (child.Is("w:br") || child.Is("w:cr")) {
                if (child.Attribute("w:type") == "page" || child.Attribute("w:type") == "column") Lose("page breaks");
                else Put(look, code ? Node::Text("\n") : Node::Element("br"), link);
            } else if (child.Is("w:tab")) {
                if (!code) Lose("tabs, which became spaces");
                Put(look, Node::Text(code ? "\t" : " "), link);
            } else if (child.Is("w:noBreakHyphen")) {
                Put(look, Node::Text("\xE2\x80\x91"), link);
            } else if (child.Is("w:sym")) {
                Lose("symbols from special fonts");
                Put(look, Node::Text("\xE2\x96\xAA"), link);
            } else if (child.Is("w:footnoteReference") || child.Is("w:endnoteReference")) {
                Note(child.Is("w:footnoteReference") ? footnotes_ : endnotes_, child.Attribute("w:id"));
            } else if (child.Is("w:drawing") || child.Is("w:pict") || child.Is("w:object")) {
                if (child.Is("w:object")) Lose("objects from other programs");
                Drawing(child, link);
            } else if (child.Is("mc:AlternateContent")) {
                const XmlNode* chosen = child.Child("mc:Choice");
                if (!chosen) chosen = child.Child("mc:Fallback");
                if (chosen) RunContent(*chosen, look, given);
            } else if (child.Is("w:commentReference")) {
                Lose("comments", true);
            }
        }
    }

    void Note(const Notes& notes, std::string_view id) {
        if (const auto found = notes.find(id); found != notes.end()) PutNote([&] { Inside(*found->second); });
    }

    // Finds pictures and text boxes, however deep they are.
    void Drawing(const XmlNode& node, const std::string& link) {
        int width = 0;
        std::string description;
        bool any = false;
        const auto look = [&](const auto& self, const XmlNode& in) -> void {
            for (const XmlNode& child : in.children) {
                if (child.Is("wp:extent")) width = static_cast<int>(std::clamp(std::atoll(std::string(child.Attribute("cx").substr(0, 15)).c_str()) / kEmuPerPixel, 0LL, 5000LL));
                if (child.Is("wp:docPr")) description = child.Attribute("descr");
                if (child.Is("wp:anchor")) Lose("where pictures and shapes float on the page");
                if (child.Is("a:blip") || child.Is("v:imagedata")) {
                    any = true;
                    Image(child.Attribute(child.Is("v:imagedata") ? "r:id" : child.Attribute("r:embed").empty() ? "r:link" : "r:embed"), width, description, link);
                } else if (child.Is("w:txbxContent")) {
                    any = true;
                    PutTextBox([&] { Inside(child); });
                } else if (child.Is("mc:AlternateContent")) {
                    if (const XmlNode* chosen = child.Child("mc:Choice")) self(self, *chosen);
                } else {
                    self(self, child);
                }
            }
        };
        look(look, node);
        if (!any && !node.Is("w:object")) Lose("charts, shapes and diagrams");
    }

    void Image(std::string_view id, int width, const std::string& description, const std::string& link) {
        const auto relation = relations_.find(id);
        if (relation == relations_.end()) return;
        const std::string& path = relation->second.target;
        const std::string* bytes = relation->second.external ? nullptr : Find(entries_, path);
        if (bytes || relation->second.external) PutPicture(path, bytes, width, description, link);
    }

    static bool Dressed(const XmlNode* properties) { // In another way than the tables written here.
        if (!properties) return false;
        const XmlNode* borders = properties->Child("w:tblBorders");
        return properties->Child("w:tblStyle") || (borders && std::ranges::any_of(borders->children, [](const XmlNode& each) { return each.IsElement() && Lower(each.Attribute("w:color")) != "d0d7de"; }));
    }

    void Table(const XmlNode& node) {
        struct Merge {
            std::size_t row, cell; // Where it began.
        };
        std::vector<Node> rows;
        std::map<int, Merge> merges;
        const XmlNode* properties = node.Child("w:tblPr");
        const XmlNode* look = properties ? properties->Child("w:tblLook") : nullptr;
        constexpr long kFirstRow = 0x20;
        const bool firstIsHead = look && (look->Attribute("w:firstRow") == "1" || (std::strtol(std::string(Value(look)).c_str(), nullptr, 16) & kFirstRow) != 0);
        if (Dressed(properties)) Lose(kTableShape, true);
        const auto line = [&](const XmlNode& row) {
            const XmlNode* own = row.Child("w:trPr");
            const XmlNode* marked = own ? own->Child("w:tblHeader") : nullptr;
            const bool head = rows.empty() && (firstIsHead || (marked && IsOn(*marked)));
            Node out = Node::Element("tr");
            int column = 0;
            const auto cells = [&](const auto& self, const XmlNode& in) -> void {
                for (const XmlNode& cell : in.children) {
                    if (cell.Is("w:sdt") && cell.Child("w:sdtContent")) self(self, *cell.Child("w:sdtContent"));
                    if (!cell.Is("w:tc")) continue;
                    const XmlNode* shape = cell.Child("w:tcPr");
                    const XmlNode* wide = shape ? shape->Child("w:gridSpan") : nullptr;
                    const int span = wide ? std::clamp(Number(Value(wide)), 1, 100) : 1;
                    if (!inNote_) at_ = cell.begin;
                    if (shape && shape->Child("w:tcBorders")) Lose(kTableShape, true);
                    const XmlNode* shade = shape ? shape->Child("w:shd") : nullptr;
                    const std::string fill = shade ? HexColor("#" + std::string(shade->Attribute("w:fill"))) : std::string(); // "auto" is no colour.
                    const XmlNode* merge = shape ? shape->Child("w:vMerge") : nullptr;
                    if (merge && Value(merge) != "restart") {
                        if (const auto began = merges.find(column); began != merges.end()) {
                            Node& first = rows[began->second.row].children[began->second.cell];
                            const int covered = std::max(1, Number(first.Attribute("rowspan"))) + 1;
                            std::erase_if(first.attributes, [](const auto& each) { return each.first == "rowspan"; });
                            first.Set("rowspan", std::to_string(covered));
                        }
                        column += span;
                        continue;
                    }
                    if (merge) merges[column] = {rows.size(), out.children.size()};
                    else merges.erase(column);
                    const bool before = std::exchange(inHead_, head);
                    const bool outer = std::exchange(inCell_, true);
                    std::vector<Node> inside = Blocks(cell);
                    if (!inNote_) at_ = cell.begin;
                    out.children.push_back(Cell(head, std::move(inside), span, fill));
                    inHead_ = before;
                    inCell_ = outer;
                    column += span;
                }
            };
            cells(cells, row);
            rows.push_back(std::move(out)); // Even an empty one: merges count on it.
        };
        const auto lines = [&](const auto& self, const XmlNode& in) -> void {
            for (const XmlNode& child : in.children) {
                if (child.Is("w:tr")) line(child);
                else if (child.Is("w:sdt") && child.Child("w:sdtContent")) self(self, *child.Child("w:sdtContent"));
            }
        };
        lines(lines, node);
        AddTable(std::move(rows));
    }

    const Entries& entries_;
    std::string main_;
    Relations relations_;
    std::optional<XmlNode> document_;
    const XmlNode* body_ = nullptr;
    std::map<std::string, XmlNode> parts_;
    std::string major_, minor_, defaultStyle_;
    Look defaults_, standard_;
    std::map<std::string, Style> styles_;
    std::map<std::string, Resolved> resolved_;
    std::map<std::string, std::array<ListLevel, kLevels>> lists_;
    std::map<int, Numbered> numbers_;
    struct Counts : std::array<int, kLevels> {
        Counts() { fill(-1); }
    };
    std::map<std::string, Counts> counters_;
    std::set<std::pair<int, int>> overridden_;
    Notes footnotes_, endnotes_;

    std::vector<Field> fields_;
};

// --- Writing -----------------------------------------------------------------

struct StyleText {
    std::string_view name; // As Word names it.
    const char* id;
    const char* type;
    std::string_view rest;
};
#define HEADING(level, before, after, look)                                                                                             \
    "<w:basedOn w:val=\"Normal\"/><w:next w:val=\"Normal\"/><w:qFormat/><w:pPr><w:keepNext/><w:spacing w:before=\"" before "\" w:after=\"" after \
    "\"/><w:outlineLvl w:val=\"" level "\"/></w:pPr><w:rPr><w:b/>" look "</w:rPr>"
constexpr StyleText kStyles[] = {
    {"heading 1", "Heading1", "paragraph", HEADING("0", "360", "120", "<w:sz w:val=\"40\"/>")},
    {"heading 2", "Heading2", "paragraph", HEADING("1", "300", "100", "<w:sz w:val=\"32\"/>")},
    {"heading 3", "Heading3", "paragraph", HEADING("2", "240", "80", "<w:sz w:val=\"26\"/>")},
    {"heading 4", "Heading4", "paragraph", HEADING("3", "200", "80", "")},
    {"heading 5", "Heading5", "paragraph", HEADING("4", "160", "60", "<w:sz w:val=\"20\"/>")},
    {"heading 6", "Heading6", "paragraph", HEADING("5", "160", "60", "<w:color w:val=\"666666\"/><w:sz w:val=\"20\"/>")},
    {"List Paragraph", "ListParagraph", "paragraph", "<w:basedOn w:val=\"Normal\"/><w:qFormat/><w:pPr><w:ind w:left=\"720\"/><w:contextualSpacing/></w:pPr>"},
    {"Quote", "Quote", "paragraph", "<w:basedOn w:val=\"Normal\"/><w:qFormat/><w:pPr><w:pBdr><w:left w:val=\"single\" w:sz=\"18\" w:space=\"10\" w:color=\"D0D7DE\"/></w:pBdr><w:ind w:left=\"360\"/></w:pPr><w:rPr><w:color w:val=\"59636E\"/></w:rPr>"},
    {"Code", "Code", "paragraph", "<w:basedOn w:val=\"Normal\"/><w:qFormat/><w:pPr><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"F6F8FA\"/></w:pPr><w:rPr><w:rFonts w:ascii=\"Consolas\" w:hAnsi=\"Consolas\" w:cs=\"Consolas\"/><w:noProof/><w:sz w:val=\"20\"/></w:rPr>"},
    {"HTML Code", "HTMLCode", "character", "<w:rPr><w:rFonts w:ascii=\"Consolas\" w:hAnsi=\"Consolas\" w:cs=\"Consolas\"/><w:sz w:val=\"20\"/></w:rPr>"},
    {"Hyperlink", "Hyperlink", "character", "<w:rPr><w:color w:val=\"0563C1\"/><w:u w:val=\"single\"/></w:rPr>"},
    {"footnote text", "FootnoteText", "paragraph", "<w:basedOn w:val=\"Normal\"/><w:pPr><w:spacing w:after=\"0\"/></w:pPr><w:rPr><w:sz w:val=\"18\"/></w:rPr>"},
    {"footnote reference", "FootnoteReference", "character", "<w:rPr><w:vertAlign w:val=\"superscript\"/></w:rPr>"},
};
#undef HEADING

// Before the last end tag of a part.
void InsertBeforeEnd(std::string& part, std::string_view tag, const std::string& text) {
    if (const std::size_t at = part.rfind(tag); at != std::string::npos) part.insert(at, text);
}

class Writer : public RichWriter {
public:
    Writer(Entries& entries, Report& report) : RichWriter(report), entries_(entries), main_(MainPart(entries)), relations_(ReadRelations(entries, main_)) {
        const auto each = [&](const char* type, const auto& take) {
            const std::string* text = Find(entries_, PartOf(relations_, type));
            const auto xml = text ? ParseXml(*text) : std::nullopt;
            if (!xml) return;
            for (const XmlNode& node : RootOf(*xml)->children) take(node);
        };
        each("styles", [&](const XmlNode& node) {
            if (!node.Is("w:style")) return;
            const std::string id(node.Attribute("w:styleId"));
            ids_.insert(id);
            named_.emplace(Lower(Value(node.Child("w:name"))), id);
        });
        each("numbering", [&](const XmlNode& node) {
            if (node.Is("w:num")) lastList_ = std::max(lastList_, Number(node.Attribute("w:numId")));
            if (node.Is("w:abstractNum")) lastAbstract_ = std::max(lastAbstract_, Number(node.Attribute("w:abstractNumId")));
        });
        each("footnotes", [&](const XmlNode& node) { lastNote_ = std::max(lastNote_, Number(node.Attribute("w:id"))); });
    }

    const std::string& Main() const { return main_; }
    std::string bodyStyle; // Empty for the default one.

    // Adds everything the new text refers to.
    void Finish() {
        if (!styles_.empty()) InsertBeforeEnd(entries_[Part("styles", "styles", "w:styles")].bytes, "</w:styles>", styles_);
        if (!lists_.empty()) {
            std::string& part = entries_[Part("numbering", "numbering", "w:numbering")].bytes;
            // Word wants all the abstract lists first.
            const std::size_t first = std::min(part.find("<w:num "), part.rfind("</w:numbering>"));
            if (first != std::string::npos) part.insert(first, Abstract(lastAbstract_ + 1, true) + Abstract(lastAbstract_ + 2, false));
            const std::size_t last = std::min(part.find("<w:numIdMacAtCleanup"), part.rfind("</w:numbering>"));
            if (last != std::string::npos) part.insert(last, lists_);
        }
        if (!notes_.empty()) InsertBeforeEnd(entries_[Part("footnotes", "footnotes", "w:footnotes")].bytes, "</w:footnotes>", notes_);
        const std::string path = RelationsOf(main_);
        const std::string none = std::string(kHead) + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"></Relationships>";
        if (!Find(entries_, path)) entries_.push_back({path, none});
        std::string& relations = *Find(entries_, path);
        if (relations.find("</Relationships>") == std::string::npos) relations = none;
        InsertBeforeEnd(relations, "</Relationships>", added_);
        if (std::string* types = Find(entries_, "[Content_Types].xml")) {
            for (const std::string& extension : pictures_) {
                if (Lower(*types).find("extension=\"" + extension + "\"") != std::string::npos) continue;
                types_ += "<Default Extension=\"" + extension + "\" ContentType=\"image/" + (extension == "jpg" ? "jpeg" : extension) + "\"/>";
            }
            InsertBeforeEnd(*types, "</Types>", types_);
        }
    }

protected:
    // --- Of the old file

    bool Paragraphs(const XmlNode& in, std::vector<const XmlNode*>& out, const XmlNode*&) const override {
        if (in.Is("w:p")) out.push_back(&in);
        return in.Is("w:p") || in.Is("w:tcPr") || in.Is("w:bookmarkStart") || in.Is("w:bookmarkEnd") || in.Is("w:proofErr");
    }

    bool Fits(const Paragraph& paragraph, const XmlNode& old) const override {
        if (paragraph.kind != Kind::Item && paragraph.kind != Kind::ItemMore) return true;
        const XmlNode* shape = old.Child("w:pPr");
        const XmlNode* number = shape ? shape->Child("w:numPr") : nullptr;
        if (paragraph.kind == Kind::ItemMore) return !number;
        const XmlNode* level = number ? number->Child("w:ilvl") : nullptr;
        return paragraph.level == (level ? Number(Value(level)) : 0);
    }

    bool MayCopy(const XmlNode&) const override { return true; } // What belongs to one place is left out below.

    Grid OldTable(const XmlNode& table) const override {
        Grid grid;
        const auto cells = [&](const auto& self, const XmlNode& in) -> void {
            for (const XmlNode& child : in.children) {
                if (child.Is("w:sdt") && child.Child("w:sdtContent")) self(self, *child.Child("w:sdtContent"));
                if (!child.Is("w:tc")) continue;
                const XmlNode* shape = child.Child("w:tcPr");
                const XmlNode* merge = shape ? shape->Child("w:vMerge") : nullptr;
                if (!merge || Value(merge) == "restart") grid.back().cells.push_back(&child);
            }
        };
        const auto rows = [&](const auto& self, const XmlNode& in) -> void {
            for (const XmlNode& child : in.children) {
                if (child.Is("w:sdt") && child.Child("w:sdtContent")) self(self, *child.Child("w:sdtContent"));
                if (!child.Is("w:tr")) continue;
                grid.push_back({&child, {}});
                cells(cells, child);
            }
        };
        rows(rows, table);
        return grid;
    }

    std::string OldRow(const XmlNode& row, const std::string& cells) override {
        const XmlNode* shape = row.Child("w:trPr");
        return "<w:tr>" + (shape ? Source(*shape) : std::string()) + cells + "</w:tr>";
    }

    std::string OldCell(const XmlNode& cell, const std::string& content, const std::string& fill, bool refilled) override {
        const XmlNode* shape = cell.Child("w:tcPr");
        std::string kept = shape ? Source(*shape) : std::string();
        if (refilled) {
            const std::string shade = fill.empty() ? "" : "<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"" + fill + "\"/>";
            kept = "<w:tcPr>" + (shape ? Changed(*shape, {"w:shd"}, shade, {"w:noWrap", "w:tcMar", "w:textDirection", "w:tcFitText", "w:vAlign", "w:hideMark", "w:headers", "w:cellIns", "w:cellDel", "w:cellMerge", "w:tcPrChange"}) : shade) + "</w:tcPr>";
        }
        return "<w:tc>" + kept + content + "</w:tc>";
    }

    // The properties without some of them, and with new ones before those that must come later.
    std::string Changed(const XmlNode& shape, std::initializer_list<std::string_view> without, std::string added, std::initializer_list<std::string_view> later) const {
        std::string out;
        for (const XmlNode& each : shape.children) {
            if (!each.IsElement() || std::ranges::find(without, each.name) != without.end()) continue;
            if (std::ranges::find(later, each.name) != later.end()) out += std::exchange(added, {});
            out += Source(each);
        }
        return out + added;
    }

    std::string LikeOld(const Paragraph& paragraph, const std::string& words) {
        const XmlNode& old = *paragraph.like;
        const XmlNode* shape = old.Child("w:pPr");
        const std::string align = !paragraph.turned ? "" : "<w:jc w:val=\"" + (paragraph.align.empty() ? "left" : paragraph.align == "justify" ? "both" : paragraph.align) + "\"/>";
        const auto later = {std::string_view("w:textDirection"), std::string_view("w:textAlignment"), std::string_view("w:textboxTightWrap"), std::string_view("w:outlineLvl"), std::string_view("w:divId"), std::string_view("w:cnfStyle"),
                            std::string_view("w:rPr"), std::string_view("w:sectPr"), std::string_view("w:pPrChange")};
        std::string kept = shape ? Source(*shape) : std::string(), open = "<w:p", before, after;
        if (paragraph.copy) kept = shape ? Changed(*shape, {"w:sectPr", "w:pageBreakBefore", "w:framePr", "w:pPrChange", paragraph.turned ? "w:jc" : ""}, align, later) : align;
        else if (paragraph.turned) kept = shape ? Changed(*shape, {"w:jc"}, align, later) : align;
        if ((paragraph.copy || paragraph.turned) && !kept.empty()) kept = "<w:pPr>" + kept + "</w:pPr>";
        if (!paragraph.copy) {
            for (const auto& [name, value] : old.attributes) open += " " + name + "=\"" + EscapeXml(value) + "\"";
            const auto collect = [&](const auto& self, const XmlNode& in) -> void { // Where links and tables of contents lead, and what comments are about.
                for (const XmlNode& each : in.children) {
                    if (each.Is("w:bookmarkStart") || each.Is("w:commentRangeStart")) before += Source(each);
                    else if (each.Is("w:bookmarkEnd") || each.Is("w:commentRangeEnd")) after += Source(each);
                    else if (each.Is("w:commentReference")) after += "<w:r>" + Source(each) + "</w:r>";
                    else if (!each.Is("w:pPr") && !each.Is("w:drawing") && !each.Is("w:pict") && !each.Is("mc:AlternateContent") && !each.Is("w:object")) self(self, each);
                }
            };
            collect(collect, old);
        }
        return open + ">" + kept + before + words + after + "</w:p>";
    }

    // --- New

    std::string WriteParagraph(const Paragraph& paragraph, const std::string& words) override {
        if (paragraph.like) {
            afterCode_ = paragraph.kind == Kind::Code;
            return LikeOld(paragraph, words);
        }
        std::string shape, late;
        const auto style = [&](const std::string& name) { shape += "<w:pStyle w:val=\"" + StyleId(name) + "\"/>"; };
        switch (paragraph.kind) {
        case Kind::Heading: style("heading " + std::to_string(paragraph.level)); break;
        case Kind::Quote: style("Quote"); break;
        case Kind::Code: style("Code"); break;
        case Kind::Note: style("footnote text"); break;
        case Kind::Rule: shape += "<w:pBdr><w:bottom w:val=\"single\" w:sz=\"6\" w:space=\"1\" w:color=\"D0D7DE\"/></w:pBdr>"; break;
        case Kind::Item:
            style("List Paragraph");
            shape += "<w:numPr><w:ilvl w:val=\"" + std::to_string(paragraph.level) + "\"/><w:numId w:val=\"" + std::to_string(paragraph.list) + "\"/></w:numPr>";
            break;
        case Kind::ItemMore:
            style("List Paragraph");
            late = "<w:ind w:left=\"" + std::to_string((paragraph.level + 1) * kTwipsPerInch / 2) + "\"/>";
            break;
        case Kind::Body:
            if (!bodyStyle.empty()) shape += "<w:pStyle w:val=\"" + EscapeXml(bodyStyle) + "\"/>";
            break;
        }
        if (!paragraph.align.empty()) late += "<w:jc w:val=\"" + (paragraph.align == "justify" ? "both" : paragraph.align) + "\"/>";
        shape += late;
        // Two blocks of code in a row would read as one.
        const bool isCode = paragraph.kind == Kind::Code, apart = std::exchange(afterCode_, isCode) && isCode;
        return std::string(apart ? "<w:p/>" : "") + "<w:p>" + (shape.empty() ? "" : "<w:pPr>" + shape + "</w:pPr>") + words + "</w:p>";
    }

    std::string WriteWords(const Look& look, std::string_view words) override {
        std::string shape;
        if (inLink_) shape += "<w:rStyle w:val=\"" + StyleId("Hyperlink") + "\"/>";
        else if (look.code) shape += "<w:rStyle w:val=\"" + StyleId("HTML Code") + "\"/>";
        if (!look.font.empty() && !look.code) {
            const std::string font = EscapeXml(look.font);
            shape += "<w:rFonts w:ascii=\"" + font + "\" w:hAnsi=\"" + font + "\" w:eastAsia=\"" + font + "\" w:cs=\"" + font + "\"/>";
        }
        if (look.bold) shape += "<w:b/>";
        if (look.italic) shape += "<w:i/>";
        if (look.strike) shape += "<w:strike/>";
        if (!look.color.empty()) shape += "<w:color w:val=\"" + look.color + "\"/>";
        if (look.size) shape += "<w:sz w:val=\"" + std::to_string(look.size) + "\"/><w:szCs w:val=\"" + std::to_string(look.size) + "\"/>";
        if (look.underline) shape += "<w:u w:val=\"single\"/>";
        if (!look.background.empty()) shape += "<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"" + look.background + "\"/>";
        if (look.sub || look.sup) shape += std::string("<w:vertAlign w:val=\"") + (look.sup ? "superscript" : "subscript") + "\"/>";
        std::string out = "<w:r>" + (shape.empty() ? "" : "<w:rPr>" + shape + "</w:rPr>");
        while (!words.empty()) {
            const std::size_t end = std::min(words.find_first_of("\n\t"), words.size());
            if (end) out += "<w:t xml:space=\"preserve\">" + EscapeXml(words.substr(0, end)) + "</w:t>";
            if (end < words.size()) out += words[end] == '\n' ? "<w:br/>" : "<w:tab/>";
            words.remove_prefix(std::min(end + 1, words.size()));
        }
        return out + "</w:r>";
    }

    std::string WriteLink(const std::string& address, const std::string& words) override {
        constexpr std::size_t kLongestAnchor = 40;
        if (address.starts_with('#')) return "<w:hyperlink w:anchor=\"" + EscapeXml(std::string_view(address).substr(1, kLongestAnchor)) + "\">" + words + "</w:hyperlink>";
        return "<w:hyperlink xmlns:r=\"" + std::string(kRelSpace) + "\" r:id=\"" + Relate("hyperlink", address, true) + "\">" + words + "</w:hyperlink>";
    }

    std::string WritePicture(const Picture& picture, Size size, std::string_view description) override {
        const std::string& extension = picture.extension;
        if (extension != "png" && extension != "jpg" && extension != "gif" && extension != "bmp") return {};
        std::string& id = known_[picture.bytes];
        if (id.empty()) {
            std::string file;
            for (int i = 1; file.empty() || Find(entries_, FolderOf(main_) + file); ++i) file = "media/mdp" + std::to_string(i) + "." + extension;
            entries_.push_back({FolderOf(main_) + file, picture.bytes, true});
            pictures_.insert(extension);
            id = Relate("image", file, false);
        }
        constexpr int kFirstDrawing = 500000; // Above those a document has.
        const std::string number = std::to_string(kFirstDrawing + ++drawings_), size2 = "cx=\"" + std::to_string(static_cast<long long>(size.width) * kEmuPerPixel) + "\" cy=\"" + std::to_string(static_cast<long long>(size.height) * kEmuPerPixel) + "\"/>";
        const std::string name = "id=\"" + number + "\" name=\"Picture " + number + "\" descr=\"" + EscapeXml(description) + "\"/>";
        return "<w:r><w:drawing><wp:inline xmlns:wp=\"http://schemas.openxmlformats.org/drawingml/2006/wordprocessingDrawing\" distT=\"0\" distB=\"0\" distL=\"0\" distR=\"0\"><wp:extent " + size2 +
               "<wp:docPr " + name + "<a:graphic xmlns:a=\"http://schemas.openxmlformats.org/drawingml/2006/main\"><a:graphicData uri=\"http://schemas.openxmlformats.org/drawingml/2006/picture\">"
               "<pic:pic xmlns:pic=\"http://schemas.openxmlformats.org/drawingml/2006/picture\"><pic:nvPicPr><pic:cNvPr " + name + "<pic:cNvPicPr/></pic:nvPicPr><pic:blipFill><a:blip xmlns:r=\"" + kRelSpace + "\" r:embed=\"" + id +
               "\"/><a:stretch><a:fillRect/></a:stretch></pic:blipFill><pic:spPr><a:xfrm><a:off x=\"0\" y=\"0\"/><a:ext " + size2 +
               "</a:xfrm><a:prstGeom prst=\"rect\"><a:avLst/></a:prstGeom></pic:spPr></pic:pic></a:graphicData></a:graphic></wp:inline></w:drawing></w:r>";
    }

    std::string WriteNote(const Node& note) override {
        const std::string id = std::to_string(++lastNote_), mark = "<w:r><w:rPr><w:rStyle w:val=\"" + StyleId("footnote reference") + "\"/></w:rPr>";
        const std::string number = mark + "<w:footnoteRef/></w:r><w:r><w:t xml:space=\"preserve\"> </w:t></w:r>";
        std::string text = NoteBlocks(note);
        constexpr std::string_view kEnd = "</w:pPr>";
        if (text.starts_with("<w:p><w:pPr>")) text.insert(text.find(kEnd) + kEnd.size(), number);
        else text = "<w:p>" + number + "</w:p>" + text;
        notes_ += "<w:footnote w:id=\"" + id + "\">" + text + "</w:footnote>";
        return mark + "<w:footnoteReference w:id=\"" + id + "\"/></w:r>";
    }

    int BeginList(bool ordered, int start, int level) override {
        if (Follows()) return 0; // The old paragraphs bring their numbers.
        const int id = ++lastList_;
        lists_ += "<w:num w:numId=\"" + std::to_string(id) + "\"><w:abstractNumId w:val=\"" + std::to_string(lastAbstract_ + (ordered ? 1 : 2)) + "\"/>";
        if (ordered) lists_ += "<w:lvlOverride w:ilvl=\"" + std::to_string(level) + "\"><w:startOverride w:val=\"" + std::to_string(start) + "\"/></w:lvlOverride>";
        lists_ += "</w:num>";
        return id;
    }
    std::string EndList(int, int, bool, int, const std::vector<std::string>& items) override {
        std::string out;
        for (const std::string& item : items) out += item;
        return out;
    }

    std::string WriteTable(const std::vector<std::vector<Cell>>& rows, std::size_t columns) override {
        constexpr int kTableWidth = 9026; // Twips: the text of an A4 page with usual margins.
        const int width = kTableWidth / static_cast<int>(std::max<std::size_t>(columns, 1));
        const bool head = std::ranges::any_of(rows[0], &Cell::head);
        std::string out = "<w:tbl><w:tblPr><w:tblW w:w=\"5000\" w:type=\"pct\"/><w:tblBorders>";
        for (const char* edge : {"top", "left", "bottom", "right", "insideH", "insideV"}) out += std::string("<w:") + edge + " w:val=\"single\" w:sz=\"4\" w:space=\"0\" w:color=\"D0D7DE\"/>";
        out += std::string("</w:tblBorders><w:tblCellMar><w:left w:w=\"108\" w:type=\"dxa\"/><w:right w:w=\"108\" w:type=\"dxa\"/></w:tblCellMar><w:tblLook w:val=\"") + (head ? "0420" : "0400") + "\" w:firstRow=\"" + (head ? "1" : "0") +
               "\" w:lastRow=\"0\" w:firstColumn=\"0\" w:lastColumn=\"0\" w:noHBand=\"0\" w:noVBand=\"1\"/></w:tblPr><w:tblGrid>";
        for (std::size_t i = 0; i < columns; ++i) out += "<w:gridCol w:w=\"" + std::to_string(width) + "\"/>";
        out += "</w:tblGrid>";
        struct Open {
            int left = 0, columns = 1;
            std::string fill;
        };
        std::map<std::size_t, Open> open; // Cells that reach down, by column.
        const auto cell = [&](int span, const char* merge, const std::string& content, const std::string& fill) {
            out += "<w:tc><w:tcPr><w:tcW w:w=\"" + std::to_string(width * span) + "\" w:type=\"dxa\"/>" + (span > 1 ? "<w:gridSpan w:val=\"" + std::to_string(span) + "\"/>" : "") + merge + (fill.empty() ? "" : "<w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"" + fill + "\"/>") + "</w:tcPr>" + content + "</w:tc>";
        };
        for (std::size_t i = 0; i < rows.size(); ++i) {
            out += i == 0 && head ? "<w:tr><w:trPr><w:tblHeader/></w:trPr>" : "<w:tr>";
            std::size_t column = 0;
            const auto covered = [&] {
                for (auto down = open.find(column); down != open.end() && down->second.left > 0; down = open.find(column)) {
                    --down->second.left;
                    cell(down->second.columns, "<w:vMerge/>", "<w:p/>", down->second.fill);
                    column += static_cast<std::size_t>(down->second.columns);
                }
            };
            for (const Cell& each : rows[i]) {
                covered();
                if (each.rows > 1) open[column] = {each.rows - 1, each.columns, each.fill};
                cell(each.columns, each.rows > 1 ? "<w:vMerge w:val=\"restart\"/>" : "", each.content, each.fill);
                column += static_cast<std::size_t>(each.columns);
            }
            covered();
            for (; column < columns; ++column) cell(1, "", "<w:p/>", {});
            out += "</w:tr>";
        }
        afterCode_ = false;
        return out + "</w:tbl><w:p/>"; // Or two tables in a row would join, and a cell must not end with one.
    }

private:
    std::string StyleId(std::string_view name) {
        const auto known = named_.find(Lower(name));
        if (known != named_.end()) return EscapeXml(known->second);
        const auto style = std::ranges::find(kStyles, name, &StyleText::name);
        std::string id = style->id;
        while (!ids_.insert(id).second) id += "Mdp";
        named_.emplace(Lower(name), id);
        styles_ += std::string("<w:style w:type=\"") + style->type + "\" w:styleId=\"" + id + "\"><w:name w:val=\"" + std::string(style->name) + "\"/>" + std::string(style->rest) + "</w:style>";
        return id;
    }

    std::string Relate(const std::string& type, const std::string& target, bool external) {
        std::string id;
        do id = "rIdMdp" + std::to_string(++lastRelation_);
        while (relations_.contains(id));
        added_ += "<Relationship Id=\"" + id + "\" Type=\"" + kRelSpace + "/" + type + "\" Target=\"" + EscapeXml(target) + "\"" + (external ? " TargetMode=\"External\"" : "") + "/>";
        return id;
    }

    // Where a part of the package is. It is made if there is none.
    std::size_t Part(const std::string& type, const std::string& name, const std::string& root) {
        const std::string there = PartOf(relations_, type);
        for (std::size_t i = 0; i < entries_.size(); ++i) {
            if (entries_[i].name == there) return i;
        }
        std::string file = name + ".xml";
        for (int i = 2; Find(entries_, FolderOf(main_) + file); ++i) file = name + std::to_string(i) + ".xml";
        std::string text = std::string(kHead) + "<" + root + " xmlns:w=\"" + kWordSpace + "\">";
        if (type == "footnotes") {
            text += "<w:footnote w:type=\"separator\" w:id=\"-1\"><w:p><w:r><w:separator/></w:r></w:p></w:footnote><w:footnote w:type=\"continuationSeparator\" w:id=\"0\"><w:p><w:r><w:continuationSeparator/></w:r></w:p></w:footnote>";
        }
        entries_.push_back({FolderOf(main_) + file, text + "</" + root + ">"});
        Relate(type, file, false);
        types_ += "<Override PartName=\"/" + FolderOf(main_) + file + "\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml." + type + "+xml\"/>";
        return entries_.size() - 1;
    }

    static std::string Abstract(int id, bool ordered) {
        std::string out = "<w:abstractNum w:abstractNumId=\"" + std::to_string(id) + "\"><w:multiLevelType w:val=\"hybridMultilevel\"/>";
        constexpr const char* kFormats[] = {"decimal", "lowerLetter", "lowerRoman"};
        constexpr const char* kBullets[] = {"\xE2\x80\xA2", "\xE2\x97\xA6", "\xE2\x96\xAA"};
        for (std::size_t level = 0; level < kLevels; ++level) {
            const std::string text = ordered ? "%" + std::to_string(level + 1) + "." : kBullets[level % 3];
            out += "<w:lvl w:ilvl=\"" + std::to_string(level) + "\"><w:start w:val=\"1\"/><w:numFmt w:val=\"" + (ordered ? kFormats[level % 3] : "bullet") + "\"/><w:lvlText w:val=\"" + text +
                   "\"/><w:lvlJc w:val=\"left\"/><w:pPr><w:ind w:left=\"" + std::to_string((level + 1) * kTwipsPerInch / 2) + "\" w:hanging=\"360\"/></w:pPr></w:lvl>";
        }
        return out + "</w:abstractNum>";
    }

    Entries& entries_;
    std::string main_;
    Relations relations_;
    std::set<std::string> ids_;
    std::map<std::string, std::string> named_;
    std::map<std::string, std::string> known_; // Pictures added already, by their bytes.
    std::set<std::string> pictures_;
    std::string styles_, lists_, notes_, added_, types_;
    int lastList_ = 0, lastAbstract_ = 0, lastNote_ = 0, lastRelation_ = 0, drawings_ = 0;
    bool afterCode_ = false;
};

} // namespace

std::optional<RichDocument> ReadDocx(std::string_view file) {
    const auto entries = ReadZip(file);
    if (!entries) return std::nullopt;
    Reader reader(*entries);
    if (!reader.Open()) return std::nullopt;
    reader.Read({}); // First to see which size and font most of it has.
    return reader.Read(reader.Most());
}

std::string WriteDocx(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, Report& report, Carried& carried) {
    auto entries = ReadZip(old);
    if (!entries) return {};
    Writer writer(*entries, report);
    writer.Follow(document);
    writer.bodyStyle = document.bodyStyle;
    const std::string* found = Find(*entries, writer.Main());
    if (!found) return {};
    const std::string part = *found;
    const auto xml = ParseXml(part);
    const XmlNode* body = xml ? RootOf(*xml)->Child("w:body") : nullptr;
    if (!body || part[part.find('>', body->begin) - 1] == '/') return {}; // <w:body/> has no room for text.
    const std::size_t begin = document.units.empty() ? part.find('>', body->begin) + 1 : document.units.front().begin;
    const std::size_t end = document.units.empty() ? begin : document.units.back().end; // Page setup and the like come after.
    writer.Open(part, *body);
    const std::string text = Assemble(part, document, steps, writer);
    carried = std::move(writer.carried);
    writer.Finish();
    *Find(*entries, writer.Main()) = part.substr(0, begin) + text + part.substr(end);
    return WriteZip(*entries);
}

std::string EmptyDocx(const std::string& font) {
    const std::string name = EscapeXml(font);
    const auto type = [](const char* part, const char* kind) { return std::string("<Override PartName=\"/word/") + part + ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.wordprocessingml." + kind + "+xml\"/>"; };
    const auto relation = [](const char* id, const char* kind, const char* target) { return std::string("<Relationship Id=\"") + id + "\" Type=\"" + kRelSpace + "/" + kind + "\" Target=\"" + target + "\"/>"; };
    const std::string space = std::string(" xmlns:w=\"") + kWordSpace + "\"", relations = std::string(kHead) + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">";
    return WriteZip({
        {"[Content_Types].xml", std::string(kHead) + "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
            "<Default Extension=\"xml\" ContentType=\"application/xml\"/>" + type("document", "document.main") + type("styles", "styles") + type("settings", "settings") + "</Types>"},
        {"_rels/.rels", relations + relation("rId1", "officeDocument", "word/document.xml") + "</Relationships>"},
        {"word/document.xml", std::string(kHead) + "<w:document" + space + "><w:body><w:sectPr><w:pgSz w:w=\"11906\" w:h=\"16838\"/><w:pgMar w:top=\"1440\" w:right=\"1440\" w:bottom=\"1440\" w:left=\"1440\" w:header=\"708\" w:footer=\"708\" w:gutter=\"0\"/></w:sectPr></w:body></w:document>"},
        {"word/_rels/document.xml.rels", relations + relation("rId1", "styles", "styles.xml") + relation("rId2", "settings", "settings.xml") + "</Relationships>"},
        {"word/styles.xml", std::string(kHead) + "<w:styles" + space + "><w:docDefaults><w:rPrDefault><w:rPr><w:rFonts w:ascii=\"" + name + "\" w:hAnsi=\"" + name + "\" w:eastAsia=\"" + name + "\" w:cs=\"" + name +
            "\"/><w:sz w:val=\"22\"/><w:szCs w:val=\"22\"/></w:rPr></w:rPrDefault><w:pPrDefault><w:pPr><w:spacing w:after=\"160\" w:line=\"264\" w:lineRule=\"auto\"/></w:pPr></w:pPrDefault></w:docDefaults>"
            "<w:style w:type=\"paragraph\" w:default=\"1\" w:styleId=\"Normal\"><w:name w:val=\"Normal\"/><w:qFormat/></w:style></w:styles>"},
        {"word/settings.xml", std::string(kHead) + "<w:settings" + space + "><w:compat><w:compatSetting w:name=\"compatibilityMode\" w:uri=\"http://schemas.microsoft.com/office/word\" w:val=\"15\"/></w:compat></w:settings>"},
    });
}

} // namespace mdpp::convert
