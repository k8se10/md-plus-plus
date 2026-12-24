#include "rich_text.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <iterator>
#include <utility>

#include "../mdp/data_block.h"
#include "formats.h"

namespace mdpp::convert {
namespace {

bool IsBlank(const Node& node) { return node.tag.empty() && Trim(node.text).empty(); }

struct Named {
    const char* name;
    const char* hex;
};
constexpr Named kColors[] = {{"black", "000000"}, {"white", "ffffff"}, {"red", "ff0000"}, {"green", "008000"}, {"blue", "0000ff"}, {"yellow", "ffff00"}, {"orange", "ffa500"},
    {"purple", "800080"}, {"gray", "808080"}, {"grey", "808080"}, {"teal", "008080"}, {"navy", "000080"}, {"maroon", "800000"}, {"pink", "ffc0cb"}, {"brown", "a52a2a"},
    {"cyan", "00ffff"}, {"aqua", "00ffff"}, {"magenta", "ff00ff"}, {"fuchsia", "ff00ff"}, {"lime", "00ff00"}, {"silver", "c0c0c0"}, {"olive", "808000"}, {"gold", "ffd700"},
    {"crimson", "dc143c"}, {"coral", "ff7f50"}, {"salmon", "fa8072"}, {"indigo", "4b0082"}, {"violet", "ee82ee"}, {"turquoise", "40e0d0"}, {"tomato", "ff6347"},
    {"darkred", "8b0000"}, {"darkgreen", "006400"}, {"darkblue", "00008b"}, {"lightgray", "d3d3d3"}, {"lightgrey", "d3d3d3"}, {"lightblue", "add8e6"},
    {"lightgreen", "90ee90"}, {"lightyellow", "ffffe0"}};

} // namespace

bool IsTypewriter(std::string_view font) {
    const std::string name = Lower(font);
    return std::ranges::any_of(std::initializer_list<const char*>{"courier", "consolas", "mono", "cascadia code", "menlo", "monaco", "lucida console", "fira code", "source code", "fixedsys", "terminal"},
                               [&](const char* each) { return name.find(each) != std::string::npos; }) && name.find("monotype") == std::string::npos;
}

std::string HexColor(std::string_view css) {
    const std::string name = Lower(Trim(css));
    if (const auto known = std::ranges::find(kColors, name, &Named::name); known != std::end(kColors)) return known->hex;
    if (!name.starts_with('#') || name.find_first_not_of("0123456789abcdef", 1) != std::string::npos) return {};
    if (name.size() == 7) return name.substr(1);
    if (name.size() == 4) return {name[1], name[1], name[2], name[2], name[3], name[3]};
    return {};
}

// The colour of ordinary text in many documents: a soft black.
bool IsInk(std::string_view color) {
    if (color.size() != 6) return false;
    constexpr int kDarkest = 0x50, kGrey = 0x10; // No part above the first, nor further from the others than the second.
    int least = 255, most = 0;
    for (std::size_t i = 0; i < color.size(); i += 2) {
        const int part = static_cast<int>(std::strtol(std::string(color.substr(i, 2)).c_str(), nullptr, 16));
        least = std::min(least, part), most = std::max(most, part);
    }
    return most <= kDarkest && most - least <= kGrey;
}

void Tally::Add(const Look& look, std::size_t letters, bool inCell) {
    colors_[look.color] += letters;
    (inCell ? cellSizes_ : sizes_)[look.size] += letters;
    fonts_[look.font] += letters;
}

Usual Tally::Most() const {
    const auto most = [](const auto& counts) { return std::ranges::max_element(counts, {}, [](const auto& each) { return each.second; }); };
    if (fonts_.empty()) return {};
    const auto& sizes = sizes_.empty() ? cellSizes_ : sizes_;
    const int size = most(sizes)->first;
    const std::string& color = most(colors_)->first;
    return {size, cellSizes_.empty() ? size : most(cellSizes_)->first, most(fonts_)->first, IsInk(color) ? color : std::string()};
}

std::vector<Node> Words(std::vector<Run> runs, const Usual& usual) {
    const bool allTypewriter = IsTypewriter(usual.font);
    for (Run& run : runs) {
        Look& look = run.look;
        if (allTypewriter) look.code = false;
        if (look.code) { // Usually a little smaller than the words around it, which says nothing.
            look.font.clear();
            if (look.size < usual.size && look.size * 3 >= usual.size * 2) look.size = 0;
        }
        if (look.size == usual.size) look.size = 0;
        if (look.font == usual.font) look.font.clear();
        if (look.color == usual.color) look.color.clear();
        if (!run.link.empty()) look.underline = false, look.color.clear(); // A link looks like one anyway.
    }
    // A space or line break between two words of one look belongs to them; elsewhere its look shows nothing.
    for (std::size_t i = 0; i < runs.size(); ++i) {
        if (!IsBlank(runs[i].content) && !runs[i].content.Is("br")) continue;
        const bool inside = i > 0 && i + 1 < runs.size() && runs[i - 1].look == runs[i + 1].look && runs[i - 1].link == runs[i + 1].link;
        runs[i].look = inside ? runs[i - 1].look : Look{};
        if (inside) runs[i].link = runs[i - 1].link;
    }
    std::vector<Node> out;
    for (std::size_t i = 0; i < runs.size();) {
        std::size_t linkEnd = i + 1;
        while (linkEnd < runs.size() && !runs[i].link.empty() && runs[linkEnd].link == runs[i].link) ++linkEnd;
        std::vector<Node> group;
        for (std::size_t j = i; j < linkEnd;) {
            const Look look = runs[j].look;
            std::vector<Node> same;
            for (; j < linkEnd && runs[j].look == look; ++j) {
                Node& next = runs[j].content;
                if (next.tag.empty() && !same.empty() && same.back().tag.empty()) same.back().text += next.text;
                else same.push_back(std::move(next));
            }
            const auto wrap = [&](bool on, const char* tag) {
                if (!on) return;
                Node node = Node::Element(tag, std::move(same));
                same.clear();
                same.push_back(std::move(node));
            };
            wrap(look.code, "code");
            wrap(look.bold, "b");
            wrap(look.italic, "i");
            wrap(look.underline, "u");
            wrap(look.strike, "s");
            wrap(look.sub, "sub");
            wrap(look.sup, "sup");
            std::string style;
            if (look.size) style += "font-size:" + std::to_string(std::max(1L, std::lround(look.size * 2 / 3.0))) + "px;";
            if (!look.color.empty() && look.color != "000000") style += "color:#" + look.color + ";";
            if (!look.background.empty()) style += "background-color:#" + look.background + ";";
            if (!look.font.empty()) style += "font-family:" + look.font + ";";
            wrap(!style.empty(), "span");
            if (!style.empty()) same.back().Set("style", style);
            std::ranges::move(same, std::back_inserter(group));
        }
        if (!runs[i].link.empty()) {
            Node link = Node::Element("a", std::move(group));
            link.Set("href", runs[i].link);
            out.push_back(std::move(link));
        } else {
            std::ranges::move(group, std::back_inserter(out));
        }
        i = linkEnd;
    }
    return out;
}

// --- Flow --------------------------------------------------------------------

void Flow::Cover(std::size_t blocks, std::size_t begin, std::size_t end) {
    if (!units.empty() && (joined_ || begin < units.back().end)) {
        units.back().blocks += blocks;
        units.back().end = std::max(units.back().end, end);
    } else {
        units.push_back({begin, end, blocks});
    }
    joined_ = std::exchange(join_, false);
}

void Flow::Extend() {
    if (!open_) openBegin_ = begin_;
    open_ = true;
    openEnd_ = end_;
}

std::vector<Node> Flow::Build(std::vector<Entry>& items) {
    std::vector<Node> lists;
    std::size_t at = 0;
    const auto build = [&](const auto& self, int level) -> Node {
        const Entry& first = items[at];
        const bool ordered = first.ordered;
        const int list = first.list;
        Node node = Node::Element(ordered ? "ol" : "ul");
        if (ordered && first.number != 1) node.Set("start", std::to_string(first.number));
        while (at < items.size() && items[at].level >= level) {
            if (items[at].level > level && !node.children.empty()) {
                Node inner = self(self, items[at].level);
                node.children.back().children.push_back(std::move(inner));
                continue;
            }
            if (items[at].ordered != ordered || (ordered && items[at].list != list)) break;
            node.children.push_back(Node::Element("li", std::move(items[at].blocks)));
            ++at;
        }
        return node;
    };
    while (at < items.size()) lists.push_back(build(build, items[at].level));
    return lists;
}

void Flow::Close() {
    if (!std::exchange(open_, false)) return;
    std::vector<Node> made;
    if (!items_.empty()) made = Build(items_);
    if (!quote_.empty()) made.push_back(Node::Element("blockquote", std::move(quote_)));
    if (code_) made.push_back(Node::Element("pre", {Node::Text(std::move(*code_))}));
    items_.clear();
    quote_.clear();
    code_.reset();
    Cover(made.size(), openBegin_, openEnd_);
    std::ranges::move(made, std::back_inserter(blocks_));
}

void Flow::Add(Node block) {
    Close();
    blocks_.push_back(std::move(block));
    Cover(1, begin_, end_);
}

void Flow::Item(int level, bool ordered, int number, int list, std::vector<Node> words) {
    if (items_.empty()) Close();
    Extend();
    items_.push_back({level, ordered, number, list, {}});
    items_.back().blocks.push_back(Node::Element("p", std::move(words)));
}

bool Flow::Continue(Node paragraph) {
    if (items_.empty()) return false;
    Extend();
    items_.back().blocks.push_back(std::move(paragraph));
    return true;
}

void Flow::Quote(Node paragraph) {
    if (quote_.empty()) Close();
    Extend();
    quote_.push_back(std::move(paragraph));
}

void Flow::Code(const std::string& lines) {
    if (!code_) Close();
    Extend();
    if (code_) *code_ += "\n" + lines;
    else code_ = lines;
}

std::vector<Node> Flow::Finish() {
    Close();
    return std::move(blocks_);
}

// --- Reading -----------------------------------------------------------------

void RichReader::Begin(const Usual& usual, Flow& flow) {
    usual_ = usual;
    flow_ = &flow;
    noteCount_ = 0;
    losses_.clear();
    notes_.clear();
    bodies_.clear();
}

RichDocument RichReader::End(Flow& flow) {
    RichDocument out;
    out.body.children = flow.Finish();
    out.units = std::move(flow.units);
    std::ranges::move(notes_, std::back_inserter(out.body.children));
    notes_.clear();
    out.losses = std::move(losses_);
    out.usual = usual_;
    if (const auto most = std::ranges::max_element(bodies_, {}, [](const auto& each) { return each.second; }); most != bodies_.end()) out.bodyStyle = most->first;
    out.standard = looks_[out.bodyStyle];
    return out;
}

void RichReader::BeginParagraph(const Look& look, const std::string& kind, std::string style) {
    paragraph_ = look;
    code_ = kind == "code";
    named_ = kind == "heading" || kind == "quote" || code_ || inNote_;
    looks_[style] = look;
    style_ = std::move(style);
    runs_.clear();
    beside_.clear();
}

void RichReader::EndParagraph(const Shape& shape) {
    std::vector<Run> runs = std::exchange(runs_, {});
    const bool empty = std::ranges::all_of(runs, [](const Run& run) { return IsBlank(run.content) || run.content.Is("br"); });
    std::string plain;
    for (const Run& run : runs) plain += run.content.Is("br") ? "\n" : PlainText(run.content);
    // Lines in a typewriter font are code too, unless the whole document is in one.
    const bool allCode = code_ || (!empty && shape.kind.empty() && !shape.inList && !IsTypewriter(usual_.font) && std::ranges::all_of(runs, [](const Run& run) {
        return run.content.Is("br") || (run.content.tag.empty() && (run.look.code || Trim(run.content.text).empty()));
    }));
    if (allCode) {
        flow_->Code(plain);
    } else if (empty) {
        if (shape.ruled) flow_->Add(Node::Element("hr"));
        else flow_->Blank();
    } else {
        Node block = Node::Element(shape.kind == "heading" ? "h" + std::to_string(shape.level) : "p");
        if (shape.inList) {
            runs_ = std::move(runs);
            TakeCheckbox(block.children);
            runs = std::exchange(runs_, {});
        }
        std::ranges::move(Words(std::move(runs), Here()), std::back_inserter(block.children));
        if (shape.inList) {
            flow_->Item(shape.depth, shape.ordered, shape.number, shape.list, std::move(block.children));
        } else if (shape.kind != "item" || !flow_->Continue(block)) {
            if (!shape.align.empty()) {
                if (shape.kind == "heading") block = Node::Element("div", {std::move(block)});
                block.Set("align", shape.align);
            }
            if (shape.kind == "quote") {
                flow_->Quote(std::move(block));
            } else {
                if (shape.kind.empty() && !inNote_) ++bodies_[style_];
                flow_->Add(std::move(block));
            }
        }
    }
    for (Node& each : std::exchange(beside_, {})) flow_->Add(std::move(each));
}

// An open or ticked box at the start of an item.
void RichReader::TakeCheckbox(std::vector<Node>& into) {
    if (runs_.empty() || !runs_[0].content.tag.empty()) return;
    constexpr std::size_t kBox = 3; // Bytes.
    std::string& text = runs_[0].content.text;
    const bool open = text.starts_with("\xE2\x98\x90"), done = text.starts_with("\xE2\x98\x92") || text.starts_with("\xE2\x98\x91");
    if (!open && !done) return;
    text.erase(0, kBox);
    for (Run& run : runs_) { // The mark brings a space of its own.
        if (!run.content.tag.empty()) break;
        run.content.text.erase(0, std::min(run.content.text.find_first_not_of(' '), run.content.text.size()));
        if (!run.content.text.empty()) break;
    }
    Node box = Node::Element("input");
    box.Set("type", "checkbox");
    if (done) box.Set("checked", "checked");
    into.push_back(std::move(box));
}

void RichReader::Put(const Look& look, Node content, const std::string& link) {
    if (content.tag.empty() && content.text.empty()) return;
    Run run{look, std::move(content), link};
    Look& own = run.look;
    if (run.content.tag.empty() && !named_) tally_.Add(look, run.content.text.size(), inCell_);
    if (named_) { // Only what differs from the style, which MDP says with a mark of its own.
        own.bold = own.bold && !paragraph_.bold;
        own.italic = own.italic && !paragraph_.italic;
        own.underline = own.underline && !paragraph_.underline;
        if (own.size == paragraph_.size) own.size = Here().size;
        if (own.font == paragraph_.font) own.font = usual_.font;
        if (own.color == paragraph_.color) own.color.clear();
        if (own.background == paragraph_.background) own.background.clear();
        if (code_) own = {};
    }
    if (inHead_) own.bold = false;
    runs_.push_back(std::move(run));
}

void RichReader::PutPlain(Node content, const std::string& link) {
    Look plain;
    plain.size = Here().size;
    plain.font = usual_.font;
    runs_.push_back({plain, std::move(content), link});
}

void RichReader::PutPicture(const std::string& path, const std::string* bytes, int width, const std::string& description, const std::string& link) {
    static constexpr std::pair<std::string_view, const char*> kTypes[] = {{"png", "png"}, {"jpg", "jpeg"}, {"jpeg", "jpeg"}, {"gif", "gif"}, {"svg", "svg+xml"}, {"webp", "webp"}};
    std::string source = path;
    if (bytes) {
        const auto type = std::ranges::find(kTypes, Lower(std::string_view(path).substr(path.rfind('.') + 1)), &std::pair<std::string_view, const char*>::first);
        if (type == std::end(kTypes)) {
            Lose("pictures in a format that only some programs read");
            PutPlain(Node::Text("(a picture that could not be brought over)"), link);
            return;
        }
        source = std::string("data:image/") + type->second + ";base64," + mdp::Base64(*bytes);
    }
    Node image = Node::Element("img");
    image.Set("src", source).Set("alt", description);
    if (width > 0) image.Set("width", std::to_string(width));
    PutPlain(std::move(image), link);
}

Node RichReader::Cell(bool head, std::vector<Node> blocks, int columns, const std::string& fill) {
    Node cell = Node::Element(head ? "th" : "td", std::move(blocks));
    if (columns > 1) cell.Set("colspan", std::to_string(columns));
    if (cell.children.size() == 1 && cell.children[0].Is("p")) {
        Node paragraph = std::move(cell.children[0]);
        if (!paragraph.Attribute("align").empty()) cell.Set("align", std::string(paragraph.Attribute("align")));
        cell.children = std::move(paragraph.children);
    }
    if (!fill.empty() && fill != "ffffff") { // White is the page.
        if (Trim(PlainText(cell)).empty()) Lose("colours of empty table cells");
        else cell.Set("style", "background-color:#" + fill);
    }
    return cell;
}

void RichReader::AddTable(std::vector<Node> rows) {
    if (std::ranges::all_of(rows, [](const Node& row) { return row.children.empty(); })) return;
    // A table that Markdown cannot say becomes HTML, where a footnote's mark means nothing.
    const bool simple = std::ranges::all_of(rows, [](const Node& row) {
        return std::ranges::all_of(row.children, [](const Node& cell) {
            return cell.Attribute("colspan").empty() && cell.Attribute("rowspan").empty() && std::ranges::none_of(cell.children, [](const Node& child) { return IsBlock(child.tag); });
        });
    });
    const auto settle = [&](const auto& self, Node& node) -> void {
        if (node.Is("fnref")) {
            const auto note = std::ranges::find(notes_, node.Attribute("name"), [](const Node& each) { return each.Attribute("name"); });
            Node words = Node::Text(note == notes_.end() ? "" : " (" + std::string(Trim(PlainText(*note))) + ")");
            if (note != notes_.end()) notes_.erase(note);
            node = std::move(words);
            Lose("footnotes in tables with merged cells, which became words");
        }
        for (Node& child : node.children) self(self, child);
    };
    if (!simple) {
        for (Node& row : rows) settle(settle, row);
    }
    flow_->Add(Node::Element("table", std::move(rows)));
}

// --- Pictures ----------------------------------------------------------------

std::optional<Picture> PictureOf(const Node& image) {
    const std::string_view source = image.Attribute("src");
    static constexpr std::pair<std::string_view, const char*> kTypes[] = {{"png", "png"}, {"jpeg", "jpg"}, {"gif", "gif"}, {"bmp", "bmp"}, {"svg+xml", "svg"}, {"webp", "webp"}, {"avif", "avif"}};
    constexpr std::string_view kStart = "data:image/";
    if (!source.starts_with(kStart)) return std::nullopt;
    const std::size_t end = source.find(";base64,");
    if (end == std::string_view::npos || end < kStart.size()) return std::nullopt;
    const auto type = std::ranges::find(kTypes, source.substr(kStart.size(), end - kStart.size()), &std::pair<std::string_view, const char*>::first);
    if (type == std::end(kTypes)) return std::nullopt;
    Picture picture{mdp::FromBase64(source.substr(end + 8)), type->second};
    const std::string& bytes = picture.bytes;
    const auto byte = [&](std::size_t at) { return at < bytes.size() ? static_cast<int>(static_cast<unsigned char>(bytes[at])) : 0; };
    const auto two = [&](std::size_t at) { return byte(at) << 8 | byte(at + 1); };
    if (picture.extension == "png") {
        picture.width = two(18);
        picture.height = two(22);
    } else if (picture.extension == "gif") {
        picture.width = byte(6) | byte(7) << 8;
        picture.height = byte(8) | byte(9) << 8;
    } else if (picture.extension == "jpg") {
        for (std::size_t at = 2; at + 9 < bytes.size() && byte(at) == 0xFF;) {
            const int marker = byte(at + 1);
            if (marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC) {
                picture.height = two(at + 5);
                picture.width = two(at + 7);
                break;
            }
            at += 2 + static_cast<std::size_t>(two(at + 2));
        }
    }
    return picture;
}

Size ShownSize(const Picture& picture, const Node& image, int widest) {
    const auto given = [&](const char* key) { return std::clamp(std::atoi(std::string(image.Attribute(key)).c_str()), 0, 5000); };
    const bool percent = image.Attribute("width").ends_with('%');
    constexpr int kUnknown = 300;
    const double own = picture.width && picture.height ? static_cast<double>(picture.height) / picture.width : 0.75;
    double width = percent ? widest * given("width") / 100.0 : given("width"), height = percent ? 0 : given("height");
    if (width <= 0 && height > 0) width = height / own;
    if (width <= 0) width = picture.width ? picture.width : kUnknown;
    if (height <= 0) height = width * own;
    if (width > widest) height *= widest / width, width = widest;
    return {std::max(1, static_cast<int>(std::lround(width))), std::max(1, static_cast<int>(std::lround(height)))};
}

// --- Writing -----------------------------------------------------------------

Look RichWriter::With(const Node& node, Look look) {
    const std::string& tag = node.tag;
    if (tag == "b" || tag == "strong" || tag == "th" || tag == "dt" || tag == "summary") look.bold = true;
    else if (tag == "i" || tag == "em" || tag == "cite" || tag == "dfn" || tag == "var") look.italic = true;
    else if (tag == "u" || tag == "ins") look.underline = true;
    else if (tag == "s" || tag == "del" || tag == "strike") look.strike = true;
    else if (tag == "sub") look.sub = true, look.sup = false;
    else if (tag == "sup") look.sup = true, look.sub = false;
    else if (tag == "code" || tag == "kbd" || tag == "samp" || tag == "tt") look.code = true;
    else if (tag == "mark") look.background = "ffff00";
    if (const std::string color = HexColor(StyleValue(node, "color")); !color.empty()) look.color = color;
    if (const std::string color = HexColor(StyleValue(node, "background-color")); !color.empty()) look.background = color;
    if (const double size = std::strtod(StyleValue(node, "font-size").c_str(), nullptr); size > 0) look.size = static_cast<int>(std::lround(std::min(size, 800.0) * 1.5));
    std::string font = StyleValue(node, "font-family");
    std::erase_if(font, [](char c) { return c == '\'' || c == '"'; });
    if (font = Trim(std::string_view(font).substr(0, font.find(','))); !font.empty()) look.font = font;
    return look;
}

std::string RichWriter::Inline(const Node& node, const Look& look) {
    const std::string& tag = node.tag;
    if (tag.empty()) {
        std::string words;
        for (const char c : node.text) { // A line break in the source is a space.
            const bool space = c == ' ' || c == '\n' || c == '\t' || c == '\r';
            if (!space) words += c;
            else if (!words.ends_with(' ')) words += ' ';
        }
        return words.empty() ? words : Say(look, words);
    }
    if (tag == "br") return Say(look, "\n");
    if (tag == "input") {
        const bool checked = std::ranges::any_of(node.attributes, [](const auto& each) { return each.first == "checked"; });
        return Say(look, checked ? "\xE2\x98\x92" : "\xE2\x98\x90");
    }
    if (Muted() && (tag == "fnref" || tag == "img" || tag == "a")) return Stamp(look) + WriteHtml(node);
    if (tag == "fnref") return WriteNote(node);
    if (tag == "img") {
        const std::string_view description = node.Attribute("alt");
        if (const auto picture = PictureOf(node)) {
            constexpr int kWidest = 600; // Pixels; the text of a usual page.
            const std::string written = WritePicture(*picture, ShownSize(*picture, node, kWidest), description);
            if (!written.empty()) return written;
            Tell("pictures in a format that this kind of file does not hold (." + picture->extension + ") were replaced by their descriptions");
        } else {
            Tell("pictures that are not packed in the document were replaced by their descriptions");
        }
        const std::string words(description.empty() ? "picture" : description);
        const std::string_view source = node.Attribute("src");
        return source.starts_with("http") && !inLink_ ? WriteLink(std::string(source), Say(look, words)) : Say(look, words);
    }
    const Look own = With(node, look);
    const std::string address = tag == "a" && !inLink_ ? SafeUrl(node.Attribute("href")) : std::string();
    if (!address.empty()) inLink_ = true;
    std::string out;
    for (const Node& child : node.children) out += Inline(child, own);
    if (address.empty()) return out;
    inLink_ = false;
    return out.empty() ? out : WriteLink(address, out);
}

std::string RichWriter::Blocks(const std::vector<Node>& nodes) {
    std::string out, words;
    const Paragraph outer = now_;
    const Look outerLook = look_;
    const auto shape = [&] {
        Paragraph shape = now_;
        if (depth_ >= 0 && now_.kind != Kind::Heading) {
            shape.kind = first_ ? Kind::Item : Kind::ItemMore;
            shape.level = depth_;
        }
        first_ = false;
        return shape;
    };
    const auto flush = [&] {
        if (!words.empty()) out += Emit(shape(), words);
        words.clear();
    };
    const auto look = [&] {
        Look full = base;
        const Look& over = look_;
        if (now_.kind == Kind::Heading) full = {};
        full.bold = full.bold || over.bold;
        full.italic = full.italic || over.italic;
        full.underline = full.underline || over.underline;
        full.strike = full.strike || over.strike;
        full.code = over.code;
        if (over.size) full.size = over.size;
        if (!over.color.empty()) full.color = over.color;
        if (!over.background.empty()) full.background = over.background;
        if (!over.font.empty()) full.font = over.font;
        return full;
    };
    for (const Node& node : nodes) {
        const std::string& tag = node.tag;
        if (!IsBlock(tag)) {
            const bool holds = std::ranges::any_of(node.children, [](const Node& child) { return IsBlock(child.tag); });
            if (holds && tag != "fnref") { // A style around whole paragraphs.
                flush();
                look_ = With(node, look_);
                out += Blocks(node.children);
                look_ = outerLook;
            } else if (!words.empty() || !IsBlank(node)) {
                if (words.empty() && node.tag.empty()) words += Inline(Node::Text(std::string(node.text.substr(node.text.find_first_not_of(" \n\r\t")))), look());
                else words += Inline(node, look());
            }
            continue;
        }
        flush();
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
            now_.kind = Kind::Heading;
            now_.level = tag[1] - '0';
            for (const Node& child : node.children) words += Inline(child, look());
            if (words.empty()) words = Say({}, " ");
            flush();
        } else if (tag == "pre") {
            if (!dry_) ReportCode(node, report_);
            std::string code = PlainText(node);
            while (code.ends_with('\n')) code.pop_back();
            Paragraph paragraph = shape();
            paragraph.kind = Kind::Code;
            Look plain;
            plain.code = true;
            out += Emit(paragraph, Say(plain, code));
        } else if (tag == "hr") {
            Paragraph paragraph;
            paragraph.kind = Kind::Rule;
            out += Emit(paragraph, {});
        } else if (tag == "ul" || tag == "ol") {
            if (outer.kind == Kind::Quote) Tell("lists inside quotes stand outside them");
            out += List(node);
        } else if (tag == "table") {
            out += Table(node);
        } else if (tag == "blockquote") {
            if (depth_ >= 0) Tell("quotes inside lists became ordinary paragraphs");
            now_.kind = Kind::Quote;
            out += Blocks(node.children);
        } else {
            if (tag == "details") Tell("folded sections are shown open");
            std::string align = Lower(tag == "center" ? "center" : node.Attribute("align"));
            if (align.empty()) align = Lower(StyleValue(node, "text-align"));
            if (align == "center" || align == "right" || align == "justify") now_.align = align;
            look_ = With(node, look_);
            out += Blocks(node.children);
        }
        now_ = outer;
        look_ = outerLook;
    }
    flush();
    now_ = outer;
    look_ = outerLook;
    return out;
}

