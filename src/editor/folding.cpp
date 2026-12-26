#include "folding.h"

#include <algorithm>

namespace mdpp::editor {
namespace {

constexpr std::string_view kBlank = " \t";

bool Has(std::string_view set, char c) { return set.find(c) != std::string_view::npos; }

std::string_view Trimmed(std::string_view line) {
    const std::size_t begin = line.find_first_not_of(kBlank);
    if (begin == std::string_view::npos) return {};
    return line.substr(begin, line.find_last_not_of(kBlank) - begin + 1);
}

// "```" or "~~~" and more of them: how many, at most three spaces in. 0 if it is no fence.
std::size_t Fence(std::string_view line, char& mark) {
    const std::size_t begin = line.find_first_not_of(' ');
    if (begin == std::string_view::npos || begin > 3 || (line[begin] != '`' && line[begin] != '~')) return 0;
    mark = line[begin];
    const std::size_t count = std::min(line.find_first_not_of(mark, begin), line.size()) - begin;
    if (count < 3 || (mark == '`' && line.find('`', begin + count) != std::string_view::npos)) return 0;
    return count;
}

int MarkdownHeading(std::string_view line, std::string_view next) {
    const std::size_t begin = line.find_first_not_of(' ');
    if (begin == std::string_view::npos || begin > 3 || line[begin] == '\t') return 0;
    line.remove_prefix(begin);
    const std::size_t marks = std::min(line.find_first_not_of('#'), line.size());
    if (marks > 0) return marks <= 6 && (marks == line.size() || Has(kBlank, line[marks])) ? static_cast<int>(marks) : 0;
    // Underlined with === or ---. Not below a list, quote or table, where the line means something else.
    if (Has(">|-*+<", line[0]) || next.empty() || next.starts_with("    ")) return 0;
    const std::string_view under = Trimmed(next);
    if (under.find_first_not_of('=') == std::string_view::npos && !under.empty()) return 1;
    return under.size() >= 2 && under.find_first_not_of('-') == std::string_view::npos ? 2 : 0;
}

int WikiHeading(std::string_view line) { // "== Title =="
    line = Trimmed(line);
    const std::size_t marks = std::min(line.find_first_not_of('='), line.size());
    return marks > 0 && marks <= 6 && line.size() > 2 * marks && line.ends_with(line.substr(0, marks)) ? static_cast<int>(marks) : 0;
}

int TextileHeading(std::string_view line) { // "h2. Title", "h2(class). Title"
    if (line.size() < 4 || line[0] != 'h' || line[1] < '1' || line[1] > '6') return 0;
    const std::size_t end = line.find(". ");
    return end != std::string_view::npos && (end == 2 || Has("({[<>=", line[2])) ? line[1] - '0' : 0;
}

} // namespace

bool CanFold(Highlight highlight) { return highlight == Highlight::Markdown || highlight == Highlight::MediaWiki || highlight == Highlight::Textile || highlight == Highlight::Code; }

namespace {

struct Scanned {
    std::vector<std::string_view> lines;
    std::vector<FoldLine> folds;
    std::vector<int> headings; // The level of each line that is one, or 0.
};

Scanned Scan(std::string_view text, Highlight highlight) {
    Scanned out;
    std::vector<std::string_view>& lines = out.lines;
    for (std::size_t at = 0;;) {
        const std::size_t end = std::min(text.find_first_of("\r\n", at), text.size());
        lines.push_back(text.substr(at, end - at));
        if (end == text.size()) break;
        at = end + (text.substr(end, 2) == "\r\n" ? 2 : 1);
    }
    std::vector<FoldLine>& folds = out.folds;
    folds.resize(lines.size());
    out.headings.resize(lines.size());
    int depth = 0;
    std::size_t from = 0;
    if (highlight == Highlight::Markdown && Trimmed(lines[0]) == "---") { // Settings at the top, which some kinds of Markdown have.
        for (std::size_t i = 1; i < lines.size() && from == 0; ++i) from = Trimmed(lines[i]) == "---" ? i + 1 : 0;
        for (std::size_t i = 1; i < from; ++i) folds[i].level = 1;
    }
    char fence = 0;
    std::size_t fenceSize = 0;
    for (std::size_t i = from; i < lines.size(); ++i) {
        const std::string_view line = lines[i];
        if (fenceSize) {
            folds[i].level = depth + 1;
            char mark = 0;
            if (Fence(line, mark) >= fenceSize && mark == fence && Trimmed(line).find_first_not_of(mark) == std::string_view::npos) fenceSize = 0;
            continue;
        }
        if (highlight == Highlight::Markdown && (fenceSize = Fence(line, fence)) > 0) {
            folds[i].level = depth;
            continue;
        }
        const std::string_view next = i + 1 < lines.size() ? lines[i + 1] : std::string_view();
        const int heading = highlight == Highlight::Markdown ? MarkdownHeading(line, next) : highlight == Highlight::MediaWiki ? WikiHeading(line) : TextileHeading(line);
        out.headings[i] = heading;
        if (heading > 0) depth = heading;
        folds[i].level = heading > 0 ? heading - 1 : depth;
    }
    for (std::size_t i = 0; i + 1 < folds.size(); ++i) folds[i].folds = folds[i + 1].level > folds[i].level;
    return out;
}

// "**Bold** [link](x)" as a reader sees it.
std::string Readable(std::string_view words) {
    std::string out;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const char c = words[i];
        if (c == '\\' && i + 1 < words.size()) {
            out += words[++i];
        } else if (c == '<') {
            const std::size_t end = words.find('>', i);
            if (end == std::string_view::npos || i + 1 == words.size() || Has(" \t=", words[i + 1])) out += c;
            else i = end;
        } else if (c == ']' && words.substr(i + 1, 1) == "(") {
            i = std::min(words.find(')', i), words.size());
        } else if (!Has("*`~[]", c)) {
            out += c;
        }
    }
    return std::string(Trimmed(out));
}

std::vector<Heading> HtmlHeadings(std::string_view text) {
    std::vector<Heading> found;
    std::size_t line = 0, counted = 0;
    for (std::size_t at = 0; (at = text.find('<', at)) != std::string_view::npos; ++at) {
        const std::string_view rest = text.substr(at);
        if (rest.size() < 5 || (rest[1] != 'h' && rest[1] != 'H') || rest[2] < '1' || rest[2] > '6' || !Has("> \t\r\n", rest[3])) continue;
        const std::size_t begin = rest.find('>'), end = rest.find("</", begin == std::string_view::npos ? rest.size() : begin);
        if (end == std::string_view::npos) continue;
        std::size_t close = end; // Of the heading, not of a word in it.
        while (close != std::string_view::npos && !(close + 3 < rest.size() && (rest[close + 2] == 'h' || rest[close + 2] == 'H') && rest[close + 3] == rest[2])) close = rest.find("</", close + 2);
        if (close == std::string_view::npos) continue;
        line += static_cast<std::size_t>(std::count(text.begin() + static_cast<std::ptrdiff_t>(counted), text.begin() + static_cast<std::ptrdiff_t>(at), '\n'));
        counted = at;
        found.push_back({rest[2] - '0', Readable(rest.substr(begin + 1, close - begin - 1)), line});
    }
    return found;
}

} // namespace

std::vector<FoldLine> FoldLines(std::string_view text, Highlight highlight) {
    return !CanFold(highlight) || highlight == Highlight::Code ? std::vector<FoldLine>() : Scan(text, highlight).folds;
}

std::vector<Heading> FindHeadings(std::string_view text, Highlight highlight) {
    if (highlight == Highlight::Html) return HtmlHeadings(text);
    if (!CanFold(highlight) || highlight == Highlight::Code) return {};
    const Scanned scanned = Scan(text, highlight);
    std::vector<Heading> found;
    for (std::size_t i = 0; i < scanned.lines.size(); ++i) {
        if (!scanned.headings[i]) continue;
        std::string_view words = Trimmed(scanned.lines[i]);
        if (highlight == Highlight::Textile) words.remove_prefix(std::min(words.find(". ") + 2, words.size()));
        const char mark = highlight == Highlight::MediaWiki ? '=' : '#';
        if (highlight != Highlight::Textile && words.starts_with(mark)) {
            words.remove_prefix(std::min(words.find_first_not_of(mark), words.size()));
            while (words.ends_with(mark)) words.remove_suffix(1); // "# Title #"
        }
        found.push_back({scanned.headings[i], Readable(words), i});
    }
    return found;
}

} // namespace mdpp::editor
