#include "typing.h"

#include <algorithm>
#include <vector>

namespace mdpp::editor {
namespace {

bool IsBlank(char c) { return c == ' ' || c == '\t'; }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

std::string_view Blanks(std::string_view line) { return line.substr(0, std::min(line.find_first_not_of(" \t"), line.size())); }

std::string_view WithoutEnd(std::string_view text) {
    while (!text.empty() && (IsBlank(text.back()) || text.back() == '\r' || text.back() == '\n')) text.remove_suffix(1);
    return text;
}

// "- [ ] ", "12. ", "> - " and the like at the start of a line, and the same for the next line.
struct Marker {
    std::size_t length = 0;
    std::string next;
    bool item = false; // More than a quote.
};

Marker MarkerOf(std::string_view line) {
    Marker found;
    std::size_t at = Blanks(line).size();
    while (at < line.size() && line[at] == '>') { // Quotes, one in another.
        ++at;
        if (at < line.size() && line[at] == ' ') ++at;
    }
    const std::size_t quoted = at;
    at += Blanks(line.substr(at)).size();
    std::string mark;
    if (at + 1 < line.size() && std::string_view("-*+").find(line[at]) != std::string_view::npos && IsBlank(line[at + 1])) {
        mark = line[at++];
    } else {
        std::size_t end = at;
        while (end < line.size() && end - at < 9 && IsDigit(line[end])) ++end;
        if (end > at && end + 1 < line.size() && (line[end] == '.' || line[end] == ')') && IsBlank(line[end + 1])) {
            mark = std::to_string(std::stoul(std::string(line.substr(at, end - at))) + 1) + line[end];
            at = end + 1;
        }
    }
    if (mark.empty()) {
        found.length = quoted;
        found.next = line.substr(0, quoted);
        if (quoted > Blanks(line).size() && !found.next.ends_with(' ')) found.next += ' ';
        if (quoted <= Blanks(line).size()) found = {};
        return found;
    }
    const std::size_t markBegin = line.find_first_not_of(" \t>");
    const std::string_view space = Blanks(line.substr(at));
    at += space.size();
    found.next = std::string(line.substr(0, markBegin)) + mark + std::string(space);
    if (line.size() >= at + 3 && line[at] == '[' && line[at + 2] == ']' && std::string_view(" xX").find(line[at + 1]) != std::string_view::npos && (line.size() == at + 3 || line[at + 3] == ' ')) {
        found.next += "[ ] ";
        at = std::min(at + 4, line.size());
    }
    found.length = at;
    found.item = true;
    return found;
}

Marker RepeatedMarkerOf(std::string_view line) { // "*# "
    std::size_t at = 0;
    while (at < line.size() && (line[at] == '*' || line[at] == '#')) ++at;
    if (at == 0 || at > 6 || (at < line.size() && line[at] != ' ')) return {};
    // Wikis allow no space; Textile needs it. Without one it could be bold text.
    if (at == line.size()) return {};
    return {at + 1, std::string(line.substr(0, at)) + " ", true};
}

} // namespace

std::optional<Indent> GuessIndent(std::string_view text, Indent usual) {
    constexpr std::size_t kEnough = 64 * 1024;
    text = text.substr(0, kEnough);
    int tabs = 0, spaces = 0;
    int steps[9] = {};
    std::size_t before = 0;
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = std::min(text.find('\n', begin), text.size());
        const std::string_view line = WithoutEnd(text.substr(begin, end - begin));
        begin = end + 1;
        if (line.empty()) continue;
        const std::string_view blanks = Blanks(line);
        const char first = line[blanks.size()];
        if (first == '*' && blanks.size() % 2 == 1) continue; // Inside /* */
        if (!blanks.empty() && blanks[0] == '\t') {
            ++tabs;
            before = 0;
            continue;
        }
        if (!blanks.empty()) ++spaces;
        if (blanks.size() > before && blanks.size() - before <= 8) ++steps[blanks.size() - before];
        before = blanks.size();
    }
    if (tabs == 0 && spaces == 0) return std::nullopt;
    if (tabs > spaces) return Indent{false, usual.width};
    int best = 0;
    for (const int width : {2, 3, 4, 8}) {
        if (steps[width] > (best ? steps[best] : 0)) best = width;
    }
    return best ? Indent{true, best} : Indent{true, usual.width};
}

