#include "markdown_variants.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace mdpp::convert {
namespace {

using std::string;
using std::string_view;

constexpr std::size_t kSample = 256 * 1024;   // Enough to know a variant by.
constexpr std::size_t kLongLine = 16 * 1024;  // Not written by a person; left alone.
constexpr int kDeepest = 12;
constexpr double kLikely = 0.8;

enum class Sign { WikiLink, Embed, Callout, Highlight, PercentComment, BlockId, Braces, ColonBraces, Div, QuartoDiv, Citation, QuartoFence, Subscript, Superscript, Definition, Abbreviation, TitleBlock, Metadata,
                  Import, Component, Admonition, ContentTab, GitLabToc, GitLabQuote, GitLabChange, BarSpoiler, DiscordId, SmallText, RedditSpoiler, RedditRaised, SlackLink, SlackBold, GitHubAlert, QuartoMeta, ChatLines, Count };

struct Owner {
    Variant variant;
    double weight; // How much one sighting speaks for it. GitHub starts with 5.
};

// The one list of who has what, for telling variants apart and for converting.
const std::vector<Owner>& Who(Sign sign) {
    using enum Variant;
    static const std::map<Sign, std::vector<Owner>> all = {
        {Sign::WikiLink, {{Obsidian, 7.5}, {GitLab, 3}}},
        {Sign::Embed, {{Obsidian, 9}}},
        {Sign::Callout, {{Obsidian, 8}}},
        {Sign::Highlight, {{Obsidian, 6.5}, {MkDocs, 5.5}, {Quarto, 3}, {Pandoc, 3}}},
        {Sign::PercentComment, {{Obsidian, 8}}},
        {Sign::BlockId, {{Obsidian, 6}}},
        {Sign::Braces, {{Pandoc, 6.5}, {Extra, 6.3}, {Kramdown, 6}, {Quarto, 6}, {MkDocs, 5.5}}},
        {Sign::ColonBraces, {{Kramdown, 8.5}, {MkDocs, 6.5}}},
        {Sign::Div, {{Pandoc, 7.5}, {Quarto, 6.5}}},
        {Sign::QuartoDiv, {{Quarto, 10}, {Pandoc, 1}}},
        {Sign::Citation, {{Pandoc, 7}, {Quarto, 6.5}}},
        {Sign::QuartoFence, {{Quarto, 10}}},
        {Sign::Subscript, {{Pandoc, 3}, {Quarto, 3}, {MkDocs, 3}, {MultiMarkdown, 3}}},
        {Sign::Superscript, {{Pandoc, 5.5}, {Quarto, 5}, {MkDocs, 5}, {MultiMarkdown, 5}}},
        {Sign::Definition, {{Pandoc, 6}, {Extra, 6.3}, {Kramdown, 6}, {MultiMarkdown, 6}, {Quarto, 4.5}, {MkDocs, 5.5}}},
        {Sign::Abbreviation, {{Extra, 8}, {Kramdown, 7}, {MkDocs, 7}, {Pandoc, 4}}},
        {Sign::TitleBlock, {{Pandoc, 9}}},
        {Sign::Metadata, {{MultiMarkdown, 8.5}}},
        {Sign::Import, {{Mdx, 10}}},
        {Sign::Component, {{Mdx, 6}}},
        {Sign::Admonition, {{MkDocs, 10}}},
        {Sign::ContentTab, {{MkDocs, 9}}},
        {Sign::GitLabToc, {{GitLab, 10}}},
        {Sign::GitLabQuote, {{GitLab, 7.5}}},
        {Sign::GitLabChange, {{GitLab, 8}}},
        {Sign::BarSpoiler, {{Discord, 7.5}}},
        {Sign::DiscordId, {{Discord, 9}}},
        {Sign::SmallText, {{Discord, 7}}},
        {Sign::RedditSpoiler, {{Reddit, 9}}},
        {Sign::RedditRaised, {{Reddit, 7}}},
        {Sign::SlackLink, {{Slack, 10}}},
        {Sign::SlackBold, {{Slack, 2}}}, // Italic everywhere else.
        {Sign::GitHubAlert, {{GitHub, 2}, {Obsidian, 1}, {GitLab, 1}}},
        {Sign::QuartoMeta, {{Quarto, 7.5}}},
        {Sign::ChatLines, {{Discord, 0}, {Slack, 0}}}, // Every line break shows.
    };
    static const std::vector<Owner> nobody;
    const auto found = all.find(sign);
    return found == all.end() ? nobody : found->second;
}

bool Space(char c) { return c == ' ' || c == '\t'; }
bool Letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool Digit(char c) { return c >= '0' && c <= '9'; }
bool Word(char c) { return Letter(c) || Digit(c) || c == '_' || c == '-' || static_cast<unsigned char>(c) >= 0x80; }

string_view Trimmed(string_view text) {
    while (!text.empty() && Space(text.front())) text.remove_prefix(1);
    while (!text.empty() && Space(text.back())) text.remove_suffix(1);
    return text;
}

string Lowered(string_view text) {
    string out(text);
    for (char& c : out) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + 32);
    }
    return out;
}

std::vector<string_view> Split(string_view text) {
    std::vector<string_view> lines;
    while (!text.empty()) {
        const std::size_t end = text.find('\n');
        string_view line = text.substr(0, end);
        if (line.ends_with('\r')) line.remove_suffix(1);
        lines.push_back(line);
        text.remove_prefix(end == string_view::npos ? text.size() : end + 1);
    }
    return lines;
}

std::size_t Indent(string_view line) {
    std::size_t width = 0;
    for (const char c : line) {
        if (c == ' ') ++width;
        else if (c == '\t') width += 4 - width % 4;
        else break;
    }
    return width;
}

string_view Dedented(string_view line) { // By one level.
    if (line.starts_with('\t')) return line.substr(1);
    std::size_t spaces = 0;
    while (spaces < 4 && spaces < line.size() && line[spaces] == ' ') ++spaces;
    return line.substr(spaces);
}

// The mark a code block opens with, such as three backticks; empty if none.
string_view Fence(string_view line) {
    if (Indent(line) > 3) return {};
    line = Trimmed(line);
    if (line.empty() || (line[0] != '`' && line[0] != '~')) return {};
    const std::size_t end = std::min(line.find_first_not_of(line[0]), line.size());
    if (end < 3 || (line[0] == '`' && line.find('`', end) != string_view::npos)) return {};
    return line.substr(0, end);
}

