// SPDX-License-Identifier: MIT
#include "mixed.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <map>
#include <utility>

#include "../markdown/gfm.h"
#include "../markdown/math.h"
#include "../mdp/data_block.h"

namespace mdpp::convert {
namespace {

using markdown::Range;
using std::string_view;
constexpr std::size_t kNone = string_view::npos;
constexpr std::array<string_view, kMarkups> kNames = {"markdown", "bbcode", "textile", "wiki", "rst"};
constexpr string_view kOpen = "<!--mdp ", kClose = "<!--/mdp-->", kEnd = "-->";
constexpr char kTokenOpens = '\x02', kTokenCloses = '\x03'; // Stands for a part that a reader must not touch.

unsigned Bit(Markup language) { return 1u << static_cast<unsigned>(language); }
bool IsWord(char c) { return isalnum(static_cast<unsigned char>(c)) || static_cast<unsigned char>(c) >= 0x80; }
bool IsLetter(char c) { return isalpha(static_cast<unsigned char>(c)) != 0; }
bool IsBlank(char c) { return c == ' ' || c == '\t'; }
bool IsEol(char c) { return c == '\n' || c == '\r'; }
bool Has(string_view text, char c) { return text.find(c) != kNone; }

// Sorted ranges that do not overlap.
bool Inside(const std::vector<Range>& ranges, std::size_t at) {
    const auto after = std::ranges::upper_bound(ranges, at, {}, &Range::begin);
    return after != ranges.begin() && at < std::prev(after)->end;
}

void Settle(std::vector<Range>& ranges) {
    std::ranges::sort(ranges, {}, &Range::begin);
    std::vector<Range> joined;
    for (const Range& range : ranges) {
        if (!joined.empty() && range.begin < joined.back().end) joined.back().end = std::max(joined.back().end, range.end);
        else joined.push_back(range);
    }
    ranges = std::move(joined);
}

struct Mark {
    std::size_t begin = 0, end = 0;
    bool closing = false;
    std::optional<Markup> language;
};

// The text without its MDP marks, which hide how a line starts, and where each byte was.
class Plain {
public:
    explicit Plain(string_view text) {
        const markdown::CodeMap map = markdown::MapCode(text);
        for (std::size_t at = 0; (at = text.find("<!--", at)) != kNone;) {
            Mark mark{at, at, text.substr(at).starts_with(kClose), {}};
            if (mark.closing) {
                mark.end = at + kClose.size();
            } else {
                const string_view rest = text.substr(at, 1000);
                const std::size_t end = rest.starts_with(kOpen) ? rest.find_first_of("\r\n`<", 1) : 0;
                const std::size_t close = rest.starts_with(kOpen) ? rest.substr(0, end).find(kEnd) : kNone;
                if (close == kNone) {
                    at += 4;
                    continue;
                }
                mark.end = at + close + kEnd.size();
                const auto attributes = mdp::ParseAttributes(rest.substr(kOpen.size(), close - kOpen.size()));
                if (const auto found = attributes.find("markup"); found != attributes.end()) mark.language = MarkupNamed(found->second);
            }
            if (!map.IsCode(at)) marks.push_back(mark);
            at = mark.end;
        }
        std::size_t from = 0;
        for (const Mark& mark : marks) {
            this->text.append(text, from, mark.begin - from);
            cuts_.push_back({this->text.size(), mark.end - mark.begin + (cuts_.empty() ? 0 : cuts_.back().second)});
            from = mark.end;
        }
        this->text.append(text, from);
    }

    // Where the byte at a place in the plain text was.
    std::size_t Source(std::size_t at) const {
        const auto after = std::ranges::upper_bound(cuts_, at, {}, &std::pair<std::size_t, std::size_t>::first);
        return after == cuts_.begin() ? at : at + std::prev(after)->second;
    }
    // The other way round; a place inside a mark counts as the one after it.
    std::size_t Here(std::size_t source) const {
        std::size_t removed = 0;
        const auto after = std::ranges::upper_bound(marks, source, {}, &Mark::end);
        if (after != marks.begin()) removed = cuts_[static_cast<std::size_t>(after - marks.begin()) - 1].second;
        return (after != marks.end() && source > after->begin ? after->begin : source) - removed;
    }

    std::string text;
    std::vector<Mark> marks;

private:
    std::vector<std::pair<std::size_t, std::size_t>> cuts_;
};

// Where something comes next. Remembered, because looking again from every mark that
// has no partner takes minutes on a large file.
class Ahead {
public:
    Ahead(string_view text, string_view wanted) : text_(text), wanted_(wanted) {}
    // From a place on, but not past end. Places must not go back.
    std::size_t Find(std::size_t from, std::size_t end) {
        if (!looked_ || (at_ != kNone && at_ < from)) at_ = text_.find(wanted_, from);
        looked_ = true;
        return at_ == kNone || at_ + wanted_.size() > end ? kNone : at_;
    }

private:
    string_view text_, wanted_;
    std::size_t at_ = 0;
    bool looked_ = false;
};

struct Line {
    std::size_t begin = 0, end = 0; // Without its quote marks and indentation, and without the line break.
    std::size_t start = 0;          // With them.
    std::size_t paragraph = 0;      // Counts up at every blank line.
    bool blank = false;
    bool html = false; // Raw HTML, where Markdown does not work, so neither do the others.
};

// Code, and formulas, in which "_" and "^" are not marks either.
markdown::CodeMap NotWords(string_view text) {
    markdown::CodeMap map = markdown::MapCode(text);
    const std::vector<markdown::Formula> formulas = markdown::FindFormulas(text, map);
    for (const markdown::Formula& each : formulas) map.code.push_back(each.range);
    if (!formulas.empty()) std::ranges::sort(map.code, {}, &markdown::Range::begin);
    return map;
}

class Finder {
public:
    explicit Finder(const Plain& plain) : text_(plain.text), code_(NotWords(plain.text)) {
        Split();
        Block();
        for (const auto& [range, language] : Chosen(plain)) {
            closed_.push_back(range);
            Sign(language, range.begin);
        }
        Settle(closed_);
    }

