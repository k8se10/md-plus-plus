#include "formats.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>

#include "../markdown/gfm.h"
#include "../markup/xml.h"
#include "mdp_to_markdown.h"
#include "office.h"

namespace mdpp::convert {
namespace {

constexpr char kAssets[] = "mdp-asset";

std::string_view ImageType(std::string_view path) {
    const std::string extension = Lower(path.substr(std::min(path.rfind('.'), path.size() - 1) + 1));
    if (extension == "svg") return "image/svg+xml";
    if (extension == "jpg" || extension == "jpeg") return "image/jpeg";
    if (extension == "png" || extension == "gif" || extension == "webp" || extension == "avif") {
        return extension == "png" ? "image/png" : extension == "gif" ? "image/gif" : extension == "webp" ? "image/webp" : "image/avif";
    }
    return {};
}

// Packed files travel inside HTML; the other formats can only name them.
void ResolveAssets(Node& node, const std::vector<mdp::Attachment>& assets, bool embed, Report& report) {
    std::erase_if(node.attributes, [](const auto& each) { return each.first == "data-mdp"; }); // Only the renderer needs it.
    for (auto& [key, value] : node.attributes) {
        const std::string prefix = std::string(kAssets) + "/";
        if ((key != "src" && key != "href") || !value.starts_with(prefix)) continue;
        value.erase(0, prefix.size());
        const auto asset = std::ranges::find(assets, value, &mdp::Attachment::path);
        const std::string_view type = ImageType(value);
        if (embed && key == "src" && asset != assets.end() && !type.empty()) value = "data:" + std::string(type) + ";base64," + mdp::Base64(asset->bytes);
        else report.Add("files packed in the document are named but not included");
    }
    for (Node& child : node.children) ResolveAssets(child, assets, embed, report);
}

// Pictures inside the source become packed files of the document.
void PackPictures(Node& node, std::vector<mdp::Attachment>& files) {
    if (const std::string_view source = node.Attribute("src"); node.Is("img") && source.starts_with("data:image/")) {
        static constexpr std::pair<std::string_view, const char*> kTypes[] = {{"png", "png"}, {"jpeg", "jpg"}, {"jpg", "jpg"}, {"gif", "gif"}, {"webp", "webp"}, {"avif", "avif"}, {"svg+xml", "svg"}};
        const std::size_t comma = source.substr(0, 200).find(',');
        const std::string_view kind = source.substr(11, comma == std::string_view::npos ? 0 : comma - 11);
        const auto type = std::ranges::find(kTypes, kind.substr(0, kind.find(';')), &std::pair<std::string_view, const char*>::first);
        if (type != std::end(kTypes) && kind.ends_with(";base64")) {
            std::string bytes = mdp::FromBase64(source.substr(comma + 1));
            auto same = std::ranges::find(files, bytes, &mdp::Attachment::bytes);
            if (same == files.end()) same = files.insert(files.end(), {"images/picture-" + std::to_string(files.size() + 1) + "." + type->second, std::move(bytes)});
            std::ranges::find(node.attributes, "src", &std::pair<std::string, std::string>::first)->second = "mdp:" + same->path;
        }
    }
    for (Node& child : node.children) PackPictures(child, files);
}

constexpr std::pair<const char*, const char*> kAlerts[] = {
    {"NOTE", "Note"}, {"TIP", "Tip"}, {"IMPORTANT", "Important"}, {"WARNING", "Warning"}, {"CAUTION", "Caution"}};

// "> [!NOTE]" is ordinary text to the parser. Marks the quote as an alert and,
// for formats without alerts, gives it a visible title.
void FindAlerts(Node& node, bool title) {
    if (node.Is("blockquote")) {
        const auto first = std::ranges::find_if(node.children, [](const Node& child) { return child.Is("p"); });
        if (first != node.children.end() && !first->children.empty() && first->children[0].tag.empty()) {
            std::string& text = first->children[0].text;
            for (const auto& [kind, name] : kAlerts) {
                const std::string mark = std::string("[!") + kind + "]";
                if (!text.starts_with(mark)) continue;
                text = Trim(std::string_view(text).substr(mark.size()));
                if (title) {
                    Node strong = Node::Element("strong"), paragraph = Node::Element("p");
                    strong.children.push_back(Node::Text(name));
                    paragraph.children.push_back(std::move(strong));
                    node.children.insert(first, std::move(paragraph));
                } else {
                    node.Set("alert", kind);
                }
                break;
            }
        }
    }
    for (Node& child : node.children) FindAlerts(child, title);
}

} // namespace

void ReportCode(const Node& pre, Report& report) {
    const auto named = [](const Node& node) { return !node.Attribute("lang").empty() || node.Attribute("class").find("language-") != std::string_view::npos; };
    if (named(pre) || std::ranges::any_of(pre.children, named)) report.Add("the languages of code blocks were left out");
}

void ReportAddress(std::string_view address, bool picture, Report& report) {
    const std::size_t colon = address.find(':');
    const bool whole = address.starts_with("//") || (colon != std::string_view::npos && colon < address.find_first_of("/?#"));
    if (whole || address.empty() || address.starts_with('#')) return;
    report.Add(picture ? "pictures beside the document need a full web address (https://...) to show on another site"
                       : "links to files beside the document need a full web address (https://...) to work on another site");
}

namespace {

// Things that only HTML has. MDP shows them as they are.
bool UsesFullHtml(std::string_view html) {
    const std::string lower = Lower(html);
    static constexpr std::string_view kTags[] = {"<style", "<script", "<form", "<svg", "<canvas", "<video", "<audio", "<iframe", "<button", "<input", "<select", "<textarea", "<dialog", "<math"};
    return std::ranges::any_of(kTags, [&](std::string_view tag) { return lower.find(tag) != std::string::npos; });
}

// One HTML block: a blank line would end it, and Markdown would read the rest.
std::string WriteXml(const Node& node) {
    if (node.tag.empty()) {
        std::string out;
        for (const Node& child : node.children) out += WriteXml(child);
        return out.empty() ? EscapeXml(node.text) : out;
    }
    const auto isName = [](std::string_view name) {
        return !name.empty() && isalpha(static_cast<unsigned char>(name[0])) && std::ranges::all_of(name, [](char c) { return isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_'; });
    };
    std::string inner;
    for (const Node& child : node.children) inner += WriteXml(child);
    if (!isName(node.tag)) return inner;
    std::string out = "<" + node.tag;
    std::vector<std::string> written;
    for (const auto& [key, value] : node.attributes) {
        if (!isName(key) || std::ranges::find(written, key) != written.end()) continue; // XML allows each only once.
        written.push_back(key);
        out += " " + key + "=\"" + EscapeXml(value) + "\"";
    }
    return inner.empty() ? out + "/>" : out + ">" + inner + "</" + node.tag + ">";
}

// Most of a document in one font is said once, on lines of their own.
std::string AroundWithFont(const std::string& text, const std::string& font) {
    if (text.empty() || font.empty() || font == kPageFont) return text;
    Report none;
    Node span = Node::Element("span", {Node::Text("x")});
    span.Set("style", "font-family:" + font + ";");
    const std::string mark = WriteMdp(Node::Element("body", {span}), none);
    const std::size_t end = mark.find("-->");
    return mark.starts_with("<!--mdp") && end != std::string::npos ? mark.substr(0, end + 3) + "\n\n" + text + "\n<!--/mdp-->\n" : text;
}

// One HTML block: a blank line would end it, and Markdown would read the rest.
Converted KeepHtml(std::string_view html) {
    Converted out{"<div>\n", {}};
    bool verbatim = false; // Inside pre or textarea, where an empty line shows.
    for (const std::string& line : Lines(html)) {
        const std::string lower = Lower(line);
        if (Trim(lower).starts_with("<!doctype")) continue;
        if (!Trim(line).empty()) out.text += line + "\n";
        else if (verbatim) out.text += "&#32;\n";
        for (const std::string_view tag : {"pre", "textarea"}) {
            const std::size_t open = lower.rfind("<" + std::string(tag)), close = lower.rfind("</" + std::string(tag));
            if (open != std::string::npos || close != std::string::npos) verbatim = close == std::string::npos || (open != std::string::npos && open > close);
        }
    }
    out.text += "</div>\n";
    return out;
}

} // namespace

namespace {
std::optional<RichDocument> ReadPacked(std::string_view file, Format format) { return format == Format::Docx ? ReadDocx(file) : ReadOdt(file); }
} // namespace

Converted ToMdp(std::string_view source, Format from) {
    if (from == Format::Html && UsesFullHtml(source)) return KeepHtml(source);
    if (source.starts_with("\xEF\xBB\xBF")) source.remove_prefix(3);
    Report report;
    Node document;
    std::string font; // Stated once around the text.
    switch (from) {
    case Format::Html: document = ParseHtml(source); break;
    case Format::BBCode: document = ReadBBCode(source); break;
    case Format::Textile: document = ReadTextile(source); break;
    case Format::MediaWiki: document = ReadMediaWiki(source); break;
    case Format::ReStructuredText: document = ReadReStructuredText(source); break;
    case Format::PlainText: document = ReadPlainText(source); break;
    case Format::Rtf: document = ReadRtf(source, report, font); break;
    case Format::Xml: document = ReadXml(source); break;
    case Format::Docx:
    case Format::Odt: {
        auto rich = ReadPacked(source, from);
        if (!rich) return {};
        document = std::move(rich->body);
        font = rich->usual.font;
        for (const Loss& loss : rich->losses) report.Add(loss.what);
        for (const std::string& part : rich->aside) report.Add(part);
        break;
    }
    }
    std::vector<mdp::Attachment> files;
    PackPictures(document, files);
    std::string text = AroundWithFont(WriteMdp(document, report), font);
    if (!files.empty()) text += "\n" + mdp::WriteDataBlock(files);
    return {std::move(text), report.Take()};
}

namespace {

// The document as a tree. font: what it says once for all of its text.
Node ReadMdp(std::string_view mdp, bool embed, Report& report, std::string* font = nullptr) {
    MdpOptions options;
    options.assetFolder = kAssets;
    options.styles = StyleMode::AsHtml;
    const MdpResult result = ConvertMdp(mdp, options);
    Node document = ParseHtml(markdown::RenderUnsafeHtml(result.markdown));
    for (const std::string& warning : result.warnings) report.Add(warning);
    if (UsesFullHtml(result.markdown)) report.Add("styles, scripts, forms and other parts that need full HTML were left out");
    ResolveAssets(document, result.assets, embed, report);
    std::erase_if(document.children, [](const Node& child) { return child.tag.empty() && Trim(child.text).empty(); });
    if (font && !document.children.empty() && document.children[0].Is("div")) {
        const Node& around = document.children[0];
        const std::string_view style = around.Attribute("style");
        const bool alone = std::ranges::all_of(document.children, [&](const Node& each) { return &each == &around || each.Is("section"); });
        if (alone && around.attributes.size() == 1 && style.starts_with("font-family:") && style.find(';') + 1 == style.size()) {
            *font = StyleValue(around, "font-family");
            std::erase_if(*font, [](char c) { return c == '\'' || c == '"'; });
            std::vector<Node> inner = std::move(document.children[0].children);
            document.children.erase(document.children.begin());
            document.children.insert(document.children.begin(), std::make_move_iterator(inner.begin()), std::make_move_iterator(inner.end()));
        }
    }
    return document;
}

// Its blocks, ready for a writer of packed files.
std::vector<Node> BlocksOf(std::string_view mdp, Report& report, std::string& font) {
    Node document = ReadMdp(mdp, true, report, &font);
    LiftFootnotes(document);
    FindAlerts(document, true);
    std::erase_if(document.children, [](const Node& child) { return child.tag.empty() && Trim(child.text).empty(); });
    return std::move(document.children);
}

std::string WritePacked(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, Format format, Report& report, Carried& carried) {
    return format == Format::Docx ? WriteDocx(old, document, steps, report, carried) : WriteOdt(old, document, steps, report, carried);
}

std::vector<std::string> KeysOf(const std::vector<Node>& blocks) {
    std::vector<std::string> keys;
    for (const Node& block : blocks) keys.push_back(WriteHtml(block));
    return keys;
}

// A style around several blocks as one around each, since each may have its own place in the file.
std::vector<Node> OneByOne(std::vector<Node> blocks) {
    std::vector<Node> out;
    for (Node& block : blocks) {
        const auto blank = [](const Node& child) { return child.tag.empty() && Trim(child.text).empty(); };
        const bool plain = block.Is("div") && std::ranges::all_of(block.attributes, [](const auto& each) { return each.first == "align" || each.first == "style"; });
        if (!plain || !std::ranges::all_of(block.children, [&](const Node& child) { return blank(child) || IsBlock(child.tag); })) {
            out.push_back(std::move(block));
            continue;
        }
        for (Node& child : OneByOne(std::move(block.children))) {
            if (blank(child)) continue;
            Node one = Node::Element("div", {std::move(child)});
            one.attributes = block.attributes;
            out.push_back(std::move(one));
        }
    }
    return out;
}

// What a block is, whatever stands around it.
std::string KindOf(const Node& block) {
    const Node* node = &block;
    while (node->Is("div") || node->Is("span")) {
        const Node* only = nullptr;
        std::size_t count = 0;
        for (const Node& child : node->children) {
            if (child.tag.empty() && Trim(child.text).empty()) continue;
            only = &child;
            ++count;
        }
        if (count != 1 || only->tag.empty()) break;
        node = only;
    }
    return node->Is("ul") || node->Is("ol") ? "list" : node->tag;
}

} // namespace

Converted SaveInto(std::string_view file, std::string_view mdp, Format packed) {
    const auto old = ReadPacked(file, packed);
    if (!old) return {};
    Report report, unused;
    std::string oldFont(kPageFont), newFont(kPageFont);
    const std::vector<Node> before = OneByOne(BlocksOf(ToMdp(file, packed).text, unused, oldFont)), after = OneByOne(BlocksOf(mdp, report, newFont));
    const std::vector<std::string> oldKeys = KeysOf(before), newKeys = KeysOf(after);

    const auto& units = old->units;
    std::vector<std::size_t> firsts; // The first block of each unit.
    std::size_t count = 0;
    for (const Unit& unit : units) firsts.push_back(std::exchange(count, count + unit.blocks));
    // Only if each block is known to come from one place can the others be left alone.
    const bool aligned = count == before.size() && oldFont == newFont;
    using Place = std::optional<std::size_t>;
    std::vector<Place> kept(after.size()), like(after.size()); // The unit that this new block begins, or takes the place of.
    std::vector<bool> inside(after.size()), copies(after.size()); // Blocks to pass over, because their unit is kept; those that only look like their unit.
    std::vector<bool> stays(units.size()), replaced(units.size()), gone(units.size()); // gone: taken out, with nothing new in its place.
    if (aligned) {
        std::vector<Place> now(before.size());
        const auto same = Match(oldKeys, newKeys, [&](std::size_t i, std::size_t j) { return oldKeys[i] == newKeys[j]; });
        for (std::size_t j = 0; j < same.size(); ++j) {
            if (same[j]) now[*same[j]] = j;
        }
        for (std::size_t unit = 0; unit < units.size(); ++unit) {
            bool whole = units[unit].blocks > 0 && now[firsts[unit]];
            for (std::size_t i = 1; whole && i < units[unit].blocks; ++i) whole = now[firsts[unit] + i] == *now[firsts[unit]] + i;
            if (!whole) continue;
            kept[*now[firsts[unit]]] = unit;
            stays[unit] = true;
            for (std::size_t i = 1; i < units[unit].blocks; ++i) inside[*now[firsts[unit]] + i] = true;
        }
        // Between two units that stay: which new block took the place of which old one?
        for (std::size_t unit = 0, block = 0; unit < units.size() || block < after.size();) {
            std::vector<std::size_t> lost, fresh;
            for (; unit < units.size() && !stays[unit]; ++unit) lost.push_back(unit);
            for (; block < after.size() && !kept[block]; ++block) {
                if (!inside[block]) fresh.push_back(block);
            }
            std::vector<std::string> oldTexts, newTexts;
            for (const std::size_t each : lost) oldTexts.push_back(units[each].blocks == 1 ? oldKeys[firsts[each]] : std::string());
            for (const std::size_t each : fresh) newTexts.push_back(newKeys[each]);
            const auto pairs = Match(oldTexts, newTexts, [&](std::size_t i, std::size_t j) { return units[lost[i]].blocks == 1 && KindOf(before[firsts[lost[i]]]) == KindOf(after[fresh[j]]); });
            bool all = true;
            for (std::size_t j = 0; j < pairs.size(); ++j) {
                if (pairs[j]) like[fresh[j]] = lost[*pairs[j]], replaced[lost[*pairs[j]]] = true;
                else all = false;
            }
            for (const std::size_t each : lost) gone[each] = all && !replaced[each];
            if (unit < units.size()) ++unit;
            if (block < after.size()) ++block;
        }
        // A new paragraph looks like the one before it, as in any word processor.
        for (std::size_t i = 1; i < after.size(); ++i) {
            const Place beside = kept[i - 1] ? kept[i - 1] : like[i - 1];
            if (kept[i] || inside[i] || like[i] || !beside || units[*beside].blocks != 1) continue;
            if (KindOf(after[i]) != "p" || KindOf(before[firsts[*beside]]) != "p") continue;
            like[i] = beside;
            copies[i] = true;
        }
    }
    const auto stepsOf = [&](const std::vector<bool>& carry) {
        std::vector<Step> steps;
        std::size_t next = 0; // The first old unit not dealt with yet.
        for (std::size_t i = 0; i < after.size(); ++i) {
            if (inside[i]) continue;
            Step step;
            if (kept[i]) {
                step.kept = kept[i];
                step.gap = kept[i];
                next = *kept[i] + 1;
            } else {
                step.block = &after[i];
                if (like[i] && carry[i]) {
                    step.like = like[i];
                    step.was = &before[firsts[*like[i]]];
                    step.copy = copies[i];
                }
                // It stands for the old block that is gone, with the empty lines before that.
                if (like[i] && !copies[i]) {
                    step.gap = like[i];
                    next = *like[i] + 1;
                } else if (aligned && next < units.size() && !stays[next] && !replaced[next]) {
                    step.gap = next++;
                }
            }
            steps.push_back(step);
        }
        return steps;
    };
    RichDocument document = *old;
    if (newFont != oldFont) document.usual.font = newFont;
    struct Attempt {
        std::string file;
        std::vector<Step> steps;
        Report report;
        Carried carried;
        std::vector<std::string> keys; // Of what a reader finds in it.
    };
    const auto attempt = [&](const std::vector<bool>& carry) {
        Attempt out;
        out.steps = stepsOf(carry);
        out.file = WritePacked(file, document, out.steps, packed, out.report, out.carried);
        if (!out.file.empty() && !ReadPacked(out.file, packed)) out.file.clear(); // Never hand out what cannot be read again.
        return out;
    };
    const auto read = [&](Attempt& made) {
        Report ignored;
        std::string font(kPageFont);
        if (!made.file.empty()) made.keys = KeysOf(OneByOne(BlocksOf(ToMdp(made.file, packed).text, ignored, font)));
    };
    // An old shape may say more than is seen here, such as a style with bold words. So what
    // has been written is read again, and taken over only where it says what was meant.
    std::vector<bool> carry(after.size());
    for (std::size_t i = 0; i < after.size(); ++i) carry[i] = like[i].has_value();
    Attempt best = attempt(carry);
    if (std::ranges::find(carry, true) != carry.end()) {
        read(best);
        if (best.keys != newKeys) {
            Attempt plain = attempt(std::vector<bool>(after.size()));
            read(plain);
            if (best.keys != plain.keys) {
                const bool counted = best.keys.size() == after.size() && plain.keys.size() == after.size();
                for (std::size_t i = 0; i < after.size(); ++i) carry[i] = carry[i] && counted && (best.keys[i] == newKeys[i] || best.keys[i] == plain.keys[i]);
                best = attempt(carry);
                read(best);
                const bool good = best.keys.size() == after.size() && counted;
                bool right = good;
                for (std::size_t i = 0; right && i < after.size(); ++i) right = best.keys[i] == newKeys[i] || best.keys[i] == plain.keys[i];
                if (!right) best = std::move(plain);
            }
        }
    }

    const auto within = [](const auto& ranges, std::size_t at) { return std::ranges::any_of(ranges, [&](const auto& range) { return at >= range.first && at < range.second; }); };
    std::vector<std::pair<std::size_t, std::size_t>> untouched, removed;
    for (const Step& step : best.steps) {
        if (step.kept) untouched.emplace_back(units[*step.kept].begin, units[*step.kept].end);
        if (step.gap && *step.gap > 0) untouched.emplace_back(units[*step.gap - 1].end, units[*step.gap].begin);
    }
    for (std::size_t unit = 0; unit < units.size(); ++unit) {
        if (gone[unit]) removed.emplace_back(units[unit].begin, units[unit].end);
    }
    for (const Loss& loss : old->losses) {
        const std::size_t at = loss.at;
        if (units.empty() || at < units.front().begin || at >= units.back().end) continue;
        if (within(untouched, at) || within(best.carried.kept, at)) continue;
        if (loss.shape && (within(best.carried.shaped, at) || within(removed, at))) continue; // The shape of what was taken out went with it.
        report.Add(loss.what);
    }
    for (const std::string& what : best.report.Take()) report.Add(what);
    return {std::move(best.file), report.Take()};
}

bool CanRead(std::string_view file, Format packed) { return ReadPacked(file, packed).has_value(); }

Converted FromMdp(std::string_view mdp, Format to) {
    Report report;
    if (IsPacked(to)) {
        std::string font(kPageFont);
        const std::vector<Node> blocks = BlocksOf(mdp, report, font);
        const std::string empty = to == Format::Docx ? EmptyDocx(font) : EmptyOdt(font);
        std::vector<Step> steps;
        for (const Node& block : blocks) steps.push_back({{}, {}, &block});
        Carried none;
        std::string file = WritePacked(empty, *ReadPacked(empty, to), steps, to, report, none);
        return {std::move(file), report.Take()};
    }
    std::string font(kPageFont);
    Node document = ReadMdp(mdp, to == Format::Html || to == Format::Xml, report, to == Format::Rtf ? &font : nullptr);
    FindAlerts(document, to != Format::ReStructuredText);
    std::string text;
    switch (to) {
    case Format::Html:
        text = "<!doctype html>\n<html>\n<head><meta charset=\"utf-8\"></head>\n" + WriteHtml(document) + "\n</html>\n";
        break;
    case Format::BBCode: text = WriteBBCode(document, report); break;
    case Format::Textile: text = WriteTextile(document, report); break;
    case Format::MediaWiki: text = WriteMediaWiki(document, report); break;
    case Format::ReStructuredText: text = WriteReStructuredText(document, report); break;
    case Format::PlainText: text = WritePlainText(document, report); break;
    case Format::Rtf: text = WriteRtf(document, report, font); break;
    case Format::Xml:
        text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<document xmlns=\"" + std::string(kXmlDocument) + "\">\n" + WriteXml(document) + "\n</document>\n";
        break;
    case Format::Docx:
    case Format::Odt: break; // Above.
    }
    return {std::move(text), report.Take()};
}

} // namespace mdpp::convert