bool Closes(string_view line, string_view fence) {
    line = Trimmed(line);
    return line.size() >= fence.size() && line.find_first_not_of(fence[0]) == string_view::npos;
}

// Which lines are not Markdown: code blocks, comments, scripts, front matter.
class Verbatim {
public:
    explicit Verbatim(bool start) : start_(start) {}
    bool operator()(string_view line) { // For each line in turn.
        const bool first = std::exchange(start_, false);
        if (!fence_.empty()) {
            if (Closes(line, fence_)) fence_.clear();
            return true;
        }
        if (!until_.empty()) {
            if (Lowered(line).find(until_) != string::npos) until_.clear();
            return true;
        }
        if (front_) {
            if (line == "---" || line == "...") front_ = false;
            return true;
        }
        if (first && line == "---") return front_ = true;
        if (const string_view fence = Fence(line); !fence.empty()) {
            fence_ = fence;
            return true;
        }
        const string lower = Lowered(Trimmed(line.substr(0, 200)));
        for (const auto& [open, close] : {std::pair<string_view, string_view>{"<!--", "-->"}, {"<script", "</script"}, {"<style", "</style"}, {"<pre", "</pre"}, {"<svg", "</svg"}, {"$$", "$$"}}) {
            if (!lower.starts_with(open)) continue;
            const string all = Lowered(line);
            if (all.find(close, all.find(open) + open.size()) == string::npos) until_ = close;
            else if (open == "<!--" && !lower.ends_with(close)) return false; // Text after an MDP mark.
            return true;
        }
        return false;
    }
    bool InFrontMatter() const { return front_; }

private:
    bool start_, front_ = false;
    string fence_, until_;
};

// A line that remembers where a closing mark comes next. Without that, a long line of
// opening marks would be searched to its end for every one of them.
class Line {
public:
    explicit Line(string_view text) : text_(text) {}
    string_view Text() const { return text_; }
    std::size_t Find(string_view mark, std::size_t from) {
        for (Known& known : known_) {
            if (known.mark != mark) continue;
            if (from < known.from || (known.found != string_view::npos && known.found < from)) known.from = from, known.found = text_.find(mark, from);
            return known.found;
        }
        known_.push_back({mark, from, text_.find(mark, from)});
        return known_.back().found;
    }

private:
    struct Known {
        string_view mark; // One of the marks written out in this file.
        std::size_t from, found;
    };
    string_view text_;
    std::vector<Known> known_;
};

// Past a stretch at "at" that is not text: code, a tag, an address. 0 if it is text.
std::size_t Skip(Line& marks, std::size_t at) {
    const string_view line = marks.Text();
    const auto to = [&](std::size_t end, std::size_t length) { return end == string_view::npos ? 0 : end + length; };
    const char c = line[at];
    if (c == '\\') return std::min(at + 2, line.size());
    if (c == '`') {
        const std::size_t end = std::min(line.find_first_not_of('`', at), line.size()), length = end - at;
        for (std::size_t next = end; (next = line.find('`', next)) != string_view::npos;) {
            const std::size_t stop = std::min(line.find_first_not_of('`', next), line.size());
            if (stop - next == length) return stop;
            next = stop;
        }
        return end;
    }
    if (c == '<' && at + 1 < line.size() && (Letter(line[at + 1]) || line[at + 1] == '/' || line[at + 1] == '!')) {
        const bool comment = line.substr(at).starts_with("<!--");
        return to(marks.Find(comment ? "-->" : ">", at), comment ? 3 : 1);
    }
    if (c == ']' && at + 1 < line.size() && line[at + 1] == '(') return to(marks.Find(")", at), 1);
    if (c == 'h' && (line.substr(at).starts_with("http://") || line.substr(at).starts_with("https://"))) return std::min(line.find_first_of(" \t<>)|", at), line.size());
    if (c == '$' && at + 1 < line.size() && !Space(line[at + 1])) {
        const std::size_t end = line.find('$', at + 1);
        if (end != string_view::npos && end > at + 1 && !Space(line[end - 1]) && (end + 1 == line.size() || !Digit(line[end + 1]))) return end + 1;
    }
    return 0;
}

// The words between marks that touch them, as in ==this==. Empty if there are none.
string_view Between(Line& marks, std::size_t at, string_view open, string_view close, bool oneWord = false) {
    const string_view line = marks.Text();
    if (!line.substr(at).starts_with(open)) return {};
    const std::size_t begin = at + open.size(), end = marks.Find(close, begin);
    if (end == string_view::npos || end == begin) return {};
    const string_view inner = line.substr(begin, end - begin);
    if (Space(inner.front()) || Space(inner.back()) || (oneWord && inner.find_first_of(" \t") != string_view::npos)) return {};
    return inner;
}

string_view Between(string_view line, std::size_t at, string_view open, string_view close) {
    Line marks(line);
    return Between(marks, at, open, close);
}

struct CalloutLine {
    string prefix, kind, title;
    bool folds = false;
};

// "> [!tip]- Title"
std::optional<CalloutLine> ReadCallout(string_view line) {
    const std::size_t mark = line.find("[!");
    if (mark == string_view::npos || mark == 0 || line.substr(0, mark).find_first_not_of("> ") != string_view::npos || line.substr(0, mark).find('>') == string_view::npos) return {};
    const std::size_t end = line.find(']', mark);
    if (end == string_view::npos || end == mark + 2) return {};
    CalloutLine out{string(line.substr(0, mark)), string(line.substr(mark + 2, end - mark - 2)), {}, false};
    if (!std::ranges::all_of(out.kind, [](char c) { return Word(c) || c == '|'; })) return {};
    string_view rest = line.substr(end + 1);
    if (rest.starts_with('-') || rest.starts_with('+')) out.folds = true, rest.remove_prefix(1);
    out.title = Trimmed(rest);
    return out;
}

bool GitHubKind(string_view kind) {
    static constexpr string_view kKinds[] = {"NOTE", "TIP", "IMPORTANT", "WARNING", "CAUTION"};
    return std::ranges::find(kKinds, kind) != std::end(kKinds);
}