    std::vector<MixedPart> Find() {
        for (const Stretch& each : FindBBCode(text_, [&](std::size_t at) { return Closed(at) || code_.IsCode(at) || (at > 0 && text_[at - 1] == '\\'); })) {
            Add(Markup::BBCode, each.begin, each.end, false, each.verbatim);
            if (each.verbatim) closed_.push_back({each.begin, each.end});
        }
        Settle(closed_);
        for (std::size_t i = 0; i < lines_.size();) i = Lines(i);
        for (const Line& line : lines_) {
            if (!line.blank && !line.html) Words(line);
        }
        for (auto& signs : signs_) std::ranges::sort(signs);
        for (MixedPart& part : parts_) Decide(part);
        std::ranges::sort(parts_, [](const MixedPart& a, const MixedPart& b) { return a.begin != b.begin ? a.begin < b.begin : a.end > b.end; });
        // One that starts inside another and ends outside it is only text.
        std::vector<MixedPart> kept;
        std::vector<std::size_t> around;
        for (const MixedPart& part : parts_) {
            while (!around.empty() && kept[around.back()].end <= part.begin) around.pop_back();
            if (!around.empty()) {
                const MixedPart& outer = kept[around.back()];
                // The outer one's reader understands its own language.
                if (part.end > outer.end || outer.verbatim || (outer.language != Markup::Markdown && (part.could & Bit(outer.language)))) continue;
            }
            around.push_back(kept.size());
            kept.push_back(part);
        }
        return kept;
    }

private:
    static std::vector<std::pair<Range, Markup>> Chosen(const Plain& plain) {
        std::vector<std::pair<Range, Markup>> chosen;
        std::vector<const Mark*> open;
        const auto add = [&](const Mark& mark, std::size_t end) {
            if (mark.language) chosen.push_back({{plain.Here(mark.end), end}, *mark.language});
        };
        for (const Mark& mark : plain.marks) {
            if (!mark.closing) {
                open.push_back(&mark);
            } else if (!open.empty()) {
                add(*open.back(), plain.Here(mark.begin));
                open.pop_back();
            }
        }
        for (const Mark* mark : open) add(*mark, plain.text.size());
        return chosen;
    }

    bool Closed(std::size_t at) const { return Inside(closed_, at); }
    void Sign(Markup language, std::size_t at) { signs_[static_cast<std::size_t>(language)].push_back(at); }

    void Add(Markup language, std::size_t begin, std::size_t end, bool lines = false, bool verbatim = false) {
        parts_.push_back({begin, end, language, Bit(language), false, false, lines, verbatim});
        Sign(language, begin);
    }
    void Ask(unsigned others, std::size_t begin, std::size_t end, bool lines = false) { parts_.push_back({begin, end, Markup::Markdown, others | Bit(Markup::Markdown), false, false, lines}); }

    void Split() {
        static constexpr string_view kBlocks[] = {"address", "article", "aside", "blockquote", "body", "center", "details", "dialog", "dd", "dir", "div", "dl", "dt", "fieldset", "figcaption",
                                                  "figure", "footer", "form", "h1", "h2", "h3", "h4", "h5", "h6", "head", "header", "hr", "html", "iframe", "li", "link", "main", "menu", "nav",
                                                  "ol", "optgroup", "option", "p", "param", "section", "summary", "table", "tbody", "td", "tfoot", "th", "thead", "title", "tr", "ul"};
        std::size_t paragraph = 0;
        bool html = false;
        for (std::size_t at = 0; at < text_.size();) {
            Line line;
            line.start = at;
            line.end = std::min(text_.find_first_of("\r\n", at), text_.size());
            line.begin = std::min(text_.find_first_not_of(" \t>", at), line.end);
            line.blank = line.begin == line.end;
            if (line.blank) ++paragraph, html = false;
            line.paragraph = paragraph;
            const string_view words = text_.substr(line.begin, line.end - line.begin);
            if (!html && words.size() > 1 && words[0] == '<') {
                const std::size_t from = words[1] == '/' ? 2 : 1;
                std::size_t to = from;
                while (to < words.size() && isalnum(static_cast<unsigned char>(words[to]))) ++to;
                const std::string name = Lower(words.substr(from, to - from));
                const bool starts = std::ranges::find(kBlocks, name) != std::end(kBlocks);
                const bool alone = !name.empty() && !Has(words, ':') && words.find('>') == words.find_last_not_of(" \t");
                html = starts || alone;
            }
            line.html = html;
            lines_.push_back(line);
            at = line.end + (text_.substr(line.end, 2) == "\r\n" ? 2 : 1);
        }
    }

