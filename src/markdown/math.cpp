// SPDX-License-Identifier: MIT
#include "math.h"

#include <algorithm>

namespace mdpp::markdown {
namespace {

constexpr std::size_t kLongest = 10'000, kLongestTag = 4000;

bool IsSpace(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; }
char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool IsWord(char c) { return (c >= '0' && c <= '9') || (Lower(c) >= 'a' && Lower(c) <= 'z') || static_cast<unsigned char>(c) >= 0x80; }

std::size_t FindEnd(std::string_view text, std::string_view name, std::size_t from) { // Of the element, behind its closing tag.
    for (; (from = text.find("</", from)) != std::string_view::npos; from += 2) {
        if (text.size() - from - 2 < name.size() || !std::ranges::equal(text.substr(from + 2, name.size()), name, {}, Lower)) continue;
        return std::min(text.find('>', from), text.size() - 1) + 1;
    }
    return text.size();
}

// Behind the tag, comment or element whose words are not the document's, that begins here. The same place if none does.
std::size_t SkipTag(std::string_view text, std::size_t at) {
    const std::string_view rest = text.substr(at);
    if (rest.starts_with("<!--")) return std::min(text.find("-->", at + 4), text.size() - 3) + 3;
    if (rest.size() < 2 || !((Lower(rest[1]) >= 'a' && Lower(rest[1]) <= 'z') || rest[1] == '/' || rest[1] == '!' || rest[1] == '?')) return at;
    char quote = 0;
    std::size_t end = 1;
    for (; end < rest.size() && end < kLongestTag && (quote || rest[end] != '>'); ++end) {
        if (quote ? rest[end] == quote : rest[end] == '"' || rest[end] == '\'') quote = quote ? 0 : rest[end];
    }
    if (end >= rest.size() || rest[end] != '>') return at;
    for (const std::string_view name : {"script", "style", "pre", "code", "kbd", "samp", "textarea", "svg", "math", "title"}) {
        if (rest.size() > name.size() + 1 && std::ranges::equal(rest.substr(1, name.size()), name, {}, Lower) && !IsWord(rest[name.size() + 1]) && rest[name.size() + 1] != '-' && rest[end - 1] != '/') return FindEnd(text, name, at + end);
    }
    return at + end + 1;
}

bool HasBlankLine(std::string_view text) {
    bool blank = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const bool end = text[i] == '\n' || (text[i] == '\r' && text.substr(i + 1, 1) != "\n");
        if (end && blank) return true;
        if (end) blank = true;
        else if (!IsSpace(text[i])) blank = false;
    }
    return false;
}

// Lines in a quote or list go on with its marks, which are not part of the formula.
std::string Joined(std::string_view tex) {
    std::string out;
    while (!tex.empty()) {
        const std::size_t end = std::min(tex.find_first_of("\r\n"), tex.size());
        out += tex.substr(0, end);
        tex.remove_prefix(end);
        if (tex.empty()) break;
        out += '\n';
        tex.remove_prefix(tex.starts_with("\r\n") ? 2 : 1);
        tex.remove_prefix(std::min(tex.find_first_not_of(" \t>"), tex.size()));
    }
    // In a text that is also HTML, these are often written so. "&" alone aligns columns.
    for (const auto& [name, letter] : {std::pair<std::string_view, char>{"&lt;", '<'}, {"&gt;", '>'}, {"&amp;", '&'}}) {
        for (std::size_t at = 0; (at = out.find(name, at)) != std::string::npos; ++at) out.replace(at, name.size(), 1, letter);
    }
    const std::size_t first = out.find_first_not_of(" \t\n");
    return first == std::string::npos ? std::string() : out.substr(first, out.find_last_not_of(" \t\n") - first + 1);
}

} // namespace

std::vector<Formula> FindFormulas(std::string_view text, const CodeMap& map) {
    std::vector<Formula> found;
    if (text.find('$') == std::string_view::npos) return found;
    auto code = map.code.begin();
    for (std::size_t at = 0; at < text.size();) {
        while (code != map.code.end() && code->end <= at) ++code;
        if (code != map.code.end() && code->begin <= at) {
            at = std::max(code->end, at + 1);
            continue;
        }
        const char c = text[at];
        if (c == '\\') {
            at += 2;
        } else if (c == '<') {
            at = std::max(SkipTag(text, at), at + 1);
        } else if (c == ']' && text.substr(at + 1, 1) == "(") { // An address.
            int depth = 0;
            std::size_t end = at + 1;
            for (; end < text.size() && text[end] != '\n' && text[end] != '\r'; ++end) {
                if (text[end] == '(') ++depth;
                else if (text[end] == ')' && --depth == 0) break;
            }
            at = depth == 0 ? end + 1 : at + 2;
        } else if (c != '$') {
            ++at;
        } else {
            const bool display = text.substr(at, 2) == "$$";
            const std::size_t marks = std::min(text.find_first_not_of('$', at), text.size()) - at, from = at + (display ? 2 : 1);
            const char before = at > 0 ? text[at - 1] : ' ';
            if (marks > 2 || IsWord(before) || before == '/' || before == '=' || from >= text.size()) {
                at += marks;
                continue;
            }
            // $`x`$, for formulas that Markdown would read as something else.
            if (!display && code != map.code.end() && code->begin == from && code->end < text.size() && text[code->end] == '$') {
                const std::string_view inside = text.substr(from, code->end - from);
                const std::size_t ticks = std::min(inside.find_first_not_of('`'), inside.size() / 2);
                found.push_back({{at, code->end + 1}, Joined(inside.substr(ticks, inside.size() - 2 * ticks)), false});
                at = code->end + 1;
                continue;
            }
            std::size_t end = from;
            bool good = false;
            for (; end < text.size() && end - from < kLongest; ++end) {
                if (text[end] == '\\') { ++end; continue; }
                if (!display && (text[end] == '\n' || text[end] == '\r')) break;
                if (text[end] != '$') continue;
                if (display) good = text.substr(end, 2) == "$$" && !HasBlankLine(text.substr(from, end - from)) && !Joined(text.substr(from, end - from)).empty();
                else good = end > from && !IsSpace(text[from]) && !IsSpace(text[end - 1]) && !(end + 1 < text.size() && (IsWord(text[end + 1]) || text[end + 1] == '$'));
                break;
            }
            // A code span or a comment inside means that the dollars have nothing to do with each other.
            if (good && ((code != map.code.end() && code->begin < end) || text.substr(from, end - from).find("<!--") != std::string_view::npos)) good = false;
            if (!good) {
                at = from;
                continue;
            }
            const std::size_t stop = end + (display ? 2 : 1);
            found.push_back({{at, stop}, Joined(text.substr(from, end - from)), display});
            at = stop;
        }
    }
    return found;
}

} // namespace mdpp::markdown