// The closest of GitHub's five.
string AlertFor(string_view kind) {
    const string lower = Lowered(kind);
    const auto any = [&](std::initializer_list<string_view> names) { return std::ranges::find(names, lower) != names.end(); };
    if (any({"tip", "hint", "success", "check", "done", "question", "help", "faq"})) return "TIP";
    if (any({"important"})) return "IMPORTANT";
    if (any({"warning", "attention"})) return "WARNING";
    if (any({"caution", "danger", "error", "failure", "fail", "missing", "bug"})) return "CAUTION";
    return "NOTE";
}

struct AdmonitionLine {
    string kind, title;
    bool folds = false;
};

// !!! note "Title"
std::optional<AdmonitionLine> ReadAdmonition(string_view line) {
    if (!line.starts_with("!!! ") && !line.starts_with("??? ") && !line.starts_with("???+ ")) return {};
    AdmonitionLine out;
    out.folds = line[0] == '?';
    line = Trimmed(line.substr(line.find(' ')));
    const std::size_t end = std::min(line.find_first_of(" \""), line.size());
    out.kind = line.substr(0, end);
    if (out.kind.empty() || !std::ranges::all_of(out.kind, Word)) return {};
    if (const std::size_t open = line.find('"'), close = line.rfind('"'); open != string_view::npos && close > open) out.title = line.substr(open + 1, close - open - 1);
    return out;
}

// === "Title"
string_view TabTitle(string_view line) {
    if (!line.starts_with("=== \"") && !line.starts_with("===+ \"")) return {};
    const std::size_t open = line.find('"'), close = line.rfind('"');
    return close > open ? line.substr(open + 1, close - open - 1) : string_view{};
}

bool Heading(string_view line) {
    const std::size_t marks = std::min(line.find_first_not_of('#'), line.size());
    return marks > 0 && marks <= 6 && marks < line.size() && Space(line[marks]);
}

// The braces that end a heading: {#name .class}
std::size_t HeadingBraces(string_view line) {
    line = Trimmed(line);
    if (!Heading(line) || !line.ends_with('}')) return string_view::npos;
    const std::size_t open = line.rfind('{');
    if (open == string_view::npos || open + 2 >= line.size()) return string_view::npos;
    const char first = line[open + 1];
    return first == '#' || first == '.' || first == ':' || first == '-' ? open : string_view::npos;
}

bool ColonBraces(string_view line) { return Trimmed(line).starts_with("{:") && Trimmed(line).ends_with('}'); }

bool MetadataKey(string_view line) {
    const std::size_t colon = line.find(':');
    if (colon == string_view::npos || colon == 0) return false;
    const string key = Lowered(Trimmed(line.substr(0, colon)));
    for (const string_view known : {"title", "author", "date", "affiliation", "copyright", "css", "keywords", "language", "base header level", "latex mode", "html header", "comment", "subtitle"}) {
        if (key == known) return true;
    }
    return false;
}

// How many lines at the start are MultiMarkdown's metadata.
std::size_t MetadataLines(const std::vector<string_view>& lines) {
    std::size_t count = 0;
    while (count < lines.size() && MetadataKey(lines[count])) ++count;
    return count >= 2 && (count == lines.size() || Trimmed(lines[count]).empty()) ? count : 0;
}

bool ImportLine(string_view line) {
    if (line.starts_with("import ")) return line.find(" from '") != string_view::npos || line.find(" from \"") != string_view::npos || line.starts_with("import '") || line.starts_with("import \"");
    return line.starts_with("export const ") || line.starts_with("export default ") || line.starts_with("export function ") || line.starts_with("export {");
}

bool AbbreviationLine(string_view line) {
    const std::size_t end = line.find("]:");
    return line.starts_with("*[") && end != string_view::npos && end > 2 && !Trimmed(line.substr(end + 2)).empty();
}

bool DefinitionLine(string_view line) { return Indent(line) < 4 && Trimmed(line).size() > 2 && Trimmed(line)[0] == ':' && Space(Trimmed(line)[1]); }

// Whether line i is a term, with its definition below.
std::size_t DefinitionAfter(const std::vector<string_view>& lines, std::size_t i) {
    const string_view term = lines[i];
    if (Trimmed(term).empty() || Indent(term) > 3 || Heading(term) || string_view(">|-*+:").find(Trimmed(term)[0]) != string_view::npos) return 0;
    if (i > 0 && !Trimmed(lines[i - 1]).empty()) return 0;
    if (i + 1 < lines.size() && DefinitionLine(lines[i + 1])) return i + 1;
    if (i + 2 < lines.size() && Trimmed(lines[i + 1]).empty() && DefinitionLine(lines[i + 2])) return i + 2;
    return 0;
}

class Counter {
public:
    void See(Sign sign) { ++seen_[static_cast<std::size_t>(sign)]; }
    VariantGuess Result() const {
        std::array<double, kVariants> score{};
        score[0] = 5; // GitHub, until something speaks against it.
        for (std::size_t i = 0; i < seen_.size(); ++i) {
            const double often = seen_[i] == 0 ? 0 : seen_[i] == 1 ? 1 : seen_[i] < 4 ? 1.25 : 1.5;
            for (const Owner& has : Who(static_cast<Sign>(i))) score[static_cast<std::size_t>(has.variant)] += has.weight * often;
        }
        const double top = *std::ranges::max_element(score);
        double sum = 0;
        for (double& each : score) sum += each = std::exp(each - top);
        for (double& each : score) each /= sum;
        return {score};
    }

private:
    std::array<int, static_cast<std::size_t>(Sign::Count)> seen_{};
};