    // Where nothing starts: HTML's own parts and addresses.
    void Block() {
        static constexpr string_view kVerbatim[] = {"script", "style", "pre", "code", "textarea", "svg", "math", "title", "xmp"};
        for (std::size_t at = 0; (at = text_.find('<', at)) != kNone;) {
            const string_view rest = text_.substr(at);
            if (code_.IsCode(at) || rest.size() < 3) {
                ++at;
                continue;
            }
            std::size_t end = kNone;
            if (rest.starts_with("<!--")) {
                end = rest.find(kEnd, 4);
                end = end == kNone ? rest.size() : end + kEnd.size();
            } else if (IsLetter(rest[1]) || rest[1] == '/') {
                end = rest.substr(0, 2000).find('>');
                if (end != kNone) ++end;
                for (const string_view name : kVerbatim) {
                    if (end == kNone || Lower(rest.substr(1, name.size())) != name || IsWord(rest[1 + name.size()])) continue;
                    std::size_t close = end;
                    while ((close = rest.find("</", close)) != kNone && Lower(rest.substr(close + 2, name.size())) != name) close += 2;
                    end = close == kNone ? rest.size() : std::min(rest.find('>', close), rest.size() - 1) + 1;
                }
            }
            if (end != kNone) closed_.push_back({at, at + end});
            at += end == kNone ? 1 : end;
        }
        for (const char* scheme : {"http://", "https://", "mailto:", "mdp:"}) {
            for (std::size_t at = 0; (at = text_.find(scheme, at)) != kNone;) {
                const std::size_t end = std::min(text_.find_first_of(" \t\r\n<>\"'[]|(){}", at), text_.size());
                closed_.push_back({at, end});
                at = std::max(end, at + 1);
            }
        }
        // A link's address: [words](address)
        for (std::size_t at = 0, end = 0; (at = text_.find("](", at)) != kNone; at += 2) {
            if (end != kNone && end <= at) end = text_.find_first_of(")\r\n", at);
            if (code_.IsCode(at) || end == kNone || text_[end] != ')') continue;
            closed_.push_back({at + 1, end + 1});
            if (!Has(text_.substr(at + 2, end - at - 2), ' ') || Has(text_.substr(at, end - at), '"')) Sign(Markup::Markdown, at);
        }
        for (const auto& fence : code_.fences) Sign(Markup::Markdown, fence.range.begin);
        for (std::size_t at = 0; (at = text_.find("~~", at)) != kNone; at += 2) {
            const std::size_t end = text_.find("~~", at + 2);
            if (end == kNone) break;
            if (!code_.IsCode(at) && !Has(text_.substr(at, end - at), '\n')) Sign(Markup::Markdown, at);
            at = end;
        }
        Settle(closed_);
    }

    string_view Words(std::size_t line) const { return text_.substr(lines_[line].begin, lines_[line].end - lines_[line].begin); }
    bool Usable(std::size_t line) const { return line < lines_.size() && !lines_[line].blank && !lines_[line].html && !Closed(lines_[line].begin) && !code_.IsCode(lines_[line].begin); }

