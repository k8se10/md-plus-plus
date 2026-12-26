#include "prose.h"

#include <algorithm>
#include <vector>

namespace mdpp::editor {
namespace {

constexpr std::size_t kLongestTag = 4000, kLongestFormula = 300, kLongestLine = 20'000;

bool IsEol(char c) { return c == '\n' || c == '\r'; }
bool IsSpace(char c) { return c == ' ' || c == '\t' || IsEol(c); }
char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }
bool IsLetter(char c) { return Lower(c) >= 'a' && Lower(c) <= 'z'; }
bool IsUpper(char c) { return c >= 'A' && c <= 'Z'; }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }

bool SameWord(std::string_view a, std::string_view b) { return std::ranges::equal(a, b, {}, Lower, Lower); }

std::size_t FindWord(std::string_view text, std::string_view word, std::size_t from) { // In any case.
    for (; from + word.size() <= text.size(); ++from) {
        if (SameWord(text.substr(from, word.size()), word)) return from;
    }
    return std::string_view::npos;
}

class Mask {
public:
    explicit Mask(std::string_view text) : text_(text), out_(text) {}

    void Hide(std::size_t begin, std::size_t end) {
        for (std::size_t i = begin; i < std::min(end, out_.size()); ++i) if (!IsEol(out_[i])) out_[i] = ' ';
    }

    // From a "<" that begins a tag or comment. Returns where to go on; the same place if it is neither.
    std::size_t Tag(std::size_t at) {
        const auto rest = text_.substr(at);
        if (rest.starts_with("<!--")) {
            const std::size_t end = std::min(text_.find("-->", at + 4), text_.size());
            Hide(at, end + 3);
            return std::min(end + 3, text_.size());
        }
        if (rest.size() < 2 || !(IsLetter(rest[1]) || rest[1] == '/' || rest[1] == '!' || rest[1] == '?')) return at;
        const std::size_t end = rest.substr(0, kLongestTag).find('>');
        if (end == std::string_view::npos) return at;
        std::size_t to = at + end + 1;
        for (const std::string_view hides : {"script", "style", "code", "pre", "kbd", "math"}) {
            if (!SameWord(rest.substr(1, hides.size()), hides) || (rest.size() > hides.size() + 1 && IsLetter(rest[hides.size() + 1])) || rest[end - 1] == '/') continue;
            const std::size_t close = FindWord(text_, "</" + std::string(hides), to);
            to = close == std::string_view::npos ? text_.size() : std::min(text_.find('>', close), text_.size() - 1) + 1;
        }
        Hide(at, to);
        return to;
    }

    void Markup() { // What Markdown and HTML share.
        for (std::size_t at = 0; (at = text_.find('<', at)) != std::string_view::npos;) {
            const std::size_t to = Tag(at);
            at = to > at ? to : at + 1;
        }
    }