std::string RichWriter::NoteBlocks(const Node& note) {
    const Paragraph paragraph = std::exchange(now_, {Kind::Note, 0, {}, 0});
    const int depth = std::exchange(depth_, -1);
    const bool first = std::exchange(first_, false), link = std::exchange(inLink_, false);
    const Look look = std::exchange(look_, {}), usual = std::exchange(base, {});
    const auto* const plan = std::exchange(plan_, nullptr);
    const std::string out = Blocks(note.children);
    plan_ = plan;
    now_ = paragraph;
    depth_ = depth;
    first_ = first;
    inLink_ = link;
    look_ = look;
    base = usual;
    return out;
}

std::string RichWriter::List(const Node& node) {
    constexpr int kDeepest = 8;
    const bool ordered = node.Is("ol");
    const int start = node.Attribute("start").empty() ? 1 : std::clamp(std::atoi(std::string(node.Attribute("start")).c_str()), 0, 99999999);
    const Paragraph before = now_;
    const int depth = std::exchange(depth_, std::min(depth_ + 1, kDeepest));
    now_.kind = Kind::Body;
    now_.list = dry_ ? 0 : BeginList(ordered, start, depth_);
    std::vector<std::string> items;
    for (const Node& item : node.children) {
        if (IsBlank(item)) continue;
        first_ = true;
        std::string text = item.Is("li") ? Blocks(item.children) : Blocks({item});
        if (first_) text += Emit({Kind::Item, depth_, {}, now_.list}, {}); // An empty one still counts.
        first_ = false;
        items.push_back(std::move(text));
    }
    const std::string out = dry_ ? "x" : EndList(now_.list, depth_, ordered, start, items);
    now_ = before;
    depth_ = depth;
    return out;
}

