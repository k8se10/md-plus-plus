// SPDX-License-Identifier: MIT
#include "document_tree.h"

#include <algorithm>
#include <charconv>
#include <iterator>

namespace mdpp::convert {
namespace {

constexpr std::string_view kSpace = " \t\r\n\f";

bool In(std::string_view list, std::string_view word) {
    for (std::size_t at = 0; (at = list.find(word, at)) != std::string_view::npos; ++at) {
        if ((at == 0 || list[at - 1] == ' ') && (at + word.size() == list.size() || list[at + word.size()] == ' ')) return !word.empty();
    }
    return false;
}

struct Entity {
    std::string_view name;
    unsigned code;
};
constexpr Entity kEntities[] = {
    {"amp", '&'}, {"lt", '<'}, {"gt", '>'}, {"quot", '"'}, {"apos", '\''}, {"nbsp", 0xA0}, {"iexcl", 0xA1}, {"cent", 0xA2}, {"pound", 0xA3},
    {"yen", 0xA5}, {"sect", 0xA7}, {"copy", 0xA9}, {"laquo", 0xAB}, {"reg", 0xAE}, {"deg", 0xB0}, {"plusmn", 0xB1}, {"sup2", 0xB2},
    {"sup3", 0xB3}, {"micro", 0xB5}, {"para", 0xB6}, {"middot", 0xB7}, {"raquo", 0xBB}, {"frac14", 0xBC}, {"frac12", 0xBD}, {"frac34", 0xBE},
    {"iquest", 0xBF}, {"Agrave", 0xC0}, {"Aacute", 0xC1}, {"Auml", 0xC4}, {"Aring", 0xC5}, {"AElig", 0xC6}, {"Ccedil", 0xC7}, {"Eacute", 0xC9},
    {"Ntilde", 0xD1}, {"Ouml", 0xD6}, {"times", 0xD7}, {"Oslash", 0xD8}, {"Uuml", 0xDC}, {"szlig", 0xDF}, {"agrave", 0xE0}, {"aacute", 0xE1},
    {"acirc", 0xE2}, {"atilde", 0xE3}, {"auml", 0xE4}, {"aring", 0xE5}, {"aelig", 0xE6}, {"ccedil", 0xE7}, {"egrave", 0xE8}, {"eacute", 0xE9},
    {"ecirc", 0xEA}, {"euml", 0xEB}, {"igrave", 0xEC}, {"iacute", 0xED}, {"icirc", 0xEE}, {"iuml", 0xEF}, {"ntilde", 0xF1}, {"ograve", 0xF2},
    {"oacute", 0xF3}, {"ocirc", 0xF4}, {"otilde", 0xF5}, {"ouml", 0xF6}, {"divide", 0xF7}, {"oslash", 0xF8}, {"ugrave", 0xF9}, {"uacute", 0xFA},
    {"ucirc", 0xFB}, {"uuml", 0xFC}, {"ndash", 0x2013}, {"mdash", 0x2014}, {"lsquo", 0x2018}, {"rsquo", 0x2019}, {"ldquo", 0x201C},
    {"rdquo", 0x201D}, {"bull", 0x2022}, {"hellip", 0x2026}, {"euro", 0x20AC}, {"trade", 0x2122}, {"larr", 0x2190}, {"uarr", 0x2191},
    {"rarr", 0x2192}, {"darr", 0x2193}, {"harr", 0x2194}, {"minus", 0x2212}, {"ne", 0x2260}, {"le", 0x2264}, {"ge", 0x2265}, {"hearts", 0x2665},
};

void AppendUtf8(std::string& out, unsigned code) {
    if (code == 0 || code > 0x10FFFF || (code >= 0xD800 && code <= 0xDFFF)) code = 0xFFFD;
    if (code < 0x80) {
        out += static_cast<char>(code);
    } else if (code < 0x800) {
        out += static_cast<char>(0xC0 | code >> 6);
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else if (code < 0x10000) {
        out += static_cast<char>(0xE0 | code >> 12);
        out += static_cast<char>(0x80 | (code >> 6 & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | code >> 18);
        out += static_cast<char>(0x80 | (code >> 12 & 0x3F));
        out += static_cast<char>(0x80 | (code >> 6 & 0x3F));
        out += static_cast<char>(0x80 | (code & 0x3F));
    }
}

// True if starting "next" ends an open "open" that has no end tag.
bool ClosesImplicitly(std::string_view open, std::string_view next) {
    if (open == "p") return IsBlock(next);
    if (open == "li") return next == "li";
    if (open == "dt" || open == "dd") return next == "dt" || next == "dd";
    if (open == "td" || open == "th") return In("td th tr tbody thead tfoot", next);
    if (open == "tr") return In("tr tbody thead tfoot", next);
    if (open == "thead" || open == "tbody" || open == "tfoot") return In("tbody thead tfoot", next);
    return false;
}

// An end tag or implied end never reaches out of these.
bool IsBoundary(std::string_view tag) { return In("table td th ul ol dl", tag); }

} // namespace

std::string Lower(std::string_view text) {
    std::string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    return out;
}

std::string_view Trim(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(kSpace);
    return begin == std::string_view::npos ? std::string_view{} : text.substr(begin, text.find_last_not_of(kSpace) + 1 - begin);
}

void ReplaceAll(std::string& text, std::string_view from, std::string_view to) {
    std::string out;
    std::size_t begin = 0;
    for (std::size_t at; (at = text.find(from, begin)) != std::string::npos; begin = at + from.size()) out.append(text, begin, at - begin).append(to);
    if (begin == 0) return;
    text = out.append(text, begin);
}

std::vector<std::string> Lines(std::string_view text) {
    std::vector<std::string> lines;
    while (!text.empty()) {
        const std::size_t end = std::min(text.find_first_of("\r\n"), text.size());
        lines.emplace_back(text.substr(0, end));
        text.remove_prefix(end);
        if (!text.empty()) text.remove_prefix(text.starts_with("\r\n") ? 2 : 1);
    }
    return lines;
}

std::string_view Node::Attribute(std::string_view name) const {
    for (const auto& [key, value] : attributes) {
        if (key == name) return value;
    }
    return {};
}

Node& Node::Set(std::string name, std::string value) {
    attributes.emplace_back(std::move(name), std::move(value));
    return *this;
}

bool IsBlock(std::string_view tag) {
    return In("address article aside blockquote body center dd details dialog div dl dt fieldset figcaption figure fnote footer form h1 h2 h3 h4 h5 h6 "
              "header hr html li main nav ol p pre section summary table tbody td tfoot th thead tr ul", tag);
}

bool IsVoid(std::string_view tag) { return In("area base br col embed hr img input link meta source track wbr", tag); }

std::string DecodeEntities(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        const std::size_t amp = std::min(text.find('&'), text.size());
        out += text.substr(0, amp);
        text.remove_prefix(amp);
        if (text.empty()) break;
        const std::size_t end = text.substr(0, 12).find(';');
        const std::string_view name = end == std::string_view::npos ? std::string_view{} : text.substr(1, end - 1);
        unsigned code = 0;
        if (name.size() > 1 && name[0] == '#') {
            const bool hex = name[1] == 'x' || name[1] == 'X';
            const std::string_view digits = name.substr(hex ? 2 : 1);
            const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), code, hex ? 16 : 10);
            if (digits.empty() || parsed.ptr != digits.data() + digits.size()) code = 0;
            else if (code == 0) code = 0xFFFD;
        } else if (!name.empty()) {
            const auto found = std::ranges::find(kEntities, name, &Entity::name);
            if (found != std::end(kEntities)) code = found->code;
        }
        if (code) {
            AppendUtf8(out, code);
            text.remove_prefix(end + 1);
        } else {
            out += '&';
            text.remove_prefix(1);
        }
    }
    return out;
}