NextLine AfterEnter(std::string_view above, std::string_view rest, Writing writing, bool colon, const Indent& indent, bool lists) {
    NextLine next;
    if (writing == Writing::BBCode && lists) {
        const std::string_view blanks = Blanks(above), words = above.substr(blanks.size());
        if (words.starts_with("[*]")) {
            if (WithoutEnd(words.substr(3)).empty() && WithoutEnd(rest).empty()) next.endsList = true;
            else next.begin = std::string(blanks) + "[*]" + (words.size() > 3 && words[3] == ' ' ? " " : "");
            return next;
        }
    }
    if (lists && (writing == Writing::Markdown || writing == Writing::Repeated)) {
        const Marker marker = writing == Writing::Markdown ? MarkerOf(above) : RepeatedMarkerOf(above);
        if (marker.length > 0) {
            if (WithoutEnd(above.substr(marker.length)).empty() && WithoutEnd(rest).empty()) next.endsList = true;
            else next.begin = marker.next;
            return next;
        }
    }
    const std::string_view blanks = Blanks(above), words = WithoutEnd(above);
    next.begin = blanks;
    if (writing != Writing::Code || words.size() <= blanks.size()) return next;
    const char last = words.back();
    const std::size_t pair = std::string_view("{[(").find(last);
    if (pair == std::string_view::npos && !(colon && last == ':')) return next;
    next.begin += indent.One();
    const std::string_view after = rest.substr(Blanks(rest).size());
    if (pair != std::string_view::npos && after.starts_with("}])"[pair])) {
        next.splits = true;
        next.below = blanks;
    }
    return next;
}

std::string ToggleComment(std::string_view lines, std::string_view line, std::string_view open, std::string_view close) {
    std::vector<std::string_view> all;
    for (std::size_t begin = 0; begin <= lines.size();) {
        const std::size_t end = std::min(lines.find('\n', begin), lines.size());
        all.push_back(lines.substr(begin, end - begin));
        begin = end + 1;
    }
    std::string out;
    if (line.empty()) { // One pair of marks around everything.
        if (open.empty()) return std::string(lines);
        const std::string_view blanks = Blanks(lines), words = WithoutEnd(lines.substr(blanks.size()));
        const std::string_view tail = lines.substr(blanks.size() + words.size());
        out = blanks;
        if (words.size() >= open.size() + close.size() && words.starts_with(open) && words.ends_with(close)) {
            std::string_view inside = words.substr(open.size(), words.size() - open.size() - close.size());
            if (inside.starts_with(' ')) inside.remove_prefix(1);
            if (inside.ends_with(' ')) inside.remove_suffix(1);
            out += inside;
        } else {
            out.append(open).append(" ").append(words).append(" ").append(close);
        }
        return out.append(tail);
    }
    const std::string_view mark = WithoutEnd(line); // "rem " needs its space.
    std::size_t edge = std::string_view::npos;
    bool commented = true, any = false;
    for (const std::string_view each : all) {
        if (WithoutEnd(each).empty()) continue;
        any = true;
        edge = std::min(edge, Blanks(each).size());
        const std::string_view words = each.substr(Blanks(each).size());
        // A word such as rem must be one: "remove" is not commented out.
        const bool word = (mark.back() >= 'a' && mark.back() <= 'z');
        commented = commented && words.starts_with(mark) && (!word || words.size() == mark.size() || IsBlank(words[mark.size()]));
    }
    for (std::size_t i = 0; i < all.size(); ++i) {
        const std::string_view each = all[i];
        if (i) out += '\n';
        if (WithoutEnd(each).empty() && any) {
            out += each;
        } else if (any && commented) {
            const std::string_view blanks = Blanks(each);
            std::string_view words = each.substr(blanks.size() + mark.size());
            if (words.starts_with(' ')) words.remove_prefix(1);
            out.append(blanks).append(words);
        } else {
            const std::size_t at = any ? edge : Blanks(each).size();
            out.append(each.substr(0, at)).append(mark).append(" ").append(each.substr(at));
        }
    }
    return out;
}

} // namespace mdpp::editor