void SeeInline(string_view line, Counter& counter) {
    Line marks(line);
    bool strong = line.find("**") != string_view::npos;
    for (std::size_t i = 0; i < line.size();) {
        const string_view rest = line.substr(i);
        const char before = i ? line[i - 1] : ' ';
        if (rest.starts_with("<@") || rest.starts_with("<#")) {
            const std::size_t end = marks.Find(">", i);
            if (end != string_view::npos && end - i > 8 && Digit(line[end - 1])) counter.See(Sign::DiscordId);
        } else if (rest.starts_with("<:") || rest.starts_with("<a:") || rest.starts_with("<t:")) {
            const std::size_t end = marks.Find(">", i);
            if (end != string_view::npos && end - i > 8 && end - i < 80) counter.See(Sign::DiscordId);
        } else if (rest.starts_with("<http") || rest.starts_with("<mailto:")) {
            const std::size_t end = marks.Find(">", i);
            const string_view inside = rest.substr(0, end == string_view::npos ? 0 : end - i);
            if ( inside.find('|') != string_view::npos && inside.find(' ') > inside.find('|')) counter.See(Sign::SlackLink);
        }
        if (const std::size_t past = Skip(marks, i)) {
            i = past;
            continue;
        }
        const auto see = [&](Sign sign, string_view inner, std::size_t marks) {
            if (inner.empty()) return false;
            counter.See(sign);
            i += inner.size() + marks;
            return true;
        };
        if (rest.starts_with("[[") && rest.starts_with("[[_TOC_]]")) counter.See(Sign::GitLabToc);
        else if (const string_view link = Between(marks, i, "[[", "]]"); !link.empty() && link.find('[') == string_view::npos && !line.substr(i + link.size() + 4).starts_with('(')) {
            if (see(before == '!' ? Sign::Embed : Sign::WikiLink, link, 4)) continue;
        }
        if (rest.starts_with("[@") && rest.size() > 3 && Word(rest[2]) && marks.Find("]", i) != string_view::npos) counter.See(Sign::Citation);
        if (rest.starts_with("==") && before != '=' && !rest.starts_with("===") && see(Sign::Highlight, Between(marks, i, "==", "=="), 4)) continue;
        if (rest.starts_with("%%") && see(Sign::PercentComment, Trimmed(Between(marks, i, "%%", "%%")), 4)) continue;
        if (rest.starts_with("||") && line.find('|') == i && see(Sign::BarSpoiler, Between(marks, i, "||", "||"), 4)) continue;
        if (rest.starts_with(">!") && see(Sign::RedditSpoiler, Between(marks, i, ">!", "!<"), 4)) continue;
        if (rest.starts_with("{+") && see(Sign::GitLabChange, Trimmed(Between(marks, i, "{+", "+}")), 4)) continue;
        if (rest.starts_with("{-") && see(Sign::GitLabChange, Trimmed(Between(marks, i, "{-", "-}")), 4)) continue;
        if (rest.starts_with("^(") && see(Sign::RedditRaised, Between(marks, i, "^(", ")"), 3)) continue;
        if (rest[0] == '^' && before != '[' && before != ' ' && see(Sign::Superscript, Between(marks, i, "^", "^", true), 2)) continue;
        if (rest[0] == '~' && before != '~' && !rest.starts_with("~~") && Word(before) && see(Sign::Subscript, Between(marks, i, "~", "~", true), 2)) continue;
        if (rest[0] == '*' && !strong && Space(before) && i > 0 && see(Sign::SlackBold, Between(marks, i, "*", "*"), 2)) continue;
        if (rest[0] == '^' && before == ' ' && rest.size() > 3 && std::ranges::all_of(rest.substr(1), Word)) counter.See(Sign::BlockId);
        ++i;
    }
}

string Comment(string_view text) { // Kept, but not shown.
    string out = "<!-- ";
    for (const char c : text) {
        if (c == '-' && out.ends_with('-')) out += ' ';
        out += c == '>' && out.ends_with('-') ? ' ' : c;
    }
    return out + (out.ends_with('-') ? "  -->" : " -->");
}

string Encoded(string_view target) { // For a link's address.
    static constexpr char kHex[] = "0123456789ABCDEF";
    string out;
    for (const char c : target) {
        if (c == ' ' || c == '(' || c == ')' || c == '<' || c == '>' || c == '"') out += '%', out += kHex[c >> 4], out += kHex[c & 15];
        else out += c;
    }
    return out;
}

bool Picture(string_view name) {
    const string lower = Lowered(name);
    for (const string_view end : {".png", ".jpg", ".jpeg", ".gif", ".svg", ".webp", ".bmp", ".avif"}) {
        if (lower.ends_with(end)) return true;
    }
    return false;
}

string Escaped(string_view text) { // Inside a tag's attribute.
    string out;
    for (const char c : text) out += c == '"' ? "&quot;" : c == '<' ? "&lt;" : c == '&' ? "&amp;" : string(1, c);
    return out;
}

class Converter {
public:
    Converter(const VariantGuess& guess, Report& report) : report_(report) {
        for (std::size_t i = 0; i < has_.size(); ++i) {
            double sum = 0;
            for (const Owner& each : Who(static_cast<Sign>(i))) sum += guess.share[static_cast<std::size_t>(each.variant)];
            has_[i] = sum >= kLikely;
        }
        discord_ = guess.share[static_cast<std::size_t>(Variant::Discord)] >= kLikely;
        slack_ = guess.share[static_cast<std::size_t>(Variant::Slack)] >= kLikely;
        anything_ = std::ranges::any_of(has_, [](bool each) { return each; }) && guess.share[0] < kLikely;
    }
    bool Anything() const { return anything_; }