    // What takes whole lines. Returns the line to go on with.
    std::size_t Lines(std::size_t at) {
        if (!Usable(at)) return at + 1;
        const string_view words = Words(at);
        const auto run = [&](auto belongs) {
            std::size_t end = at + 1;
            while (Usable(end) && belongs(Words(end))) ++end;
            return end;
        };
        const auto last = [&](std::size_t end) { return lines_[end - 1].end; };
        const std::size_t begin = lines_[at].begin;

        if (words.starts_with("- [ ] ") || words.starts_with("- [x] ")) Sign(Markup::Markdown, begin);
        // Textile: h2. Title
        if (StartsTextileBlock(words) && !words.starts_with("fn") && !words.starts_with("pre")) {
            const bool heading = words[0] == 'h', plain = words.starts_with("p. ");
            const std::size_t end = heading ? at + 1 : run([](string_view) { return true; });
            if (plain) Ask(Bit(Markup::Textile), begin, last(end), true);
            else Add(Markup::Textile, begin, last(end), true, words.starts_with("bc"));
            return end;
        }
        // MediaWiki: == Title ==
        if (words[0] == '=') {
            const string_view title = Trim(words);
            const std::size_t marks = std::min(title.find_first_not_of('='), title.size()), back = title.size() - 1 - std::min(title.find_last_not_of('='), title.size() - 1);
            if (marks < title.size() && marks == back && marks <= 6) {
                if (marks > 2 || (marks == 2 && title[marks] == ' ')) Add(Markup::MediaWiki, begin, last(at + 1), true);
                else Ask(Bit(Markup::MediaWiki), begin, last(at + 1), true);
                return at + 1;
            }
        }
        if (words.starts_with("{|")) {
            constexpr std::size_t kLongest = 5000;
            tableEnd_ = std::max(tableEnd_, at + 1); // Kept, so that many tables without an end stay quick.
            while (tableEnd_ < lines_.size() && !Words(tableEnd_).starts_with("|}")) ++tableEnd_;
            const std::size_t end = tableEnd_;
            if (end < lines_.size() && end - at <= kLongest) {
                Add(Markup::MediaWiki, begin, last(end + 1), true);
                return end + 1;
            }
        }
        // reStructuredText: ".. note::" and the indented lines below it.
        if (words.starts_with(".. ")) {
            const std::size_t name = std::min(words.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_:", 3), words.size());
            const std::size_t colons = words.find("::", 3);
            if (colons != kNone && colons > 3 && colons < name) {
                const std::size_t indent = begin - lines_[at].start;
                std::size_t end = at + 1;
                for (std::size_t next = end; next < lines_.size(); ++next) {
                    if (lines_[next].blank) continue;
                    if (lines_[next].begin - lines_[next].start <= indent) break;
                    end = next + 1;
                }
                Add(Markup::ReStructuredText, begin, last(end), true, colons == words.find("::") && (words.substr(3, colons - 3) == "code" || words.substr(3, colons - 3) == "code-block"));
                return end;
            }
        }
        if (words[0] == '|') {
            const auto row = [](string_view line) { return line[0] == '|' && Trim(line).size() > 2 && Trim(line).ends_with('|'); };
            const std::size_t end = run(row);
            const bool drawn = end > at + 1 && Words(at + 1).find_first_not_of("|-: \t") == kNone; // Markdown's own.
            if (drawn) Sign(Markup::Markdown, begin);
            else if (words.starts_with("|_. ")) Add(Markup::Textile, begin, last(end), true);
            else if (row(words)) Ask(Bit(Markup::Textile), begin, last(end), true);
            return end;
        }
        if (words[0] == '#' || words[0] == '*') {
            const auto marks = [](string_view line) {
                const std::size_t count = std::min(line.find_first_not_of("#*"), line.size());
                return count > 0 && count < line.size() && line[count] == ' ' ? count : 0;
            };
            if (marks(words)) {
                const std::size_t end = run(marks);
                bool conflict = false;
                for (std::size_t i = at; i < end; ++i) conflict = conflict || Words(i)[0] == '#' || marks(Words(i)) > 1;
                // One alone is a title, and says that this is Markdown.
                if (end == at + 1 && words[0] == '#') Sign(Markup::Markdown, begin);
                else if (conflict) Ask(Bit(Markup::Textile) | Bit(Markup::MediaWiki), begin, last(end), true);
                return end;
            }
        }
        if (words[0] == ':' || words[0] == ';') {
            const auto item = [](string_view line) { return line.size() > 2 && (line[0] == ':' || line[0] == ';') && (line[1] == ' ' || line[1] == ':') && line.substr(0, 3) != ":::"; };
            if (item(words)) {
                const std::size_t end = run(item);
                Ask(Bit(Markup::MediaWiki), begin, last(end), true);
                return end;
            }
        }
        return at + 1;
    }

    // What stands between words.
    void Words(const Line& line) {
        std::string hopeless; // Marks without a partner ahead on this line.
        partners_.clear();
        loneTicks_.clear();
        quotes_.fill({});
        for (std::size_t i = line.begin; i < line.end;) {
            const char c = text_[i];
            if (!Has("'[\"!%:`*_-+^?@~\\", c) || Closed(i)) {
                ++i;
                continue;
            }
            if (c == '\\') { // The next character is only itself.
                i += 2;
                continue;
            }
            const string_view rest = text_.substr(i, line.end - i);
            const bool starts = i == line.begin || !IsWord(text_[i - 1]);
            if (InCodeBlock(line, i)) return;
            if (c == '`' || (c == ':' && starts)) {
                i = Role(rest, i);
                continue;
            }
            if (code_.IsCode(i)) {
                ++i;
                continue;
            }
            i += c == '\'' ? Quotes(rest, i) : c == '[' ? Brackets(rest, i) : !starts && c != '^' && c != '~' ? 1 : c == '"' || c == '!' || c == '%' ? TextileOnly(rest, i) : Pair(rest, i, hopeless);
        }
    }

    // A code span starts with its mark; anything else in code is inside a block of it.
    bool InCodeBlock(const Line& line, std::size_t i) const {
        constexpr std::size_t kIndented = 4;
        const auto after = std::ranges::upper_bound(code_.code, i, {}, &Range::begin);
        if (after == code_.code.begin() || i >= std::prev(after)->end) return false;
        return std::prev(after)->begin < line.begin || line.begin - line.start >= kIndented;
    }

    // reStructuredText: `words <address>`_ and :sup:`2`. Returns where to go on.
    std::size_t Role(string_view rest, std::size_t i) {
        static constexpr string_view kRoles[] = {"any", "attr", "class", "code", "data", "doc", "emphasis", "exc", "file", "func", "guilabel", "kbd", "math", "menuselection", "meth", "mod", "numref",
                                                 "obj", "option", "py", "ref", "samp", "strong", "sub", "subscript", "sup", "superscript", "term", "title"};
        std::size_t tick = 0;
        if (rest[0] == ':') {
            tick = rest.find(':', 1);
            if (tick == kNone || tick + 1 >= rest.size() || rest[tick + 1] != '`' || std::ranges::find(kRoles, rest.substr(1, tick - 1)) == std::end(kRoles)) return i + 1;
            ++tick;
        }
        const std::size_t run = std::min(rest.find_first_not_of('`', tick), rest.size()) - tick;
        if (std::ranges::find(loneTicks_, run) != loneTicks_.end()) return i + tick + run;
        const std::string mark(run, '`');
        std::size_t end = rest.find(mark, tick + run);
        while (end != kNone && end + run < rest.size() && rest[end + run] == '`') { // A longer run is not the end.
            const std::size_t next = rest.find_first_not_of('`', end);
            end = next == kNone ? kNone : rest.find(mark, next);
        }
        if (end == kNone) {
            loneTicks_.push_back(run);
            return i + tick + run;
        }
        const std::size_t after = end + run;
        if (run != 1 || end == tick + 1) return i + after;
        if (tick) {
            Add(Markup::ReStructuredText, i, i + after);
            return i + after;
        }
        const std::size_t lines = rest.substr(after).starts_with("__") ? 2 : rest.substr(after).starts_with("_") ? 1 : 0;
        if (lines && (after + lines == rest.size() || !IsWord(rest[after + lines]))) {
            Add(Markup::ReStructuredText, i, i + after + lines);
            return i + after + lines;
        }
        Ask(Bit(Markup::ReStructuredText), i, i + after);
        return i + after;
    }

    std::size_t Quotes(string_view rest, std::size_t i) { // MediaWiki: '''bold'''
        const std::size_t count = std::min(rest.find_first_not_of('\''), rest.size());
        if ((count != 2 && count != 3 && count != 5) || count == rest.size() || rest[count] == ' ') return count;
        auto& [looked, partner] = quotes_[count];
        if (looked && partner == kNone) return count;
        for (std::size_t end = looked && partner > i + count ? partner - i : count; (end = rest.find("''", end)) != kNone;) {
            const std::size_t closing = std::min(rest.find_first_not_of('\'', end), rest.size()) - end;
            if (closing == count || (count == 5 && closing == 3) || (closing == 5 && count != 5)) {
                const std::size_t length = end + (closing == 5 ? count : closing);
                looked = true, partner = i + end;
                if (closing != count) return count; // Marks that cross; too unclear to touch.
                Add(Markup::MediaWiki, i, i + length);
                return count;
            }
            end += closing;
        }
        looked = true, partner = kNone;
        return count;
    }

    std::size_t Brackets(string_view rest, std::size_t i) {
        if (rest.starts_with("[[")) {
            const std::size_t closes = doubles_.Find(i + 2, i + rest.size()), end = closes - i;
            if (closes == kNone || end == 2 || Has(rest.substr(2, end - 2), '[') || (i > 0 && text_[i - 1] == '!') || rest.substr(end + 2).starts_with('(')) return 2;
            const string_view target = rest.substr(2, end - 2);
            if (Has(target, '|') || target.starts_with("File:") || target.starts_with("Category:")) Add(Markup::MediaWiki, i, i + end + 2);
            else Ask(Bit(Markup::MediaWiki), i, i + end + 2);
            return end + 2;
        }
        if (rest.starts_with("[http://") || rest.starts_with("[https://") || rest.starts_with("[mailto:")) {
            const std::size_t closes = singles_.Find(i, i + rest.size()), end = closes - i;
            if (closes != kNone && Has(rest.substr(0, end), ' ') && !rest.substr(end + 1).starts_with('(') && !rest.substr(end + 1).starts_with('[')) {
                Add(Markup::MediaWiki, i, i + end + 1);
                return end + 1;
            }
        }
        return 1;
    }

    std::size_t TextileOnly(string_view rest, std::size_t i) {
        if (rest[0] == '"') { // "words":address
            const std::size_t end = rest.find('"', 1);
            if (end == kNone) return rest.size() > 1 ? 1 : rest.size();
            if (end == 1 || !rest.substr(end).starts_with("\":")) return 1;
            const string_view address = rest.substr(end + 2);
            const bool known = std::ranges::any_of(std::array<string_view, 7>{"http://", "https://", "mailto:", "/", "#", "./", "../"}, [&](string_view start) { return address.starts_with(start); });
            if (!known) return 1;
            std::size_t stop = std::min(address.find_first_of(" \t<>\"|"), address.size());
            while (stop > 0 && Has(".,;:!?)", address[stop - 1])) --stop;
            if (stop == 0) return 1;
            Add(Markup::Textile, i, i + end + 2 + stop);
            return end + 2 + stop;
        }
        if (rest[0] == '!') { // !picture.png!
            const std::size_t end = rest.find('!', 1);
            if (end == kNone || end == 1) return 1;
            string_view address = rest.substr(1, end - 1);
            address = address.substr(0, address.find('('));
            const std::string lower = Lower(address);
            const bool picture = std::ranges::any_of(std::array<string_view, 6>{".png", ".jpg", ".jpeg", ".gif", ".svg", ".webp"}, [&](string_view type) { return lower.ends_with(type); });
            if (!picture || Has(address, ' ') || Has(address, '[')) return 1;
            Add(Markup::Textile, i, i + end + 1);
            return end + 1;
        }
        const std::size_t closes = rest.starts_with("%{") ? braces_.Find(i, i + rest.size()) : kNone, brace = closes == kNone ? kNone : closes - i;
        const std::size_t end = brace == kNone ? kNone : rest.find('%', brace + 2);
        if (end == kNone || !Has(rest.substr(0, brace), ':')) return 1;
        Add(Markup::Textile, i, i + end + 1); // %{color:red}words%
        return brace + 1;
    }

    // Marks around words that Textile reads in its own way.
    std::size_t Pair(string_view rest, std::size_t i, std::string& hopeless) {
        const std::size_t count = std::min(rest.find_first_not_of(rest[0]), rest.size());
        const std::size_t wanted = rest[0] == '?' ? 2 : 1;
        if (count == rest.size() || rest[count] == ' ' || Has(hopeless, rest[0])) return count;
        const bool same = rest[0] == '_' && count == 1; // Italic in both.
        if ((count != wanted && !(rest[0] == '_' && count == 2)) || same) return count;
        const string_view mark = rest.substr(0, count);
        const auto found = [&](std::size_t end) { // What closes this one also closes those between.
            partners_[rest[0]] = i + end;
            Ask(Bit(Markup::Textile), i, i + end + count);
            return rest[0] == '@' ? end + count : count;
        };
        if (const auto known = partners_.find(rest[0]); known != partners_.end() && known->second > i + count) return found(known->second - i);
        for (std::size_t end = count; (end = rest.find(mark, end + 1)) != kNone;) {
            const std::size_t closing = std::min(rest.find_first_not_of(rest[0], end), rest.size()) - end;
            const bool closes = closing == count && rest[end - 1] != ' ' && (end + count == rest.size() || !IsWord(rest[end + count]) || rest[0] == '^' || rest[0] == '~');
            if (closes && !Closed(i + end) && !code_.IsCode(i + end)) return found(end);
            end += closing - 1;
        }
        hopeless += rest[0];
        return count;
    }

    // The nearest clear sign of a language decides: on the same line, else in the same
    // paragraph, else in the ones beside it, else what the document has most of.
    void Decide(MixedPart& part) {
        if (part.could == Bit(part.language)) return;
        const auto line = [&](std::size_t at) { return static_cast<std::size_t>(std::ranges::upper_bound(lines_, at, {}, &Line::start) - lines_.begin()) - 1; };
        const std::size_t first = line(part.begin), last = line(part.end - 1);
        std::array<std::pair<int, std::size_t>, kMarkups> near{};
        near.fill({4, 0}); // How far, first by kind and then in bytes.
        for (std::size_t i = 0; i < kMarkups; ++i) {
            const std::vector<std::size_t>& signs = signs_[i];
            if (!(part.could & (1u << i)) || signs.empty()) continue;
            near[i] = {3, 0};
            const auto look = [&](std::size_t at) {
                const std::size_t where = line(at), paragraph = lines_[where].paragraph;
                const std::size_t apart = paragraph < lines_[first].paragraph ? lines_[first].paragraph - paragraph : paragraph > lines_[last].paragraph ? paragraph - lines_[last].paragraph : 0;
                if (apart > 1) return;
                near[i] = std::min(near[i], std::pair(where >= first && where <= last ? 0 : apart == 0 ? 1 : 2, at < part.begin ? part.begin - at : at - part.begin));
            };
            const auto after = std::ranges::lower_bound(signs, part.begin);
            if (after != signs.end()) look(*after);
            if (after != signs.begin()) look(*std::prev(after));
        }
        std::size_t best = 0;
        for (std::size_t i = 1; i < kMarkups; ++i) {
            if (near[i] < near[best]) best = i;
        }
        const auto& markdown = signs_[0];
        if (near[best].first == 3) { // Nothing is near.
            for (std::size_t i = 1; i < kMarkups; ++i) {
                if (near[i].first == 3 && signs_[i].size() > signs_[best].size()) best = i;
            }
            if (best && signs_[best].size() <= markdown.size()) best = 0;
        }
        part.language = near[best].first == 4 ? Markup::Markdown : static_cast<Markup>(best);
        part.guessed = part.language != Markup::Markdown;
        for (std::size_t i = 1; i < kMarkups; ++i) part.guessed = part.guessed || near[i].first < 3;
    }

    string_view text_;
    markdown::CodeMap code_;
    std::vector<Line> lines_;
    std::size_t tableEnd_ = 0; // The line of the next "|}".
    Ahead doubles_{text_, "]]"}, singles_{text_, "]"}, braces_{text_, "}"};
    // On the line being read: where a mark's partner is, and which have none.
    std::map<char, std::size_t> partners_;
    std::vector<std::size_t> loneTicks_;
    std::array<std::pair<bool, std::size_t>, 6> quotes_{}; // By length: whether it was looked for, and where it is.
    std::vector<Range> closed_; // Where nothing starts.
    std::array<std::vector<std::size_t>, kMarkups> signs_; // Where each language is clearly used.
    std::vector<MixedPart> parts_;
};

struct Found {
    std::vector<MixedPart> parts; // In the source.
    std::vector<Range> whole;     // Marks, tags and code, which readers must not touch. In the source, sorted.
    std::vector<Range> marks;
};

Found FindAll(string_view text) {
    Found found;
    if (Has(text, kTokenOpens)) return found;
    const Plain plain(text);
    found.parts = Finder(plain).Find();
    for (MixedPart& part : found.parts) {
        part.end = plain.Source(part.end - 1) + 1;
        part.begin = plain.Source(part.begin);
    }
    std::vector<const Mark*> open;
    const auto add = [&](const Mark& mark, std::size_t end) {
        if (mark.language) found.parts.push_back({mark.begin, end, *mark.language, Bit(*mark.language), false, true, false, true});
    };
    for (const Mark& mark : plain.marks) {
        found.marks.push_back({mark.begin, mark.end});
        if (!mark.closing) {
            open.push_back(&mark);
        } else if (!open.empty()) {
            add(*open.back(), mark.end);
            open.pop_back();
        }
    }
    for (const Mark* mark : open) add(*mark, text.size());
    std::ranges::sort(found.parts, [](const MixedPart& a, const MixedPart& b) { return a.begin != b.begin ? a.begin < b.begin : a.end > b.end; });
    std::vector<MixedPart> kept; // Nothing may cross a choice.
    std::vector<std::size_t> around;
    for (const MixedPart& part : found.parts) {
        while (!around.empty() && kept[around.back()].end <= part.begin) around.pop_back();
        if (!around.empty() && (part.end > kept[around.back()].end || kept[around.back()].chosen)) continue;
        around.push_back(kept.size());
        kept.push_back(part);
    }
    found.parts = std::move(kept);
    return found;
}

class Applier {
public:
    Applier(string_view text, Report& report) : text_(text), report_(report), found_(FindAll(text)) {}