    void Markdown() {
        char fence = 0;
        std::size_t fenceSize = 0;
        bool settings = false; // Between two "---" at the very top.
        for (std::size_t begin = 0, end = 0; begin < text_.size(); begin = end + 1) {
            end = std::min(text_.find_first_of("\r\n", begin), text_.size());
            const std::string_view line = text_.substr(begin, end - begin);
            const std::size_t first = std::min(line.find_first_not_of(" \t>"), line.size());
            const std::string_view words = line.substr(first);
            if (begin == 0 && words == "---") { settings = text_.find("\n---", end) != std::string_view::npos; if (settings) continue; }
            if (settings) {
                settings = words != "---";
                Hide(begin, end);
                continue;
            }
            const std::size_t marks = words.empty() || (words[0] != '`' && words[0] != '~') ? 0 : std::min(words.find_first_not_of(words[0]), words.size());
            if (fenceSize) {
                Hide(begin, end);
                if (words.starts_with(fence) && marks >= fenceSize && marks == words.size()) fenceSize = 0;
                continue;
            }
            if (marks >= 3 && (words[0] == '~' || words.find('`', marks) == std::string_view::npos)) {
                fence = words[0], fenceSize = marks;
                Hide(begin, end);
                continue;
            }
            if (words.starts_with('[')) { // "[name]: address"
                if (const std::size_t close = words.find("]:"); close != std::string_view::npos && !words.starts_with("[^")) Hide(begin, end);
            }
        }
        // Several lines can belong to one piece of code or one tag.
        for (std::size_t at = 0; at < text_.size();) {
            const char c = text_[at];
            if (out_[at] == ' ') { // Hidden already.
                ++at;
            } else if (c == '\\') {
                at += 2;
            } else if (c == '`') {
                const std::size_t count = std::min(text_.find_first_not_of('`', at), text_.size()) - at;
                std::size_t end = at + count;
                for (std::size_t from = end;;) { // As many again, before the paragraph ends.
                    from = text_.find('`', from);
                    if (from == std::string_view::npos || EndsParagraph(end, from)) break;
                    const std::size_t next = std::min(text_.find_first_not_of('`', from), text_.size());
                    if (next - from == count) { end = next; break; }
                    from = next;
                }
                Hide(at, end);
                at = end;
            } else if (c == '<') {
                const std::size_t to = Tag(at);
                at = to > at ? to : at + 1;
            } else if (c == ']' && text_.substr(at + 1, 1) == "(") {
                int depth = 0;
                std::size_t end = at + 1;
                for (; end < text_.size() && !IsEol(text_[end]); ++end) {
                    if (text_[end] == '(') ++depth;
                    if (text_[end] == ')' && --depth == 0) break;
                }
                Hide(at, end + 1);
                at = end;
            } else if (c == '$') {
                const bool block = text_.substr(at + 1, 1) == "$";
                const std::size_t from = at + (block ? 2 : 1), close = text_.find(block ? "$$" : "$", from);
                const bool good = close != std::string_view::npos && close > from && (block ? !EndsParagraph(from, close) || close - from < 10 * kLongestFormula
                    : close - from < kLongestFormula && text_.substr(from, close - from).find_first_of("\r\n") == std::string_view::npos && !IsSpace(text_[from]) && !IsSpace(text_[close - 1]) && !(close + 1 < text_.size() && IsDigit(text_[close + 1])));
                if (good) Hide(at, close + (block ? 2 : 1));
                at = good ? close + (block ? 2 : 1) : from;
            } else {
                ++at;
            }
        }
    }

    void Styled(Highlight highlight) { // What the editor shows as marks, code or links.
        int state = 0;
        std::vector<unsigned char> styles;
        for (std::size_t begin = 0; begin < text_.size();) {
            const std::size_t end = std::min(text_.find_first_of("\r\n", begin), text_.size()), next = std::min(end + (text_.substr(end, 2) == "\r\n" ? 2 : 1), text_.size());
            const std::size_t nextEnd = std::min(text_.find_first_of("\r\n", next), text_.size()), size = std::min(end - begin, kLongestLine);
            styles.assign(size, 0);
            if (size > 0) state = StyleMarkupLine(highlight, text_.substr(begin, size), text_.substr(next, std::min(nextEnd - next, kLongestLine)), state, styles.data());
            for (std::size_t i = 0; i < size; ++i) if (styles[i] == kMark || styles[i] == kCode || styles[i] == kComment) Hide(begin + i, begin + i + 1);
            Hide(begin + size, end);
            begin = next;
        }
    }

    // Addresses, names of files, @people, :emoji:, and words with figures or capitals inside.
    void Names() {
        for (std::size_t begin = 0; begin < text_.size();) {
            if (IsSpace(out_[begin])) {
                ++begin;
                continue;
            }
            std::size_t end = begin;
            while (end < text_.size() && !IsSpace(out_[end])) ++end;
            const std::string_view word = text_.substr(begin, end - begin);
            const bool address = word.find("://") != std::string_view::npos || word.starts_with("www.") || word.find('@') != std::string_view::npos || word.find('\\') != std::string_view::npos;
            if (address) Hide(begin, end);
            else for (std::size_t from = begin; from < end;) { // Its parts: "and/or" is two words, "file.txt" one name.
                const auto part = [](char c) { return IsLetter(c) || IsDigit(c) || c == '_' || c == '\'' || static_cast<unsigned char>(c) >= 0x80; };
                if (!part(text_[from])) { ++from; continue; }
                std::size_t to = from;
                while (to < end && (part(text_[to]) || (text_[to] == '.' && to + 1 < end && part(text_[to + 1])))) ++to;
                const std::string_view name = text_.substr(from, to - from);
                const bool inside = std::ranges::any_of(name, [](char c) { return IsDigit(c) || c == '_' || c == '.'; });
                bool capitals = false;
                for (std::size_t i = 1; i < name.size(); ++i) capitals = capitals || (IsUpper(name[i]) && name[i - 1] != '\'');
                const bool emoji = from > begin && text_[from - 1] == ':' && to < end && text_[to] == ':', entity = from > begin && text_[from - 1] == '&' && to < end && text_[to] == ';';
                const bool tag = from > begin && text_[from - 1] == '#';
                if (inside || capitals || emoji || entity || tag) Hide(from, to);
                from = to;
            }
            begin = end;
        }
    }