    string Text(const std::vector<string_view>& lines, int depth) {
        string out;
        Verbatim verbatim(depth == 0);
        std::size_t i = depth == 0 ? Start(lines, out) : 0;
        if (depth == 0 && Has(Sign::Abbreviation)) FindAbbreviations(lines);
        const std::vector<std::size_t> divs = Has(Sign::Div) ? DivEnds(lines) : std::vector<std::size_t>{};
        const bool deep = depth >= kDeepest;
        bool quotes = Has(Sign::GitLabQuote);
        for (; i < lines.size(); ++i) {
            const string_view line = lines[i];
            if (comment_) { // Between two %%.
                const std::size_t end = line.find("%%");
                comment_ = end == string_view::npos;
                out += comment_ ? CommentPart(line) : CommentPart(line.substr(0, end)) + " -->" + Inline(line.substr(end + 2), 0);
                out += '\n';
                continue;
            }
            if (verbatim(line)) {
                if (Has(Sign::QuartoFence) && !Fence(line).empty() && line.find('{') != string_view::npos) out += QuartoFence(line) + "\n";
                else out.append(line) += '\n';
                continue;
            }
            if (line.size() > kLongLine) {
                out.append(line) += '\n';
                continue;
            }
            if (Has(Sign::PercentComment) && Trimmed(line).starts_with("%%") && Trimmed(line).find("%%", 2) == string_view::npos && Closing(lines, i)) {
                comment_ = true;
                out += "<!-- " + CommentPart(Trimmed(line).substr(2)) + "\n";
                continue;
            }
            if (const auto callout = Has(Sign::Callout) ? ReadCallout(line) : std::nullopt; callout && (callout->folds || !callout->title.empty() || !GitHubKind(callout->kind))) {
                out += callout->prefix + "[!" + AlertFor(callout->kind) + "]\n";
                if (!callout->title.empty()) out += callout->prefix + "**" + Inline(callout->title, 1) + "**\n" + callout->prefix.substr(0, callout->prefix.find_last_not_of(' ') + 1) + "\n";
                if (callout->folds) report_.Add("callouts that fold are always open");
                continue;
            }
            if (const auto box = Has(Sign::Admonition) && !deep ? ReadAdmonition(line) : std::nullopt) {
                const string inside = Text(Indented(lines, i), depth + 1);
                if (box->folds) out += "<details>\n<summary>" + Escaped(box->title.empty() ? box->kind : box->title) + "</summary>\n\n" + inside + "\n</details>\n\n";
                else out += "> [!" + AlertFor(box->kind) + "]\n" + (box->title.empty() ? "" : "> **" + box->title + "**\n>\n") + Quoted(inside) + "\n";
                continue;
            }
            if (const string_view title = Has(Sign::ContentTab) && !deep ? TabTitle(line) : string_view{}; !title.empty()) {
                out += "**" + string(title) + "**\n\n" + Text(Indented(lines, i), depth + 1) + "\n";
                report_.Add("tabs are shown one below the other");
                continue;
            }
            if (!divs.empty() && divs[i] && !deep) {
                const std::vector<string_view> inner(lines.begin() + static_cast<std::ptrdiff_t>(i) + 1, lines.begin() + static_cast<std::ptrdiff_t>(divs[i]));
                const string inside = Text(inner, depth + 1);
                if (const std::size_t kind = line.find(".callout-"); kind != string_view::npos) {
                    const string_view name = line.substr(kind + 9, line.find_first_of(" }", kind) - kind - 9);
                    const std::size_t title = line.find("title=\"");
                    out += "> [!" + AlertFor(name) + "]\n";
                    if (title != string_view::npos) out += "> **" + string(line.substr(title + 7, line.find('"', title + 7) - title - 7)) + "**\n>\n";
                    out += Quoted(inside) + "\n";
                } else {
                    out += inside + "\n";
                    report_.Add("boxes with a class of their own became ordinary text");
                }
                i = divs[i];
                continue;
            }
            if (quotes && Trimmed(line) == ">>>" && !deep) {
                const auto end = std::find_if(lines.begin() + static_cast<std::ptrdiff_t>(i) + 1, lines.end(), [](string_view each) { return Trimmed(each) == ">>>"; });
                if (end != lines.end()) {
                    out += Quoted(Text({lines.begin() + static_cast<std::ptrdiff_t>(i) + 1, end}, depth + 1)) + "\n";
                    i = static_cast<std::size_t>(end - lines.begin());
                    continue;
                }
                quotes = false;
            }
            if (const std::size_t first = Has(Sign::Definition) && !deep ? DefinitionAfter(lines, i) : 0) {
                i = Definitions(lines, i, first, depth, out);
                continue;
            }
            if (Has(Sign::Abbreviation) && AbbreviationLine(line)) continue;
            if (Has(Sign::Import) && ImportLine(line)) {
                string code(line);
                while (i + 1 < lines.size() && !Trimmed(lines[i + 1]).empty()) code += "\n" + string(lines[++i]);
                out += Comment(code) + "\n";
                report_.Add("components and their code are not run");
                continue;
            }
            if (Has(Sign::GitLabToc) && Trimmed(line) == "[[_TOC_]]") {
                report_.Add("the table of contents was left out");
                continue;
            }
            if (Has(Sign::ColonBraces) && ColonBraces(line)) {
                report_.Add("classes and other attributes were left out");
                continue;
            }
            if (Has(Sign::SmallText) && line.starts_with("-# ")) {
                out += "<sub>" + Inline(line.substr(3), 1) + "</sub>\n";
                continue;
            }
            if (const std::size_t braces = Has(Sign::Braces) ? HeadingBraces(line) : string_view::npos; braces != string_view::npos) {
                const string_view heading = Trimmed(line), inside = heading.substr(braces);
                const std::size_t marks = heading.find_first_not_of('#'), name = inside.find('#');
                out += string(heading.substr(0, marks)) + " ";
                if (name != string_view::npos) out += "<a id=\"" + Escaped(inside.substr(name + 1, inside.find_first_of(" }", name) - name - 1)) + "\"></a>";
                out += Inline(Trimmed(heading.substr(marks, braces - marks)), 0) + "\n";
                if (inside.find('.') != string_view::npos) report_.Add("classes and other attributes were left out");
                continue;
            }
            out += Inline(line, 0);
            if (Has(Sign::ChatLines) && i + 1 < lines.size() && !Trimmed(line).empty() && !Trimmed(lines[i + 1]).empty() && !Heading(line) && Fence(lines[i + 1]).empty()) out += "  ";
            out += '\n';
        }
        return out;
    }

private:
    bool Has(Sign sign) const { return has_[static_cast<std::size_t>(sign)]; }

    std::size_t Start(const std::vector<string_view>& lines, string& out) {
        std::size_t i = 0;
        if (Has(Sign::TitleBlock)) {
            for (; i < lines.size() && i < 3 && lines[i].starts_with('%'); ++i) {
                const string_view text = Trimmed(lines[i].substr(1));
                if (!text.empty()) out += (i == 0 ? "# " : "") + string(text) + "\n\n";
            }
        } else if (Has(Sign::Metadata)) {
            if (const std::size_t count = MetadataLines(lines)) {
                out += "---\n";
                for (; i < count; ++i) out.append(lines[i]) += '\n';
                out += "---\n";
            }
        }
        return i;
    }

