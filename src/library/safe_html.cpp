// SPDX-License-Identifier: MIT
#include "safe_html.h"

#include <algorithm>
#include <map>
#include <set>
#include <vector>

namespace mdpp::library {
namespace {

using convert::Lower;
using convert::Node;
using Names = std::set<std::string, std::less<>>;

const Names kTags = {"a", "abbr", "b", "blockquote", "br", "caption", "cite", "code", "col", "colgroup", "dd", "del", "details", "dfn", "div", "dl", "dt", "em",
    "figcaption", "figure", "h1", "h2", "h3", "h4", "h5", "h6", "hr", "i", "img", "ins", "kbd", "li", "mark", "ol", "p", "picture", "pre", "q", "rp", "rt", "ruby",
    "s", "samp", "section", "small", "source", "span", "strike", "strong", "sub", "summary", "sup", "table", "tbody", "td", "tfoot", "th", "thead", "time", "tr",
    "tt", "ul", "var"};
const Names kDropped = {"script", "style", "iframe", "object", "embed", "template", "noscript", "svg", "math", "textarea", "select", "title", "form", "button", "audio", "video"};
const Names kFull = {"iframe", "frame", "object", "embed", "svg", "math", "form", "button", "audio", "video", "canvas", "dialog", "fieldset", "meter", "progress", "output", "marquee", "map"};
const Names kAttributes = {"align", "alt", "colspan", "rowspan", "dir", "height", "width", "lang", "open", "start", "title", "valign", "datetime", "reversed", "media",
    "aria-label", "aria-hidden", "data-footnote-ref", "data-footnote-backref", "data-footnotes"};
const Names kStyles = {"color", "background-color", "font-size", "font-family"};
constexpr std::pair<const char*, const char*> kAlerts[] = {
    {"NOTE", "Note"}, {"TIP", "Tip"}, {"IMPORTANT", "Important"}, {"WARNING", "Warning"}, {"CAUTION", "Caution"}};
constexpr std::string_view kId = "user-content-";

// Escapes for text and for attributes in double quotes alike.
void Escape(std::string& out, std::string_view text) {
    for (const char c : text) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else if (c != '\0') out += c;
    }
}

bool SafeValue(std::string_view property, std::string_view value) {
    if (value.empty() || value.size() > 200) return false;
    // A name such as Curlz or Varela is only a name: without a bracket nothing in it can load or compute.
    const bool isName = property == "font-family" && value.find('(') == std::string_view::npos;
    const std::string lower = isName ? std::string() : Lower(value);
    for (const char* bad : {"url", "image", "var", "expression", "attr", "env"}) {
        if (lower.find(bad) != std::string::npos) return false;
    }
    return std::ranges::all_of(value, [](unsigned char c) { return isalnum(c) || c >= 0x80 || std::string_view(" #%.,-+()'\"/_").find(static_cast<char>(c)) != std::string_view::npos; });
}

// The declarations of a style attribute. A browser ignores broken ones; so do we.
std::vector<std::pair<std::string, std::string>> Declarations(std::string_view style) {
    std::vector<std::pair<std::string, std::string>> all;
    while (!style.empty()) {
        const std::size_t end = std::min(style.find(';'), style.size());
        const std::string_view one = convert::Trim(style.substr(0, end));
        style.remove_prefix(std::min(end + 1, style.size()));
        const std::size_t colon = one.find(':');
        if (colon != std::string_view::npos) all.emplace_back(Lower(convert::Trim(one.substr(0, colon))), convert::Trim(one.substr(colon + 1)));
    }
    return all;
}

struct Address {
    std::string scheme, host, path, rest; // rest: from the "?" or "#" on.
    bool hasHost = false;
};

Address Split(std::string_view url) {
    Address out;
    const std::size_t end = std::min(url.find_first_of("?#"), url.size());
    out.rest = url.substr(end);
    url = url.substr(0, end);
    const std::size_t colon = url.find(':');
    if (colon != std::string_view::npos && colon < url.find('/') && colon > 0 && isalpha(static_cast<unsigned char>(url[0])) &&
        std::ranges::all_of(url.substr(0, colon), [](unsigned char c) { return isalnum(c) || c == '+' || c == '-' || c == '.'; })) {
        out.scheme = Lower(url.substr(0, colon));
        url.remove_prefix(colon + 1);
    }
    if (url.starts_with("//")) {
        url.remove_prefix(2);
        const std::size_t slash = std::min(url.find('/'), url.size());
        out.host = Lower(url.substr(0, slash));
        out.hasHost = true;
        url.remove_prefix(slash);
    }
    out.path = url;
    return out;
}

std::string WithoutDots(std::string_view path) {
    std::vector<std::string_view> parts;
    const bool rooted = path.starts_with('/');
    bool folder = false;
    while (!path.empty()) {
        if (path[0] == '/') path.remove_prefix(1);
        const std::size_t slash = std::min(path.find('/'), path.size());
        const std::string_view part = path.substr(0, slash);
        path.remove_prefix(slash);
        folder = part == "." || part == "..";
        if (part == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (part != ".") {
            parts.push_back(part);
        }
    }
    std::string out = rooted ? "/" : "";
    for (std::size_t i = 0; i < parts.size(); ++i) out.append(i ? "/" : "").append(parts[i]);
    return folder && !out.ends_with('/') ? out + "/" : out;
}

bool IsWeb(std::string_view scheme) { return scheme == "http" || scheme == "https"; }

// Spaces and quotes cannot stand in an address as they are.
std::string Encoded(std::string_view text) {
    constexpr char kDigits[] = "0123456789ABCDEF";
    std::string out;
    for (const char c : text) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte > 0x20 && byte < 0x7F && std::string_view("\"<>`").find(c) == std::string_view::npos) out += c;
        else out.append("%").append(1, kDigits[byte >> 4]).append(1, kDigits[byte & 15]);
    }
    return out;
}