std::string EscapeHtml(std::string_view text) {
    std::string out;
    for (const char c : text) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

Node ParseHtml(std::string_view html, bool* dropped) {
    // Open elements, innermost last; each joins its parent when it closes.
    std::vector<Node> open;
    open.push_back(Node::Element("body"));
    int ignoredDepth = 0; // Elements past the depth limit.
    const auto close = [&] {
        Node done = std::move(open.back());
        open.pop_back();
        open.back().children.push_back(std::move(done));
    };
    const auto addText = [&](std::string_view raw) {
        if (raw.empty()) return;
        auto& siblings = open.back().children;
        std::string text = DecodeEntities(raw);
        std::erase(text, '\0');
        if (!siblings.empty() && siblings.back().tag.empty()) siblings.back().text += text;
        else siblings.push_back(Node::Text(std::move(text)));
    };
    std::size_t at = 0;
    while (at < html.size()) {
        const std::size_t less = std::min(html.find('<', at), html.size());
        addText(html.substr(at, less - at));
        at = less;
        if (at >= html.size()) break;
        const std::string_view rest = html.substr(at);
        if (rest.starts_with("<!--")) {
            const std::size_t end = html.find("-->", at + 4);
            at = end == std::string_view::npos ? html.size() : end + 3;
            continue;
        }
        if (rest.size() > 1 && (rest[1] == '!' || rest[1] == '?')) {
            const std::size_t end = html.find('>', at);
            at = end == std::string_view::npos ? html.size() : end + 1;
            continue;
        }
        const bool ending = rest.size() > 1 && rest[1] == '/';
        std::size_t i = at + (ending ? 2 : 1);
        const std::size_t nameBegin = i;
        while (i < html.size() && (isalnum(static_cast<unsigned char>(html[i])) || html[i] == '-' || html[i] == ':')) ++i;
        if (i == nameBegin || !isalpha(static_cast<unsigned char>(html[nameBegin]))) {
            addText("<");
            ++at;
            continue;
        }
        Node element = Node::Element(Lower(html.substr(nameBegin, i - nameBegin)));
        while (i < html.size() && html[i] != '>') {
            if (kSpace.find(html[i]) != std::string_view::npos || html[i] == '/') {
                ++i;
                continue;
            }
            const std::size_t keyBegin = i;
            while (i < html.size() && html[i] != '=' && html[i] != '>' && html[i] != '/' && kSpace.find(html[i]) == std::string_view::npos) ++i;
            std::string key = Lower(html.substr(keyBegin, i - keyBegin)), value;
            while (i < html.size() && kSpace.find(html[i]) != std::string_view::npos) ++i;
            if (i < html.size() && html[i] == '=') {
                ++i;
                while (i < html.size() && kSpace.find(html[i]) != std::string_view::npos) ++i;
                const char quote = i < html.size() && (html[i] == '"' || html[i] == '\'') ? html[i] : '\0';
                const std::size_t valueBegin = quote ? ++i : i;
                if (quote) i = std::min(html.find(quote, i), html.size());
                else i = std::min(html.find_first_of(" \t\r\n\f>", i), html.size());
                value = DecodeEntities(html.substr(valueBegin, i - valueBegin));
                if (quote && i < html.size()) ++i;
            }
            if (key.empty()) ++i;
            else if (element.attributes.size() < 100 && element.Attribute(key).empty()) element.Set(std::move(key), std::move(value));
        }
        at = std::min(i + 1, html.size());
        const std::string tag = element.tag;
        if (ending) {
            if (ignoredDepth > 0) {
                --ignoredDepth;
                continue;
            }
            std::size_t match = open.size();
            while (match-- > 1 && open[match].tag != tag) {
                if (IsBoundary(open[match].tag) && !IsBlock(tag)) match = 1; // Leaves the loop without a match.
            }
            if (match >= 1 && match < open.size() && open[match].tag == tag) {
                while (open.size() > match) close();
            }
            continue;
        }
        if (In("script style textarea title template noscript iframe object svg math select", tag)) {
            // Skip to the end tag without looking inside.
            if (dropped && !In("title template", tag)) *dropped = true;
            std::size_t end = at;
            while ((end = html.find("</", end)) != std::string_view::npos && Lower(html.substr(end + 2, tag.size())) != tag) end += 2;
            end = end == std::string_view::npos ? end : html.find('>', end);
            at = end == std::string_view::npos ? html.size() : end + 1;
            continue;
        }
        for (std::size_t j = open.size(); j-- > 1;) {
            if (ClosesImplicitly(open[j].tag, tag)) {
                while (open.size() > j) close();
                continue; // A new row ends both the cell and the row before it.
            }
            if (IsBoundary(open[j].tag)) break;
        }
        if (IsVoid(tag)) {
            open.back().children.push_back(std::move(element));
        } else if (open.size() >= static_cast<std::size_t>(kMaxDepth)) {
            ++ignoredDepth;
        } else {
            open.push_back(std::move(element));
        }
    }
    while (open.size() > 1) close();
    return std::move(open.front());
}

std::string WriteHtml(const Node& node) {
    if (node.tag.empty()) return EscapeHtml(node.text);
    std::string out = "<" + node.tag;
    for (const auto& [name, value] : node.attributes) out += " " + name + "=\"" + EscapeHtml(value) + "\"";
    out += ">";
    if (IsVoid(node.tag)) return out;
    for (const Node& child : node.children) out += WriteHtml(child);
    return out + "</" + node.tag + ">";
}

std::string PlainText(const Node& node) {
    if (node.tag.empty()) return node.text;
    if (node.Is("br")) return "\n";
    if (node.Is("img")) return std::string(node.Attribute("alt"));
    std::string out;
    for (const Node& child : node.children) out += PlainText(child);
    return out;
}

std::string StyleValue(const Node& node, std::string_view property) {
    std::string_view style = node.Attribute("style");
    while (!style.empty()) {
        const std::size_t end = std::min(style.find(';'), style.size());
        const std::string_view one = style.substr(0, end);
        const std::size_t colon = one.find(':');
        if (colon != std::string_view::npos && Lower(Trim(one.substr(0, colon))) == property) return std::string(Trim(one.substr(colon + 1)));
        style.remove_prefix(std::min(end + 1, style.size()));
    }
    return {};
}

std::string SafeUrl(std::string_view url) {
    std::string clean;
    for (const char c : Trim(url)) {
        if (static_cast<unsigned char>(c) >= 0x20 && c != 0x7F) clean += c;
    }
    const std::size_t colon = clean.find(':');
    if (colon == std::string::npos || clean.find_first_of("/?#") < colon) return clean;
    const std::string scheme = Lower(std::string_view(clean).substr(0, colon));
    if (In("http https mailto ftp mdp tel", scheme) || Lower(clean).starts_with("data:image/")) return clean;
    return {};
}

} // namespace mdpp::convert