    std::string Take() { return std::move(out_); }

private:
    bool EndsParagraph(std::size_t from, std::size_t to) const { // A blank line lies between.
        bool blank = false;
        for (std::size_t i = from; i < to; ++i) {
            if (text_[i] == '\n' || (text_[i] == '\r' && text_.substr(i + 1, 1) != "\n")) {
                if (blank) return true;
                blank = true;
            } else if (text_[i] != ' ' && text_[i] != '\t' && text_[i] != '\r') {
                blank = false;
            }
        }
        return false;
    }

    std::string_view text_;
    std::string out_;
};

} // namespace

bool HasProse(Highlight highlight) { return highlight != Highlight::Code && highlight != Highlight::Rtf; }

std::string OnlyProse(std::string_view text, Highlight highlight) {
    if (!HasProse(highlight)) return std::string(text.size(), ' ');
    Mask mask(text);
    if (highlight == Highlight::Markdown) mask.Markdown();
    else if (highlight == Highlight::Html) mask.Markup();
    else if (highlight != Highlight::None) mask.Styled(highlight);
    mask.Names();
    return mask.Take();
}

Counted CountWords(std::string_view text, Highlight highlight) {
    Mask mask(text);
    if (highlight == Highlight::Markdown) mask.Markdown();
    else if (highlight == Highlight::Html) mask.Markup();
    else if (HasProse(highlight) && highlight != Highlight::None) mask.Styled(highlight);
    const std::string read = mask.Take();
    Counted count;
    bool inWord = false, space = true, blank = true; // The last letter was a space; nothing yet in this paragraph.
    int lineEnds = 0;
    for (std::size_t i = 0; i < read.size();) {
        const auto lead = static_cast<unsigned char>(read[i]);
        const std::size_t size = std::min<std::size_t>(lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4, read.size() - i);
        unsigned code = lead < 0x80 ? lead : lead < 0xE0 ? lead & 0x1Fu : lead < 0xF0 ? lead & 0x0Fu : lead & 0x07u;
        for (std::size_t j = 1; j < size; ++j) code = code << 6 | (static_cast<unsigned char>(read[i + j]) & 0x3Fu);
        const char c = read[i], next = i + size < read.size() ? read[i + size] : ' ';
        i += size;
        if (size == 1 && IsSpace(c)) {
            if (c == '\n' || (c == '\r' && next != '\n')) ++lineEnds;
            if (lineEnds >= 2) blank = true;
            if (!space) ++count.withSpaces; // Several in a row are read as one.
            space = true;
            inWord = false;
            continue;
        }
        space = false;
        lineEnds = 0;
        ++count.letters;
        ++count.withSpaces;
        // Chinese and Japanese have no spaces between words, so each of their letters counts.
        const bool alone = (code >= 0x2E80 && code < 0x3000) || (code >= 0x3040 && code < 0x3100) || (code >= 0x3400 && code < 0xA000) || (code >= 0xF900 && code < 0xFB00) || (code >= 0x20000 && code < 0x32000);
        const bool word = IsLetter(c) || IsDigit(c) || (code >= 0xC0 && !(code >= 0x2000 && code < 0x2C00) && !(code >= 0x3000 && code < 0x3040));
        const bool joins = inWord && (c == '\'' || c == '-' || c == '.' || c == ',' || c == '_' || code == 0x2019) && (IsLetter(next) || IsDigit(next) || static_cast<unsigned char>(next) >= 0x80);
        if (alone || (word && !inWord)) {
            ++count.words;
            if (blank) ++count.paragraphs;
            blank = false;
        }
        inWord = !alone && (word || joins);
    }
    if (space && count.withSpaces > 0 && count.withSpaces > count.letters) --count.withSpaces; // One at the end is no letter.
    return count;
}

} // namespace mdpp::editor