std::string Clean(std::string_view address) {
    std::string out;
    for (const char c : address) {
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F) out += c; // Browsers ignore the others.
    }
    return std::string(convert::Trim(out));
}

int HexValue(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

std::string Decoded(std::string_view text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '%' && i + 2 < text.size() && HexValue(text[i + 1]) >= 0 && HexValue(text[i + 2]) >= 0) {
            out += static_cast<char>(HexValue(text[i + 1]) * 16 + HexValue(text[i + 2]));
            i += 2;
        } else {
            out += text[i];
        }
    }
    return out;
}

// GitHub's names for headings. Letters beyond Latin, Greek and Cyrillic keep their case.
std::string Slug(std::string_view heading) {
    std::string out;
    heading = convert::Trim(heading);
    for (std::size_t i = 0; i < heading.size();) {
        const auto lead = static_cast<unsigned char>(heading[i]);
        const std::size_t length = std::min<std::size_t>(lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4, heading.size() - i);
        unsigned code = lead < 0x80 ? lead : lead < 0xE0 ? lead & 0x1Fu : lead < 0xF0 ? lead & 0x0Fu : lead & 0x07u;
        for (std::size_t j = 1; j < length; ++j) code = code << 6 | (static_cast<unsigned char>(heading[i + j]) & 0x3Fu);
        i += length;
        if (code < 0x80) {
            const char c = static_cast<char>(code);
            if (isalnum(static_cast<int>(code)) || c == '_' || c == '-') out += Lower(std::string_view(&c, 1));
            else if (c == ' ') out += '-';
            continue;
        }
        const bool symbol = (code < 0xC0 && code != 0xAA && code != 0xB2 && code != 0xB3 && code != 0xB5 && code != 0xB9 && code != 0xBA && !(code >= 0xBC && code <= 0xBE)) || code == 0xD7 || code == 0xF7 ||
                            (code >= 0x2000 && code < 0x2070 && code != 0x203F && code != 0x2040 && code != 0x2054) || (code >= 0x20A0 && code < 0x20D0) || (code >= 0x2190 && code < 0x2460) ||
                            (code >= 0x249C && code < 0x24EA) || (code >= 0x2500 && code < 0x2776) || (code >= 0x2794 && code < 0x2C00) || (code >= 0x3000 && code < 0x3005) || (code >= 0x3008 && code < 0x3021) || code == 0x30FB ||
                            (code >= 0xFF01 && code < 0xFF10) || (code >= 0xFF1A && code < 0xFF21) || (code >= 0xE000 && code < 0xF900) || (code >= 0x1F000 && code < 0x1FBF0);
        if (symbol) continue;
        if ((code >= 0xC0 && code <= 0xDE) || (code >= 0x391 && code <= 0x3A9) || (code >= 0x410 && code <= 0x42F)) code += 32;
        else if (code >= 0x400 && code <= 0x40F) code += 80;
        else if (((code >= 0x100 && code <= 0x137) || (code >= 0x14A && code <= 0x177) || (code >= 0x460 && code <= 0x481) || (code >= 0x48A && code <= 0x4BF)) && code % 2 == 0 && code != 0x130) ++code;
        else if (((code >= 0x139 && code <= 0x148) || (code >= 0x179 && code <= 0x17E)) && code % 2 == 1) ++code;
        if (code < 0x800) out.append(1, static_cast<char>(0xC0 | code >> 6));
        else if (code < 0x10000) out.append(1, static_cast<char>(0xE0 | code >> 12)).append(1, static_cast<char>(0x80 | (code >> 6 & 0x3F)));
        else out.append(1, static_cast<char>(0xF0 | code >> 18)).append(1, static_cast<char>(0x80 | (code >> 12 & 0x3F))).append(1, static_cast<char>(0x80 | (code >> 6 & 0x3F)));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
    return out;
}

class Writer {
public:
    explicit Writer(const SafeOptions& options) : options_(options), base_(Split(options.baseUrl)) {}

    void Children(const Node& parent) {
        for (const Node& child : parent.children) Write(child);
    }

    SafeHtml out;

private:
    void Attribute(std::string_view name, std::string_view value) {
        out.html.append(" ").append(name).append("=\"");
        Escape(out.html, value);
        out.html += '"';
    }

    bool Elsewhere(const Address& to) const { return to.hasHost && IsWeb(to.scheme.empty() ? "https" : to.scheme) && (to.host != base_.host || to.scheme != base_.scheme); }

    // Empty if it may not be used.
    std::string Url(std::string_view source, bool picture) {
        const std::string clean = Clean(source), folder = std::string(kAssetFolder) + "/";
        if (clean.starts_with(folder)) return options_.asset ? options_.asset(Decoded(std::string_view(clean).substr(folder.size(), clean.find_first_of("?#") - folder.size())), picture) : std::string();
        if (clean.starts_with("\\\\")) return {}; // Edge and Chrome read this as a Windows share.
        const std::string url = ResolveUrl(clean, options_.baseUrl);
        const Address to = Split(url);
        if (!to.scheme.empty() && !IsWeb(to.scheme) && (picture || to.scheme != "mailto")) return {};
        if (picture && Elsewhere(to)) {
            out.webPictures = true;
            return options_.webPictures ? url : std::string();
        }
        return url;
    }

    void Link(const Node& node) {
        const std::string_view href = node.Attribute("href");
        if (href.empty()) return;
        if (href.starts_with('#')) return Attribute("href", "#" + std::string(kId) + Encoded(href.substr(1)));
        const std::string url = Url(href, false);
        if (url.empty()) return;
        Attribute("href", url);
        if (href.starts_with(std::string(kAssetFolder) + "/")) {
            const std::string path = Decoded(href.substr(0, href.find_first_of("?#")));
            Attribute("download", path.substr(path.rfind('/') + 1));
        } else {
            Attribute("rel", "nofollow noopener noreferrer");
        }
    }

    void Write(const Node& node) {
        const std::string& tag = node.tag;
        if (tag.empty()) return Escape(out.html, node.text);
        if (tag == "input") {
            if (Lower(node.Attribute("type")) != "checkbox") return;
            const bool checked = std::ranges::any_of(node.attributes, [](const auto& each) { return each.first == "checked"; });
            out.html += checked ? "<input type=\"checkbox\" disabled checked>" : "<input type=\"checkbox\" disabled>";
            return;
        }
        if (kDropped.contains(tag)) return;
        if (!kTags.contains(tag)) return Children(node); // The words stay.
        out.html.append("<").append(tag);
        for (const auto& [name, value] : node.attributes) {
            if (kAttributes.contains(name)) Attribute(name, value);
            if (name == "data-math" && tag == "span" && (value == "inline" || value == "display")) Attribute(name, value); // A formula, for the page to draw.
        }
        if (const std::string_view style = node.Attribute("style"); !style.empty()) {
            std::string kept;
            for (const auto& [name, value] : Declarations(style)) {
                if (kStyles.contains(name) && SafeValue(name, value)) kept += name + ": " + value + ";";
            }
            if (!kept.empty()) Attribute("style", kept);
        }
        if (const std::string_view id = node.Attribute("id"); !id.empty()) Attribute("id", node.Attribute(kOwn).empty() ? std::string(kId) + std::string(id) : std::string(id));
        if (!node.Attribute(kOwn).empty()) {
            if (const std::string_view name = node.Attribute("class"); !name.empty()) Attribute("class", name);
        } else if (tag == "code") {
            const std::string name(node.Attribute("class"));
            for (std::size_t at = 0; (at = name.find("language-", at)) != std::string::npos; ++at) {
                std::size_t end = at;
                while (end < name.size() && (isalnum(static_cast<unsigned char>(name[end])) || std::string_view("_+#.-").find(name[end]) != std::string_view::npos)) ++end;
                if (at > 0 && name[at - 1] != ' ') continue;
                Attribute("class", std::string_view(name).substr(at, end - at));
                break;
            }
        }
        if (tag == "a") Link(node);
        if (tag == "img") {
            if (const std::string url = Url(node.Attribute("src"), true); !node.Attribute("src").empty() && !url.empty()) Attribute("src", url);
            Attribute("referrerpolicy", "no-referrer");
        }
        if (const std::string_view set = node.Attribute("srcset"); tag == "source" && !set.empty() && set.find_first_of(" \t\r\n\f,") == std::string_view::npos) {
            if (const std::string url = Url(set, true); !url.empty()) Attribute("srcset", url);
        }
        out.html += '>';
        if (convert::IsVoid(tag)) return;
        // Browsers leave out a line break right after <pre>.
        if (tag == "pre" && !node.children.empty() && node.children[0].text.starts_with('\n')) out.html += '\n';
        Children(node);
        out.html.append("</").append(tag).append(">");
    }

public:
    static constexpr std::string_view kOwn = " own"; // No source can write an attribute with a space in its name.

private:
    const SafeOptions& options_;
    Address base_;
};

void AddAlerts(Node& node) {
    for (Node& child : node.children) AddAlerts(child);
    if (!node.Is("blockquote")) return;
    const auto first = std::ranges::find_if(node.children, [](const Node& child) { return !child.tag.empty(); });
    if (first == node.children.end() || !first->Is("p") || first->children.empty() || !first->children[0].tag.empty()) return;
    std::string& text = first->children[0].text;
    const std::size_t line = std::min(text.find('\n'), text.size());
    const std::string mark(convert::Trim(std::string_view(text).substr(0, line)));
    for (const auto& [kind, name] : kAlerts) {
        if (!text.starts_with("[!") || Lower(mark) != "[!" + Lower(kind) + "]") continue;
        text.erase(0, std::min(line + 1, text.size()));
        if (convert::Trim(convert::PlainText(*first)).empty() && std::ranges::none_of(first->children, [](const Node& each) { return each.Is("img"); })) node.children.erase(first);
        Node title = Node::Element("p", {Node::Text(name)});
        title.Set("class", "alert-title").Set(std::string(Writer::kOwn), "1");
        node.children.insert(node.children.begin(), std::move(title));
        node.tag = "div";
        node.attributes.clear();
        node.Set("class", "alert alert-" + Lower(kind)).Set(std::string(Writer::kOwn), "1");
        return;
    }
}

void AddHeadingIds(Node& node, std::map<std::string, int>& used) {
    const bool heading = node.tag.size() == 2 && node.tag[0] == 'h' && node.tag[1] >= '1' && node.tag[1] <= '6';
    if (heading && node.Attribute("id").empty()) {
        const std::string slug = Slug(convert::PlainText(node));
        const int count = used[slug]++;
        node.Set("id", slug + (count ? "-" + std::to_string(count) : ""));
    }
    for (Node& child : node.children) AddHeadingIds(child, used);
}

} // namespace

