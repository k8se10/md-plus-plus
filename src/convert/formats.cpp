#include "formats.h"

#include <algorithm>
#include <utility>

#include "../markdown/gfm.h"
#include "mdp_to_markdown.h"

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

Converted ToMdp(std::string_view source, Format from) {
    if (from == Format::Html && UsesFullHtml(source)) return KeepHtml(source);
    if (source.starts_with("\xEF\xBB\xBF")) source.remove_prefix(3);
    Report report;
    Node document;
    switch (from) {
    case Format::Html: document = ParseHtml(source); break;
    case Format::BBCode: document = ReadBBCode(source); break;
    case Format::Textile: document = ReadTextile(source); break;
    case Format::MediaWiki: document = ReadMediaWiki(source); break;
    case Format::ReStructuredText: document = ReadReStructuredText(source); break;
    case Format::PlainText: document = ReadPlainText(source); break;
    case Format::Rtf: document = ReadRtf(source, report); break;
    }
    std::vector<mdp::Attachment> files;
    PackPictures(document, files);
    std::string text = WriteMdp(document, report);
    if (!files.empty()) text += "\n" + mdp::WriteDataBlock(files);
    return {std::move(text), report.Take()};
}

Converted FromMdp(std::string_view mdp, Format to) {
    MdpOptions options;
    options.assetFolder = kAssets;
    options.styles = StyleMode::AsHtml;
    const MdpResult result = ConvertMdp(mdp, options);
    Node document = ParseHtml(markdown::RenderUnsafeHtml(result.markdown));
    Report report;
    for (const std::string& warning : result.warnings) report.Add(warning);
    if (UsesFullHtml(result.markdown)) report.Add("styles, scripts, forms and other parts that need full HTML were left out");
    ResolveAssets(document, result.assets, to == Format::Html, report);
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
    case Format::Rtf: text = WriteRtf(document, report); break;
    }
    return {std::move(text), report.Take()};
}

} // namespace mdpp::convert