void RichWriter::Follow(const RichDocument& document) {
    if (document.units.empty()) return;
    const auto other = [](const auto& usual, const auto& standard) { return usual == standard ? std::decay_t<decltype(usual)>{} : usual; };
    base.size = other(document.usual.size, document.standard.size);
    cellSize_ = other(document.usual.cellSize, document.standard.size);
    base.font = other(document.usual.font, document.standard.font);
    base.color = other(document.usual.color, document.standard.color);
}

std::string RichWriter::CellBlocks(const Node& cell, const Look& outer, std::string& fill) {
    now_ = {};
    now_.align = Lower(cell.Attribute("align"));
    if (now_.align == "left") now_.align.clear();
    // The colour behind the whole cell stands at the cell, or at a mark around all that is in it.
    Node inside = cell;
    fill.clear();
    const auto take = [&](Node& from) {
        const std::string color = HexColor(StyleValue(from, "background-color"));
        if (color.empty()) return;
        fill = color;
        std::string style;
        for (const char* key : {"color", "font-size", "font-family"}) {
            if (const std::string value = StyleValue(from, key); !value.empty()) style += std::string(key) + ":" + value + ";";
        }
        std::erase_if(from.attributes, [](const auto& each) { return each.first == "style"; });
        from.Set("style", style);
    };
    take(inside);
    std::erase_if(inside.children, IsBlank);
    if (inside.children.size() == 1 && inside.children[0].Is("span")) take(inside.children[0]);
    else inside.children = cell.children;
    look_ = With(inside, outer);
    const std::string content = Blocks(inside.children);
    return content.empty() ? Emit(now_, {}) : content;
}