    std::string Run() {
        if (std::ranges::none_of(found_.parts, [](const MixedPart& part) { return part.chosen || part.language != Markup::Markdown; })) return {};
        for (const auto& range : NotWords(text_).code) found_.whole.push_back(range);
        for (std::size_t at = 0; (at = text_.find('<', at)) != kNone; ++at) {
            const std::size_t end = at + 1 < text_.size() && (IsLetter(text_[at + 1]) || text_[at + 1] == '/' || text_[at + 1] == '!') ? text_.substr(at, 2000).find('>') : kNone;
            if (end != kNone) found_.whole.push_back({at, at + end + 1});
            if (end != kNone) at += end;
        }
        Settle(found_.whole);
        for (std::size_t at = 0; at < text_.size(); ++at) {
            if (at == 0 || IsEol(text_[at - 1])) starts_.push_back(at);
        }
        std::string out;
        std::size_t from = 0;
        while (next_ < found_.parts.size()) {
            const MixedPart part = found_.parts[next_++];
            if (part.language == Markup::Markdown && !part.chosen) continue;
            out.append(text_, from, part.begin - from);
            from = part.end;
            // The words after a block start a line, where the space before them would
            // be an indentation, and one more after every block.
            if (Put(out, Converted(part), part.end)) from = std::min(text_.find_first_not_of(" \t", from), text_.size());
        }
        return out.append(text_, from);
    }

private:
    struct Made {
        std::string text;
        bool block = false;
    };