    // The lines indented below line i, which moves to the last of them.
    static std::vector<string_view> Indented(const std::vector<string_view>& lines, std::size_t& i) {
        std::vector<string_view> inside;
        while (i + 1 < lines.size() && (Indent(lines[i + 1]) >= 4 || Trimmed(lines[i + 1]).empty())) inside.push_back(Dedented(lines[++i]));
        while (!inside.empty() && Trimmed(inside.back()).empty()) inside.pop_back();
        while (!inside.empty() && Trimmed(inside.front()).empty()) inside.erase(inside.begin());
        return inside;
    }

    static string Quoted(const string& text) {
        string out;
        for (const string_view line : Split(text)) out += line.empty() ? ">\n" : "> " + string(line) + "\n";
        while (out.ends_with("\n>\n")) out.resize(out.size() - 2);
        return out;
    }

    // Where the box that opens on each line ends; 0 for other lines.
    static std::vector<std::size_t> DivEnds(const std::vector<string_view>& lines) {
        std::vector<std::size_t> ends(lines.size()), open;
        Verbatim verbatim(false);
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (verbatim(lines[i])) continue;
            const string_view line = Trimmed(lines[i]);
            if (!line.starts_with(":::")) continue;
            if (line.find_first_not_of(':') != string_view::npos) open.push_back(i);
            else if (!open.empty()) ends[open.back()] = i, open.pop_back();
        }
        return ends;
    }

    bool Closing(const std::vector<string_view>& lines, std::size_t i) {
        if (noMoreComments_) return false;
        const bool found = std::any_of(lines.begin() + static_cast<std::ptrdiff_t>(i) + 1, lines.end(), [](string_view line) { return line.find("%%") != string_view::npos; });
        noMoreComments_ = !found;
        return found;
    }

    static string CommentPart(string_view text) {
        const string whole = Comment(text);
        return whole.substr(5, whole.size() - 9);
    }

    static string QuartoFence(string_view line) { // ```{r, echo=FALSE}
        const string_view fence = Fence(line);
        const std::size_t open = line.find('{'), end = line.find_first_of(" ,}", open);
        const string_view language = line.substr(open + 1, end == string_view::npos ? end : end - open - 1);
        return string(line.substr(0, Indent(line))) + string(fence) + string(language.starts_with('.') || language.starts_with('=') ? language.substr(1) : language);
    }

    std::size_t Definitions(const std::vector<string_view>& lines, std::size_t term, std::size_t at, int depth, string& out) {
        out += "<dl>\n";
        std::size_t last = term;
        while (at) {
            out += "<dt>\n\n" + Inline(lines[term], 0) + "\n\n</dt>\n";
            while (at < lines.size() && DefinitionLine(lines[at])) {
                std::vector<string_view> inside{Trimmed(Trimmed(lines[at]).substr(1))};
                last = at;
                std::vector<string_view> more = Indented(lines, last);
                inside.insert(inside.end(), more.begin(), more.end());
                out += "<dd>\n\n" + Text(inside, depth + 1) + "\n</dd>\n";
                at = last + 1;
            }
            term = at;
            while (term < lines.size() && Trimmed(lines[term]).empty()) ++term;
            at = term < lines.size() ? DefinitionAfter(lines, term) : 0;
        }
        out += "</dl>\n\n";
        return last;
    }

    void FindAbbreviations(const std::vector<string_view>& lines) {
        constexpr std::size_t kMost = 200;
        for (const string_view line : lines) {
            if (!AbbreviationLine(line) || abbreviations_.size() >= kMost) continue;
            const std::size_t end = line.find("]:");
            abbreviations_[string(line.substr(2, end - 2))] = Trimmed(line.substr(end + 2));
        }
    }

    string Inline(string_view line, int depth) {
        if (depth > kDeepest) return string(line);
        string out;
        Line marks(line);
        const auto inside = [&](string_view open, string_view close, string_view before, string_view after, std::size_t& i, bool oneWord = false) {
            const string_view words = Between(marks, i, open, close, oneWord);
            if (words.empty()) return false;
            out += string(before) + Inline(words, depth + 1) + string(after);
            i += open.size() + words.size() + close.size();
            return true;
        };
        static constexpr string_view kHide = "<!--mdp color=#6e7781 background=#6e7781-->", kShow = "<!--/mdp-->"; // Shows when selected.
        for (std::size_t i = 0; i < line.size();) {
            const string_view rest = line.substr(i);
            const char c = line[i], before = i ? line[i - 1] : ' ';
            if (slack_ && c == '<') {
                const std::size_t end = marks.Find(">", i), bar = marks.Find("|", i);
                if (end != string_view::npos && bar < end) {
                    out += "[" + string(line.substr(bar + 1, end - bar - 1)) + "](" + Encoded(line.substr(i + 1, bar - i - 1)) + ")";
                    i = end + 1;
                    continue;
                }
            }
            if (const std::size_t past = Skip(marks, i)) {
                out.append(line.substr(i, past - i));
                i = past;
                continue;
            }
            if (c == '!' && Has(Sign::Embed)) {
                if (const string_view link = Between(marks, i, "![[", "]]"); !link.empty()) {
                    out += Link(link, true);
                    i += link.size() + 5;
                    continue;
                }
            }
            if (c == '[' && Has(Sign::WikiLink)) {
                if (const string_view link = Between(marks, i, "[[", "]]"); !link.empty() && link.find('[') == string_view::npos) {
                    out += Link(link, false);
                    i += link.size() + 4;
                    continue;
                }
            }
            if (c == '=' && Has(Sign::Highlight) && before != '=' && !rest.starts_with("===") && inside("==", "==", "<mark>", "</mark>", i)) continue;
            if (c == '%' && Has(Sign::PercentComment) && rest.starts_with("%%")) {
                if (const std::size_t end = marks.Find("%%", i + 2); end != string_view::npos) {
                    out += Comment(Trimmed(line.substr(i + 2, end - i - 2)));
                    i = end + 2;
                    continue;
                }
            }
            if (c == '|' && Has(Sign::BarSpoiler) && inside("||", "||", kHide, kShow, i)) continue;
            if (c == '>' && Has(Sign::RedditSpoiler) && inside(">!", "!<", kHide, kShow, i)) continue;
            if (c == '{' && Has(Sign::GitLabChange) && (inside("{+", "+}", "<ins>", "</ins>", i) || inside("{-", "-}", "<del>", "</del>", i))) continue;
            if (c == '^' && Has(Sign::RedditRaised)) {
                if (inside("^(", ")", "<sup>", "</sup>", i)) continue;
                if (i + 1 < line.size() && Word(line[i + 1])) {
                    const std::size_t end = std::min(line.find_first_of(" \t^", i + 1), line.size());
                    out += "<sup>" + string(line.substr(i + 1, end - i - 1)) + "</sup>";
                    i = end;
                    continue;
                }
            }
            if (c == '^' && Has(Sign::Superscript) && before != '[' && inside("^", "^", "<sup>", "</sup>", i, true)) continue;
            if (c == '~' && Has(Sign::Subscript) && before != '~' && !rest.starts_with("~~") && inside("~", "~", "<sub>", "</sub>", i, true)) continue;
            if (c == '^' && Has(Sign::BlockId) && before == ' ' && rest.size() > 1 && std::ranges::all_of(rest.substr(1), Word)) {
                out += Comment(rest);
                break;
            }
            if (discord_ && rest.starts_with("__") && inside("__", "__", "<ins>", "</ins>", i)) continue;
            if (slack_ && c == '*' && !Word(before) && inside("*", "*", "**", "**", i)) continue;
            if (slack_ && c == '~' && !Word(before) && inside("~", "~", "~~", "~~", i)) continue;
            if (!abbreviations_.empty() && Word(c) && !Word(before)) {
                const std::size_t end = std::min(static_cast<std::size_t>(std::find_if_not(line.begin() + static_cast<std::ptrdiff_t>(i), line.end(), Word) - line.begin()), line.size());
                const string word(line.substr(i, end - i));
                const auto known = abbreviations_.find(word);
                out += known == abbreviations_.end() ? word : "<abbr title=\"" + Escaped(known->second) + "\">" + word + "</abbr>";
                i = end;
                continue;
            }
            out += c;
            ++i;
        }
        return out;
    }

    string Link(string_view link, bool embed) {
        const std::size_t bar = link.find('|');
        const string_view target = Trimmed(link.substr(0, bar));
        string_view words = bar == string_view::npos ? target : Trimmed(link.substr(bar + 1));
        if (embed && Picture(target)) {
            const bool size = !words.empty() && bar != string_view::npos && std::ranges::all_of(words, [](char c) { return Digit(c) || c == 'x'; });
            if (size) return "<img src=\"" + Escaped(Encoded(target)) + "\" width=\"" + string(words.substr(0, words.find('x'))) + "\">";
            return "![" + string(bar == string_view::npos ? string_view{} : words) + "](" + Encoded(target) + ")";
        }
        const std::size_t hash = target.find('#');
        string address(target.substr(0, hash));
        if (!address.empty() && address.find_last_of('.') == string::npos) address += ".md";
        if (hash != string_view::npos) {
            string name = Lowered(target.substr(hash + 1));
            std::ranges::replace(name, ' ', '-');
            address += "#" + name;
            if (bar == string_view::npos && hash == 0) words = target.substr(1);
        }
        if (embed) report_.Add("notes shown inside other notes became links");
        return "[" + string(words) + "](" + Encoded(address) + ")";
    }

    Report& report_;
    std::array<bool, static_cast<std::size_t>(Sign::Count)> has_{};
    std::map<string, string, std::less<>> abbreviations_;
    bool discord_ = false, slack_ = false, anything_ = false, comment_ = false, noMoreComments_ = false;
};

} // namespace