std::string RichWriter::Table(const Node& node) {
    if (dry_) {
        complex_ = true;
        return "x";
    }
    std::vector<const Node*> lines;
    std::string caption;
    const auto collect = [&](const auto& self, const Node& in) -> void {
        for (const Node& child : in.children) {
            if (child.Is("tr")) lines.push_back(&child);
            else if (child.Is("caption")) caption += Blocks(child.children);
            else if (child.Is("thead") || child.Is("tbody") || child.Is("tfoot")) self(self, child);
        }
    };
    collect(collect, node);
    if (lines.size() > 1 && IsEmptyHead(*lines[0])) lines.erase(lines.begin()); // Only Markdown needs it.
    constexpr int kWidest = 60; // Columns; Word allows 63.
    std::vector<std::vector<Cell>> rows;
    std::size_t columns = 0;
    const Paragraph before = now_;
    const int depth = std::exchange(depth_, -1);
    const bool first = std::exchange(first_, false);
    const Look outer = look_;
    const int size = std::exchange(base.size, cellSize_);
    for (const Node* line : lines) {
        std::vector<Cell> row;
        std::size_t wide = 0;
        for (const Node& cell : line->children) {
            if (!cell.Is("td") && !cell.Is("th")) continue;
            const auto span = [&](const char* key, int most) { return std::clamp(std::atoi(std::string(cell.Attribute(key)).c_str()), 1, most); };
            if (wide >= kWidest) {
                Tell("tables with more than 60 columns were cut off");
                break;
            }
            std::string fill;
            std::string content = CellBlocks(cell, outer, fill);
            row.push_back({std::move(content), span("colspan", kWidest - static_cast<int>(wide)), span("rowspan", 1000), cell.Is("th"), fill});
            wide += static_cast<std::size_t>(row.back().columns);
        }
        if (row.empty()) continue;
        columns = std::max(columns, wide);
        rows.push_back(std::move(row));
    }
    look_ = outer;
    base.size = size;
    now_ = before;
    depth_ = depth;
    first_ = first;
    return caption + (rows.empty() ? std::string() : WriteTable(rows, columns));
}