    // What stands before the words of a line in a quote: spaces and ">".
    static std::size_t Head(string_view line) { return std::min(line.find_first_not_of(" \t>"), line.size()); }

    std::string Token(std::string content) {
        kept_.push_back(std::move(content));
        return kTokenOpens + std::to_string(kept_.size() - 1) + kTokenCloses;
    }

    // Takes the parts inside this one off the list too.
    Made Converted(const MixedPart& part) {
        std::size_t begin = part.begin, end = part.end;
        std::string start;
        if (part.chosen) {
            const std::size_t close = text_.find(kEnd, begin);
            auto attributes = mdp::ParseAttributes(text_.substr(begin + kOpen.size(), close - begin - kOpen.size()));
            begin = close + kEnd.size();
            const bool closes = text_.substr(0, end).ends_with(kClose) && end - kClose.size() >= begin;
            attributes.erase("markup");
            for (const auto& [key, value] : attributes) start += " " + key + "=\"" + value + "\"";
            if (!start.empty()) start = "<!--mdp" + start + "-->";
            if (closes) end -= kClose.size();
        }
        std::string source;
        std::size_t from = begin;
        while (next_ < found_.parts.size() && found_.parts[next_].begin < part.end) {
            const MixedPart inner = found_.parts[next_++];
            if (inner.language == Markup::Markdown && !inner.chosen) continue;
            Copy(part, from, inner.begin, source);
            source += Token(Converted(inner).text);
            from = inner.end;
        }
        Copy(part, from, end, source);
        // The lines of a quote, without its marks.
        const auto below = std::ranges::upper_bound(starts_, begin);
        const std::size_t line = below == starts_.begin() ? 0 : *std::prev(below);
        if (const auto quotes = std::ranges::count(text_.substr(line, Head(text_.substr(line, begin - line))), '>'); quotes > 0) {
            std::string bare;
            for (const std::string& each : convert::Lines(source)) {
                string_view rest = each;
                for (auto i = quotes; i > 0 && !bare.empty() && Head(rest) > 0 && Has(rest.substr(0, Head(rest)), '>'); --i) rest.remove_prefix(rest.find('>') + 1);
                if (!bare.empty() && rest.starts_with(' ')) rest.remove_prefix(1);
                bare.append(rest) += '\n';
            }
            source = std::move(bare);
        }
        Made made;
        if (part.language == Markup::Markdown) {
            made.text = source;
        } else {
            static constexpr LanguageReader kReaders[] = {nullptr, ReadBBCode, ReadTextile, ReadMediaWiki, ReadReStructuredText};
            Node document = kReaders[static_cast<std::size_t>(part.language)](source);
            RenameFootnotes(document, "m" + std::to_string(part.begin) + "-");
            made.block = std::ranges::any_of(document.children, [&](const Node& node) { return IsBlock(node.tag) && !(node.Is("p") && document.children.size() == 1); });
            made.text = WriteMdp(document, report_, !part.chosen);
            while (made.text.ends_with('\n')) made.text.pop_back();
            made.text = Expand(made.text);
        }
        if (!start.empty()) made.text = start + made.text + std::string(kClose);
        return made;
    }

