// SPDX-License-Identifier: MIT
#include "xml.h"

#include <algorithm>

#include "document_tree.h"

namespace mdpp::convert {
namespace {

constexpr std::string_view kSpace = " \t\r\n";
constexpr std::size_t kDeepest = 200;

bool IsNameCharacter(char c) { return isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80 || std::string_view("_:-.").find(c) != std::string_view::npos; }

// The end of a <!DOCTYPE ...>, which may hold declarations in brackets.
std::size_t AfterDoctype(std::string_view source, std::size_t at) {
    int brackets = 0;
    char quote = 0;
    for (; at < source.size(); ++at) {
        const char c = source[at];
        if (quote) {
            if (c == quote) quote = 0;
        } else if (c == '"' || c == '\'') quote = c;
        else if (c == '[') ++brackets;
        else if (c == ']') --brackets;
        else if (c == '>' && brackets <= 0) return at + 1;
    }
    return std::string_view::npos;
}

} // namespace

std::string_view XmlNode::Attribute(std::string_view wanted) const {
    for (const auto& [key, value] : attributes) {
        if (key == wanted) return value;
    }
    return {};
}

const XmlNode* XmlNode::Child(std::string_view wanted) const {
    const auto found = std::ranges::find(children, wanted, &XmlNode::name);
    return found == children.end() ? nullptr : &*found;
}

std::optional<XmlNode> ParseXml(std::string_view source) {
    std::vector<XmlNode> open(1); // Innermost last; the first is the document.
    std::size_t at = source.starts_with("\xEF\xBB\xBF") ? 3 : 0;
    bool rooted = false;
    const auto add = [&](XmlNode node) { open.back().children.push_back(std::move(node)); };
    const auto addText = [&](std::size_t begin, std::size_t end, std::string text) {
        if (text.empty()) return true;
        if (open.size() == 1) return Trim(text).empty();
        auto& siblings = open.back().children;
        if (!siblings.empty() && siblings.back().name.empty()) {
            siblings.back().text += text;
            siblings.back().end = end;
        } else {
            XmlNode node;
            node.text = std::move(text);
            node.begin = begin;
            node.end = end;
            siblings.push_back(std::move(node));
        }
        return true;
    };
    const auto skipSpace = [&] { at = std::min(source.find_first_not_of(kSpace, at), source.size()); };
    const auto readName = [&] {
        const std::size_t begin = at;
        while (at < source.size() && IsNameCharacter(source[at])) ++at;
        return source.substr(begin, at - begin);
    };
    while (at < source.size()) {
        const std::size_t less = std::min(source.find('<', at), source.size());
        if (!addText(at, less, DecodeEntities(source.substr(at, less - at)))) return std::nullopt;
        at = less;
        if (at == source.size()) break;
        const std::string_view rest = source.substr(at);
        const std::size_t begin = at;
        const auto past = [&](std::string_view end, std::size_t from) {
            const std::size_t found = source.find(end, from);
            return found == std::string_view::npos ? found : found + end.size();
        };
        if (rest.starts_with("<!--")) {
            const std::size_t end = past("-->", at + 4);
            if (end == std::string_view::npos) return std::nullopt;
            XmlNode node;
            node.name = "!";
            node.text = source.substr(at + 4, end - at - 7);
            node.begin = at;
            node.end = at = end;
            add(std::move(node));
            continue;
        }
        if (rest.starts_with("<![CDATA[")) {
            const std::size_t end = past("]]>", at + 9);
            if (end == std::string_view::npos || !addText(at, end, std::string(source.substr(at + 9, end - at - 12)))) return std::nullopt;
            at = end;
            continue;
        }
        if (rest.starts_with("<?") || rest.starts_with("<!")) {
            const std::size_t end = rest[1] == '?' ? past("?>", at) : open.size() == 1 ? AfterDoctype(source, at) : std::string_view::npos;
            if (end == std::string_view::npos) return std::nullopt;
            at = end;
            continue;
        }
        if (rest.starts_with("</")) {
            at += 2;
            const std::string_view name = readName();
            skipSpace();
            if (open.size() == 1 || open.back().name != name || at >= source.size() || source[at] != '>') return std::nullopt;
            XmlNode done = std::move(open.back());
            open.pop_back();
            done.end = ++at;
            add(std::move(done));
            continue;
        }
        ++at;
        XmlNode node;
        node.name = readName();
        node.begin = begin;
        if (node.name.empty() || (open.size() == 1 && rooted) || open.size() > kDeepest) return std::nullopt;
        rooted = true;
        for (;;) {
            skipSpace();
            if (at >= source.size()) return std::nullopt;
            if (source[at] == '>' || source[at] == '/') break;
            const std::string_view key = readName();
            skipSpace();
            if (key.empty() || at >= source.size() || source[at] != '=') return std::nullopt;
            ++at;
            skipSpace();
            if (at >= source.size() || (source[at] != '"' && source[at] != '\'')) return std::nullopt;
            const std::size_t end = source.find(source[at], at + 1);
            if (end == std::string_view::npos) return std::nullopt;
            node.attributes.emplace_back(key, DecodeEntities(source.substr(at + 1, end - at - 1)));
            at = end + 1;
        }
        if (source[at] == '/') {
            if (++at >= source.size() || source[at] != '>') return std::nullopt;
            node.end = ++at;
            add(std::move(node));
        } else {
            ++at;
            open.push_back(std::move(node));
        }
    }
    if (open.size() != 1 || !rooted) return std::nullopt;
    return std::move(open.front());
}

const XmlNode* RootOf(const XmlNode& document) {
    const auto found = std::ranges::find_if(document.children, &XmlNode::IsElement);
    return found == document.children.end() ? nullptr : &*found;
}

std::string XmlText(const XmlNode& node) {
    if (node.name.empty()) return node.text;
    std::string out;
    if (node.Is("!")) return out;
    for (const XmlNode& child : node.children) out += XmlText(child);
    return out;
}

std::string EscapeXml(std::string_view text) {
    constexpr std::string_view kReplaced = "\xEF\xBF\xBD";
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size();) {
        const auto first = static_cast<unsigned char>(text[i]);
        if (first < 0x80) {
            if (first == '&') out += "&amp;";
            else if (first == '<') out += "&lt;";
            else if (first == '>') out += "&gt;";
            else if (first == '"') out += "&quot;";
            else if (first >= 0x20 || first == '\t' || first == '\n' || first == '\r') out += text[i];
            ++i;
            continue;
        }
        const std::size_t length = first >= 0xF0 && first < 0xF5 ? 4 : first >= 0xE0 && first < 0xF0 ? 3 : first >= 0xC2 && first < 0xE0 ? 2 : 0;
        bool good = length != 0 && i + length <= text.size();
        unsigned code = good ? first & (0xFFu >> (length + 1)) : 0;
        for (std::size_t j = 1; good && j < length; ++j) {
            const auto next = static_cast<unsigned char>(text[i + j]);
            good = (next & 0xC0) == 0x80;
            code = code << 6 | (next & 0x3F);
        }
        good = good && code >= (length == 2 ? 0x80u : length == 3 ? 0x800u : 0x10000u) && code <= 0x10FFFF && !(code >= 0xD800 && code < 0xE000) && code != 0xFFFE && code != 0xFFFF;
        if (good) out += text.substr(i, length);
        else out += kReplaced;
        i += good ? length : 1;
    }
    return out;
}

} // namespace mdpp::convert