std::string ResolveUrl(std::string_view address, std::string_view base) {
    std::string clean = Clean(address);
    const std::string scheme = Split(clean).scheme;
    // Browsers read "\\" as "/" in web addresses.
    if (scheme.empty() || IsWeb(scheme)) std::ranges::replace(clean.begin(), clean.begin() + static_cast<std::ptrdiff_t>(std::min(clean.find_first_of("?#"), clean.size())), '\\', '/');
    Address to = Split(clean);
    if (IsWeb(to.scheme) && !to.hasHost) { // "https:/x.y" and "https:x.y" are other ways to write "https://x.y".
        const std::size_t begin = std::min(to.path.find_first_not_of('/'), to.path.size()), slash = std::min(to.path.find('/', begin), to.path.size());
        to.host = Lower(std::string_view(to.path).substr(begin, slash - begin));
        to.path.erase(0, slash);
        to.hasHost = true;
    }
    if (to.hasHost && to.host.empty()) { // "///x.y" too.
        const std::size_t begin = std::min(to.path.find_first_not_of('/'), to.path.size()), slash = std::min(to.path.find('/', begin), to.path.size());
        to.host = Lower(std::string_view(to.path).substr(begin, slash - begin));
        to.path.erase(0, slash);
    }
    if (!to.scheme.empty() && !IsWeb(to.scheme)) return Encoded(clean);
    const Address from = Split(base);
    if (to.scheme.empty() && IsWeb(from.scheme)) {
        to.scheme = from.scheme;
        if (!to.hasHost) {
            to.host = from.host;
            to.hasHost = true;
            if (to.path.empty()) {
                to.path = from.path;
                if (to.rest.empty() || to.rest[0] == '#') to.rest = from.rest.substr(0, from.rest.find('#')) + to.rest;
            } else if (to.path[0] != '/') {
                to.path = from.path.substr(0, from.path.rfind('/') + 1) + to.path;
                if (to.path[0] != '/') to.path.insert(0, "/");
            }
        }
    }
    std::string out = to.scheme.empty() ? "" : to.scheme + ":";
    if (to.hasHost) out += "//" + Encoded(to.host);
    if (to.hasHost && to.path.empty()) to.path = "/";
    if (to.scheme.empty() && !to.hasHost && to.path.find(':') < to.path.find('/')) out = "./"; // The colon must not look like a scheme's.
    return out + Encoded(to.hasHost ? WithoutDots(to.path) : to.path) + Encoded(to.rest);
}

SafeHtml WriteSafeHtml(Node document, const SafeOptions& options) {
    AddAlerts(document);
    std::map<std::string, int> used;
    AddHeadingIds(document, used);
    Writer writer(options);
    writer.Children(document);
    return std::move(writer.out);
}

bool UsesFullHtml(const Node& node) {
    if (kFull.contains(node.tag) || node.tag.find('-') != std::string::npos || (node.Is("input") && Lower(node.Attribute("type")) != "checkbox")) return true;
    for (const auto& [name, value] : node.attributes) {
        if (name.starts_with("on")) return true;
        if (name != "style") continue;
        for (const auto& [property, given] : Declarations(value)) {
            if (!kStyles.contains(property) || !SafeValue(property, given)) return true;
        }
    }
    return std::ranges::any_of(node.children, [](const Node& child) { return UsesFullHtml(child); });
}

} // namespace mdpp::library