    // Marks, tags and code go in as tokens.
    void Copy(const MixedPart& part, std::size_t from, std::size_t end, std::string& out) {
        if (part.language == Markup::Markdown || (part.verbatim && !part.chosen)) {
            out.append(text_, from, end - from);
            return;
        }
        const std::vector<Range>& whole = part.chosen ? found_.marks : found_.whole;
        for (auto at = std::ranges::lower_bound(whole, from, {}, &Range::begin); at != whole.end() && at->end <= end; ++at) {
            const string_view kept = text_.substr(at->begin, at->end - at->begin);
            if (part.language == Markup::ReStructuredText && !kept.starts_with("<!--")) continue; // Its own marks look like these.
            out.append(text_, from, at->begin - from);
            out += Token(std::string(kept));
            from = at->end;
        }
        out.append(text_, from, end - from);
    }

    // What later lines of a list item or quote begin with, so that they stay in it.
    static std::string Rest(string_view line) {
        const std::size_t end = std::min(line.find_first_not_of(" \t>-*+0123456789.)"), line.size());
        if (end < line.size()) return std::string(line.substr(0, Head(line)));
        std::string rest(line);
        for (char& c : rest) {
            if (c != '>' && c != '\t') c = ' ';
        }
        return rest;
    }

    static string_view LastLine(string_view text) { return text.substr(text.find_last_of('\n') + 1); }