Variant VariantGuess::Best() const { return static_cast<Variant>(std::ranges::max_element(share) - share.begin()); }

int VariantGuess::Percent(Variant variant) const {
    const double value = share[static_cast<std::size_t>(variant)];
    return value >= 1 ? 100 : std::min(99, static_cast<int>(std::lround(value * 100))); // Never sure by itself.
}

const char* VariantName(Variant variant) {
    static constexpr const char* kNames[kVariants] = {"GitHub", "Obsidian", "Pandoc", "MultiMarkdown", "Markdown Extra", "kramdown", "Quarto", "MDX", "MkDocs", "GitLab", "Discord", "Reddit", "Slack"};
    return kNames[static_cast<std::size_t>(variant)];
}

VariantGuess Certainly(Variant variant) {
    VariantGuess guess;
    guess.share = {};
    guess.share[static_cast<std::size_t>(variant)] = 1;
    return guess;
}

VariantGuess GuessVariant(string_view markdown) {
    if (markdown.starts_with("\xEF\xBB\xBF")) markdown.remove_prefix(3);
    const std::vector<string_view> lines = Split(markdown.substr(0, kSample));
    Counter counter;
    Verbatim verbatim(true);
    if (lines.size() > 1 && lines[0].starts_with("% ") && (lines[1].starts_with('%') || Trimmed(lines[1]).empty())) counter.See(Sign::TitleBlock);
    if (MetadataLines(lines)) counter.See(Sign::Metadata);
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const string_view line = lines[i];
        if (verbatim(line)) {
            if (verbatim.InFrontMatter() && (line.starts_with("format:") || line.starts_with("execute:") || line.starts_with("jupyter:") || line.starts_with("engine:"))) counter.See(Sign::QuartoMeta);
            if (const string_view fence = Fence(line); !fence.empty()) {
                const std::size_t open = line.find('{');
                if (open != string_view::npos && open + 1 < line.size() && Letter(line[open + 1]) && Trimmed(line).find('{') == fence.size()) counter.See(Sign::QuartoFence);
            }
            continue;
        }
        if (line.empty() || line.size() > kLongLine) continue;
        if (const auto callout = ReadCallout(line)) counter.See(callout->folds || !callout->title.empty() || !GitHubKind(callout->kind) ? Sign::Callout : Sign::GitHubAlert);
        if (ReadAdmonition(line)) counter.See(Sign::Admonition);
        if (!TabTitle(line).empty()) counter.See(Sign::ContentTab);
        if (Trimmed(line).starts_with(":::") && Trimmed(line).find_first_not_of(':') != string_view::npos) counter.See(line.find(".callout-") != string_view::npos || line.find(".panel-") != string_view::npos ? Sign::QuartoDiv : Sign::Div);
        if (DefinitionAfter(lines, i)) counter.See(Sign::Definition);
        if (AbbreviationLine(line)) counter.See(Sign::Abbreviation);
        if (ImportLine(line)) counter.See(Sign::Import);
        if (line[0] == '<' && line.size() > 2 && line[1] >= 'A' && line[1] <= 'Z' && Lowered(line.substr(1, 3)) != string(line.substr(1, 3)) && line.find_first_of("abcdefghijklmnopqrstuvwxyz") == 2) counter.See(Sign::Component);
        if (Trimmed(line) == ">>>") counter.See(Sign::GitLabQuote);
        if (line.starts_with("-# ")) counter.See(Sign::SmallText);
        if (Trimmed(line) == "%%") counter.See(Sign::PercentComment);
        if (ColonBraces(line)) counter.See(Sign::ColonBraces);
        if (HeadingBraces(line) != string_view::npos) counter.See(Sign::Braces);
        SeeInline(line, counter);
    }
    return counter.Result();
}