std::string Assemble(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, RichWriter& writer) {
    const auto& units = document.units;
    std::string out;
    for (const Step& step : steps) {
        if (step.gap && *step.gap > 0) out += old.substr(units[*step.gap - 1].end, units[*step.gap].begin - units[*step.gap - 1].end);
        if (step.kept) out += old.substr(units[*step.kept].begin, units[*step.kept].end - units[*step.kept].begin);
        if (step.block) out += step.like ? writer.Again(step, units[*step.like]) : writer.Blocks({*step.block});
    }
    return out;
}

// --- Footnotes ---------------------------------------------------------------

void LiftFootnotes(Node& document) {
    std::map<std::string, std::vector<Node>, std::less<>> notes;
    const auto withoutReturn = [](const auto& self, Node& node) -> void {
        std::erase_if(node.children, [](const Node& child) { return child.Is("a") && child.Attribute("class").find("footnote-backref") != std::string_view::npos; });
        for (Node& child : node.children) self(self, child);
    };
    const auto take = [&](const auto& self, Node& node) -> void {
        if (node.Is("li") && node.Attribute("id").starts_with("fn-")) {
            withoutReturn(withoutReturn, node);
            notes.emplace(node.Attribute("id"), std::move(node.children));
            return;
        }
        for (Node& child : node.children) self(self, child);
    };
    std::erase_if(document.children, [&](Node& child) {
        const bool is = child.Is("section") && child.Attribute("class").find("footnotes") != std::string_view::npos;
        if (is) take(take, child);
        return is;
    });
    if (notes.empty()) return;
    const auto place = [&](const auto& self, Node& node) -> void {
        if (node.Is("sup") && node.Attribute("class").find("footnote-ref") != std::string_view::npos && !node.children.empty()) {
            const std::string_view address = node.children[0].Attribute("href");
            const auto found = address.empty() ? notes.end() : notes.find(address.substr(1));
            if (found != notes.end()) {
                Node mark = Node::Element("fnref", found->second);
                node = std::move(mark);
                return;
            }
        }
        for (Node& child : node.children) self(self, child);
    };
    place(place, document);
}

} // namespace mdpp::convert