    static void Append(std::string& out, string_view text, const std::string& rest) {
        for (const char c : text) {
            out += c;
            if (c == '\n') out += rest;
        }
    }

    std::string Expand(string_view text) const {
        std::string out;
        for (std::size_t i = 0; i < text.size();) {
            const std::size_t close = text[i] == kTokenOpens ? text.find(kTokenCloses, i) : kNone;
            if (close == kNone) {
                out += text[i++];
                continue;
            }
            const std::string& kept = kept_[std::stoul(std::string(text.substr(i + 1, close - i - 1)))];
            Append(out, kept, Has(kept, '\n') ? Rest(LastLine(out)) : std::string{});
            i = close + 1;
        }
        return out;
    }

    // True if what follows the part went onto a line of its own.
    bool Put(std::string& out, const Made& made, std::size_t end) const {
        // The line so far can be long, so it is only looked at where it matters.
        if (!made.block && !Has(made.text, '\n')) {
            Append(out, made.text, {});
            return false;
        }
        const std::string before(LastLine(out));
        if (!made.block) {
            Append(out, made.text, !before.empty() ? Rest(before) : std::string{});
            return false;
        }
        std::string rest = Rest(before), blank = rest;
        while (!blank.empty() && IsBlank(blank.back())) blank.pop_back();
        const auto empty = [](string_view line) { return line.find_first_not_of(" \t>\r\n") == kNone; };
        if (!empty(before)) {
            if (before.size() != rest.size() || before.find_first_not_of(" \t>-*+0123456789.)") != kNone) out += "\n" + blank + "\n" + rest;
        } else if (out.size() > before.size()) {
            const std::size_t line = out.size() - before.size();
            if (!empty(LastLine(string_view(out).substr(0, line - 1)))) out.insert(line, blank + "\n");
        }
        Append(out, made.text, rest);
        const string_view after = text_.substr(end);
        const std::size_t next = after.find_first_not_of(" \t>\r"); // Not the line's end, which may be far.
        const string_view here = after.substr(0, next);
        if (next != kNone && after[next] != '\n') {
            out += "\n" + blank + "\n" + rest;
            return true;
        }
        if (here.size() < after.size() && !empty(after.substr(here.size() + 1, after.substr(here.size() + 1).find('\n')))) out += "\n" + blank;
        return false;
    }

    string_view text_;
    Report& report_;
    Found found_;
    std::vector<std::size_t> starts_; // Of the lines.
    std::size_t next_ = 0;
    std::vector<std::string> kept_;
};

} // namespace

string_view MarkupName(Markup language) { return kNames[static_cast<std::size_t>(language)]; }

std::optional<Markup> MarkupNamed(string_view name) {
    const std::string lower = Lower(name);
    if (lower == "mediawiki") return Markup::MediaWiki;
    const auto found = std::ranges::find(kNames, string_view(lower));
    return found == kNames.end() ? std::nullopt : std::optional(static_cast<Markup>(found - kNames.begin()));
}

std::vector<MixedPart> FindMixed(string_view text) { return FindAll(text).parts; }

std::string ApplyMixed(string_view text, Report& report) { return Applier(text, report).Run(); }

} // namespace mdpp::convert