Converted VariantToMdp(string_view markdown, const VariantGuess& guess) {
    Report report;
    Converter converter(guess, report);
    if (!converter.Anything()) return {string(markdown), {}};
    if (markdown.starts_with("\xEF\xBB\xBF")) markdown.remove_prefix(3);
    string text = converter.Text(Split(markdown), 0);
    return {std::move(text), report.Take()};
}

LanguageGuess GuessLanguage(string_view text) {
    if (text.starts_with("\xEF\xBB\xBF")) text.remove_prefix(3);
    text = text.substr(0, kSample);
    if (text.starts_with("{\\rtf")) return {false, Format::Rtf, 99};
    enum { kPlain, kMarkdown, kBBCode, kHtml, kTextile, kWiki, kRest, kKinds };
    double score[kKinds] = {5};
    const auto see = [&](int kind, double weight, int& times) { // The same thing over and over proves little.
        if (++times <= 3) score[kind] += times == 1 ? weight : weight / 4;
    };
    const string lower = Lowered(text);
    const std::size_t start = lower.find_first_not_of(" \t\r\n");
    if (start != string::npos && (lower.compare(start, 14, "<!doctype html") == 0 || lower.compare(start, 5, "<html") == 0)) return {false, Format::Html, 99};
    const auto holds = [&](string_view what) { return lower.find(what) != string::npos; };
    for (const string_view tag : {"b", "i", "u", "url", "quote", "color", "size", "img", "list", "code", "spoiler", "center"}) {
        const string name(tag);
        if (holds("[/" + name + "]") && (holds("[" + name + "]") || holds("[" + name + "="))) score[kBBCode] += 5;
    }
    for (const string_view tag : {"p", "div", "a", "ul", "table", "h1", "h2", "span", "body", "head"}) {
        const string name(tag);
        if (holds("</" + name + ">") && (holds("<" + name + ">") || holds("<" + name + " "))) score[kHtml] += 3;
    }
    const std::vector<string_view> lines = Split(text);
    Verbatim verbatim(true);
    int seen[16] = {};
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const string_view line = lines[i], trimmed = Trimmed(line);
        const bool code = !Fence(line).empty();
        if (code) see(kMarkdown, 4.5, seen[0]);
        if (verbatim(line) || trimmed.empty() || line.size() > kLongLine) continue;
        if (Heading(line)) see(kMarkdown, 2, seen[1]); // Also a comment in many languages.
        if (const std::size_t link = line.find("]("); link != string_view::npos && line.find('[') < link && line.find(')', link) != string_view::npos) see(kMarkdown, 4.5, seen[2]);
        if (const std::size_t bold = line.find("**"); bold != string_view::npos && !Between(line, bold, "**", "**").empty()) see(kMarkdown, 3, seen[3]);
        if (trimmed.starts_with("- [ ] ") || trimmed.starts_with("- [x] ")) see(kMarkdown, 5, seen[4]);
        if (trimmed.starts_with("|") && trimmed.find_first_not_of("|-: ") == string_view::npos && trimmed.find("--") != string_view::npos) see(kMarkdown, 5, seen[5]);
        if (line.size() > 4 && line.starts_with("==") && trimmed.ends_with("==") && trimmed.find_first_not_of('=') != string_view::npos) see(kWiki, 5, seen[6]);
        if (const std::size_t bold = line.find("'''"); bold != string_view::npos && !Between(line, bold, "'''", "'''").empty()) see(kWiki, 4, seen[7]);
        if (line.find("[[") != string_view::npos && line.find("]]") != string_view::npos) see(kWiki, 3, seen[8]);
        if (line.starts_with("{|") || line.starts_with("{{")) see(kWiki, 4, seen[9]);
        if (line.size() > 4 && ((line[0] == 'h' && line[1] >= '1' && line[1] <= '6' && line.substr(2).starts_with(". ")) || line.starts_with("bq. ") || line.starts_with("bc. "))) see(kTextile, 6, seen[10]);
        if (const std::size_t link = line.find("\":http"); link != string_view::npos && line.find('"') < link) see(kTextile, 5, seen[11]);
        if (line.starts_with(".. ") && line.find("::") != string_view::npos) see(kRest, 7, seen[12]);
        if (i > 0 && trimmed.size() >= 4 && trimmed.size() >= Trimmed(lines[i - 1]).size() && !Trimmed(lines[i - 1]).empty() && string_view("=-~^\"").find(trimmed[0]) != string_view::npos &&
            trimmed.find_first_not_of(trimmed[0]) == string_view::npos) see(kRest, trimmed[0] == '=' || trimmed[0] == '-' ? 1.5 : 4, seen[13]);
        if (line.find("`_") != string_view::npos || line.find(":ref:`") != string_view::npos || line.find(":doc:`") != string_view::npos) see(kRest, 5, seen[14]);
    }
    const int best = static_cast<int>(std::max_element(score, score + kKinds) - score);
    double sum = 0;
    for (const double each : score) sum += std::exp(each - score[best]);
    LanguageGuess guess{best == kMarkdown, {}, std::min(99, static_cast<int>(std::lround(100 / sum)))};
    if (best >= kBBCode) guess.format = std::array{Format::BBCode, Format::Html, Format::Textile, Format::MediaWiki, Format::ReStructuredText}[static_cast<std::size_t>(best - kBBCode)];
    return guess;
}

} // namespace mdpp::convert
