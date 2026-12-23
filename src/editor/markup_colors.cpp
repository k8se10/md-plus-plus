#include "markup_colors.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <string>

namespace mdpp::editor {
namespace {

// What stays open from one line to the next.
enum State { kInBold = 1, kInItalic = 2, kInLink = 4, kInHeading = 8, kInCode = 16, kInComment = 32, kInTag = 64 };

bool IsLetter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
bool IsDigit(char c) { return c >= '0' && c <= '9'; }
bool IsWord(char c) { return IsLetter(c) || IsDigit(c) || static_cast<unsigned char>(c) >= 0x80; }

std::string Lower(std::string_view text) {
    std::string lower(text);
    for (char& c : lower) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    }
    return lower;
}

class LineStyler {
public:
    LineStyler(Highlight language, std::string_view line, std::string_view next, int state, unsigned char* styles)
        : language_(language), line_(line), next_(next), state_(state), styles_(styles) {}

    int Run() {
        std::fill_n(styles_, line_.size(), static_cast<unsigned char>(kPlainText));
        if (!(state_ & (kInCode | kInComment | kInTag))) Starts();
        if (whole_) return state_;
        while (at_ < line_.size()) {
            if (state_ & kInComment) Until("-->", kInComment, kComment);
            else if (state_ & kInTag) FinishTag();
            else if (!(HasTags() && Tag()) && !((state_ & kInCode) ? false : Inline())) Take(1, Current());
        }
        return state_;
    }

private:
    bool HasTags() const { return language_ == Highlight::Html || language_ == Highlight::BBCode || language_ == Highlight::MediaWiki || language_ == Highlight::Textile; }
    std::string_view Rest() const { return line_.substr(at_); }

    unsigned char Current() const {
        if (state_ & kInCode) return kCode;
        if (state_ & kInHeading) return kHeading;
        if (state_ & kInLink) return kLink;
        const int weight = state_ & (kInBold | kInItalic);
        return weight == (kInBold | kInItalic) ? kBoldItalic : weight == kInBold ? kBold : weight == kInItalic ? kItalic : kPlainText;
    }

    void Take(std::size_t count, unsigned char style) {
        count = std::min(count, line_.size() - at_);
        std::fill_n(styles_ + at_, count, style);
        at_ += count;
    }

    void All(unsigned char style) {
        Take(line_.size() - at_, style);
        whole_ = true;
    }

    void Until(std::string_view end, int flag, unsigned char style) {
        const std::size_t found = Rest().find(end);
        if (found == std::string_view::npos) return Take(line_.size(), style);
        Take(found + end.size(), style);
        state_ &= ~flag;
    }

    void Set(int flag, bool on) { state_ = on ? state_ | flag : state_ & ~flag; }

    // What only counts at the start of a line.
    void Starts() {
        const std::size_t indent = std::min(line_.find_first_not_of(" \t"), line_.size());
        const std::string_view words = line_.substr(indent);
        const auto run = [&](std::string_view marks) { return std::min(words.find_first_not_of(marks), words.size()); };
        if (words.empty()) return;
        if (language_ == Highlight::MediaWiki) {
            if (words[0] == '=' && line_.find_last_not_of(" \t") != 0 && line_[line_.find_last_not_of(" \t")] == '=') return All(kHeading);
            if (words.starts_with("{|") || words.starts_with("|}") || words.starts_with("|-")) return All(kMark);
            if (words.starts_with("----")) return All(kMark);
            Take(indent == 0 || words[0] == '|' || words[0] == '!' ? indent + run("*#:;|!") : 0, kMark);
        } else if (language_ == Highlight::Textile) {
            const std::size_t dot = words.find(". ");
            const std::size_t name = std::min(words.find_first_of("(.{[ <>="), words.size());
            const std::string block = Lower(words.substr(0, name));
            const bool heading = block.size() == 2 && block[0] == 'h' && block[1] >= '1' && block[1] <= '6';
            if (dot != std::string_view::npos && words.substr(name, dot - name).find(' ') == std::string_view::npos) {
                if (heading) return All(kHeading);
                if (block == "bc" || block == "pre") {
                    Take(indent + dot + 2, kMark);
                    return All(kCode);
                }
                if (block == "p" || block == "bq") return Take(indent + dot + 2, kMark);
            }
            const std::size_t marks = run("*#");
            if (marks > 0 && words.substr(marks).starts_with(' ')) Take(indent + marks, kMark);
        } else if (language_ == Highlight::ReStructuredText) {
            const auto underline = [](std::string_view line) {
                while (line.ends_with(' ')) line.remove_suffix(1);
                return line.size() >= 3 && std::string_view("=-~^\"'#*+.`:_").find(line[0]) != std::string_view::npos && line.find_first_not_of(line[0]) == std::string_view::npos;
            };
            if (underline(line_)) return All(kHeading);
            if (indent == 0 && underline(next_) && next_.size() + 1 >= line_.size() && !words.starts_with("..")) return All(kHeading);
            if (words.starts_with(".. ")) {
                const std::size_t end = words.find("::");
                if (end == std::string_view::npos && !words.starts_with(".. _") && !words.starts_with(".. [")) return All(kComment);
                Take(indent + (end == std::string_view::npos ? words.size() : end + 2), kMark);
            } else if (words[0] == ':' && words.find(':', 1) != std::string_view::npos && !words.substr(1).starts_with(' ')) {
                Take(indent + words.find(':', 1) + 1, kMark);
            } else if (std::string_view("-*+").find(words[0]) != std::string_view::npos && words.substr(1).starts_with(' ')) {
                Take(indent + 1, kMark);
            }
        }
    }

    // [b] and <b>. True if something was taken.
    bool Tag() {
        const bool square = language_ == Highlight::BBCode;
        const std::string_view rest = Rest();
        if (!square && rest.starts_with("<!--") && !(state_ & kInCode)) {
            state_ |= kInComment;
            return true;
        }
        if (!square && rest[0] == '&' && !(state_ & kInCode)) {
            const std::size_t end = rest.substr(0, 12).find(';');
            if (end == std::string_view::npos || end < 2 || rest.substr(1, end - 1).find(' ') != std::string_view::npos) return false;
            Take(end + 1, kMark);
            return true;
        }
        if (rest[0] != (square ? '[' : '<')) return false;
        const bool closing = rest.substr(1).starts_with('/');
        std::size_t end = closing ? 2 : 1;
        const std::size_t begin = end;
        while (end < rest.size() && (IsLetter(rest[end]) || (end > begin && IsDigit(rest[end])) || (square && rest[end] == '*'))) ++end;
        const std::string name = Lower(rest.substr(begin, end - begin));
        if (!square && rest.starts_with("<!") && rest.size() > 2 && IsLetter(rest[2])) { // <!doctype html>
            state_ |= kInTag;
            return true;
        }
        if (name.empty()) return false;
        const std::size_t close = rest.find(square ? ']' : '>', end);
        if (square && (close == std::string_view::npos || (rest[end] != ']' && rest[end] != '=' && rest[end] != ' '))) return false;

        const auto is = [&](std::initializer_list<std::string_view> names) { return std::ranges::find(names, name) != names.end(); };
        const int flag = is({"code", "icode", "pre", "nowiki", "syntaxhighlight", "script", "style", "tt", "kbd"}) ? kInCode
                         : is({"b", "strong"})                                                             ? kInBold
                         : is({"i", "em"})                                                                 ? kInItalic
                         : is({"a", "url", "email", "img"}) && !(name == "img" && !square)                 ? kInLink
                         : is({"h1", "h2", "h3", "h4", "h5", "h6", "heading"})                             ? kInHeading
                                                                                                           : 0;
        // Code shows everything as it is, up to its own end.
        if ((state_ & kInCode) && !(closing && flag == kInCode)) return false;
        if (square) {
            Take(close + 1, kMark);
        } else {
            Take(end, kMark);
            state_ |= kInTag;
            FinishTag();
        }
        const bool empty = !square && at_ >= 2 && line_.substr(at_ - 2, 2) == "/>";
        if (flag && !empty) Set(flag, !closing);
        return true;
    }

    // The attributes, up to and including the >.
    void FinishTag() {
        char quote = 0;
        while (at_ < line_.size()) {
            const char c = line_[at_];
            if (quote) {
                Take(1, kLink);
                if (c == quote) quote = 0;
            } else if (c == '"' || c == '\'') {
                quote = c;
                Take(1, kLink);
            } else {
                Take(1, kMark);
                if (c == '>') {
                    state_ &= ~kInTag;
                    return;
                }
            }
        }
    }

    // A pair of marks on one line: *bold*. The words inside touch both marks.
    bool Pair(std::string_view mark, unsigned char style, bool atWords = true) {
        const std::string_view rest = Rest();
        if (!rest.starts_with(mark) || rest.size() <= mark.size() * 2 || rest[mark.size()] == ' ') return false;
        if (atWords && at_ > 0 && IsWord(line_[at_ - 1])) return false;
        for (std::size_t end = rest.find(mark, mark.size() + 1); end != std::string_view::npos; end = rest.find(mark, end + 1)) {
            const std::size_t after = end + mark.size();
            if (rest[end - 1] == ' ' || (atWords && after < rest.size() && IsWord(rest[after]))) continue;
            Take(mark.size(), kMark);
            Take(end - mark.size(), style);
            Take(mark.size(), kMark);
            return true;
        }
        return false;
    }

    bool Between(std::string_view open, std::string_view close, unsigned char style) {
        const std::string_view rest = Rest();
        const std::size_t end = rest.starts_with(open) ? rest.find(close, open.size()) : std::string_view::npos;
        if (end == std::string_view::npos) return false;
        Take(open.size(), kMark);
        Take(end - open.size(), style);
        Take(close.size(), kMark);
        return true;
    }

    bool Inline() {
        const std::string_view rest = Rest();
        switch (language_) {
        case Highlight::Textile:
            if (rest[0] == '|') return Take(1, kMark), true;
            if (rest[0] == '"') {
                const std::size_t end = rest.find("\":");
                if (end == std::string_view::npos || end < 2) return false;
                Take(std::min(rest.find(' ', end), rest.size()), kLink);
                return true;
            }
            return Pair("**", kBold) || Pair("*", kBold) || Pair("__", kItalic) || Pair("_", kItalic) || Pair("@", kCode);
        case Highlight::MediaWiki:
            if (rest.starts_with("'''")) return Take(3, kMark), state_ ^= kInBold, EndQuotes(), true;
            if (rest.starts_with("''")) return Take(2, kMark), state_ ^= kInItalic, EndQuotes(), true;
            if (rest.starts_with("||") || rest.starts_with("!!")) return Take(2, kMark), true;
            return Between("[[", "]]", kLink) || Between("{{", "}}", kComment) || ((rest.starts_with("[http") || rest.starts_with("[//")) && Between("[", "]", kLink));
        case Highlight::ReStructuredText:
            if (rest.starts_with("``")) return Between("``", "``", kCode);
            if (rest[0] == '`') {
                const std::size_t end = rest.find('`', 1);
                if (end == std::string_view::npos) return false;
                Take(end + 1, kLink);
                while (Rest().starts_with('_')) Take(1, kLink);
                return true;
            }
            return Pair("**", kBold) || Pair("*", kItalic);
        case Highlight::Rtf: {
            if (rest[0] == '{' || rest[0] == '}') return Take(1, kMark), true;
            if (rest[0] != '\\' || rest.size() < 2) return false;
            std::size_t end = 1;
            if (IsLetter(rest[1])) {
                while (end < rest.size() && IsLetter(rest[end])) ++end;
                while (end < rest.size() && (IsDigit(rest[end]) || (rest[end] == '-' && !IsDigit(rest[end - 1])))) ++end;
            } else {
                end = rest[1] == '\'' ? 4 : 2;
            }
            Take(end, kMark);
            return true;
        }
        default: return false;
        }
    }

    // Wiki quotes never go past their line.
    void EndQuotes() {
        if (at_ == line_.size()) state_ &= ~(kInBold | kInItalic);
        else quotes_ = true;
    }

public:
    int Finish(int state) const { return quotes_ ? state & ~(kInBold | kInItalic) : state; }

private:
    Highlight language_;
    std::string_view line_, next_;
    int state_;
    unsigned char* styles_;
    std::size_t at_ = 0;
    bool whole_ = false;
    bool quotes_ = false;
};

struct Named {
    std::string_view name;
    unsigned value;
};
constexpr Named kNames[] = {
    {"aqua", 0x00FFFF}, {"black", 0x000000}, {"blue", 0x0000FF}, {"brown", 0xA52A2A}, {"coral", 0xFF7F50}, {"crimson", 0xDC143C}, {"cyan", 0x00FFFF},
    {"darkblue", 0x00008B}, {"darkgreen", 0x006400}, {"darkorange", 0xFF8C00}, {"darkred", 0x8B0000}, {"deeppink", 0xFF1493}, {"deepskyblue", 0x00BFFF},
    {"dodgerblue", 0x1E90FF}, {"firebrick", 0xB22222}, {"forestgreen", 0x228B22}, {"fuchsia", 0xFF00FF}, {"gold", 0xFFD700}, {"gray", 0x808080},
    {"green", 0x008000}, {"grey", 0x808080}, {"hotpink", 0xFF69B4}, {"indigo", 0x4B0082}, {"khaki", 0xF0E68C}, {"lavender", 0xE6E6FA},
    {"lightblue", 0xADD8E6}, {"lightgray", 0xD3D3D3}, {"lightgreen", 0x90EE90}, {"lightgrey", 0xD3D3D3}, {"lightyellow", 0xFFFFE0}, {"lime", 0x00FF00},
    {"limegreen", 0x32CD32}, {"magenta", 0xFF00FF}, {"maroon", 0x800000}, {"navy", 0x000080}, {"olive", 0x808000}, {"orange", 0xFFA500},
    {"orangered", 0xFF4500}, {"orchid", 0xDA70D6}, {"pink", 0xFFC0CB}, {"plum", 0xDDA0DD}, {"purple", 0x800080}, {"red", 0xFF0000},
    {"royalblue", 0x4169E1}, {"salmon", 0xFA8072}, {"seagreen", 0x2E8B57}, {"silver", 0xC0C0C0}, {"skyblue", 0x87CEEB}, {"slateblue", 0x6A5ACD},
    {"slategray", 0x708090}, {"steelblue", 0x4682B4}, {"tan", 0xD2B48C}, {"teal", 0x008080}, {"tomato", 0xFF6347}, {"turquoise", 0x40E0D0},
    {"violet", 0xEE82EE}, {"white", 0xFFFFFF}, {"yellow", 0xFFFF00}, {"yellowgreen", 0x9ACD32}};

COLORREF FromHex(unsigned rgb) { return RGB(rgb >> 16 & 0xFF, rgb >> 8 & 0xFF, rgb & 0xFF); }

struct Colors {
    std::optional<COLORREF> text, background;
};

// name=value pairs, with or without quotes.
std::string_view Setting(std::string_view tag, std::string_view name) {
    for (std::size_t at = tag.find(name); at != std::string_view::npos; at = tag.find(name, at + 1)) {
        const std::size_t begin = at + name.size();
        if (at == 0 || IsWord(tag[at - 1]) || tag[at - 1] == '-' || begin >= tag.size() || tag[begin] != '=') continue;
        std::string_view value = tag.substr(begin + 1);
        if (value.starts_with('"') || value.starts_with('\'')) return value.substr(1, value.find(value[0], 1) - 1);
        return value.substr(0, value.find_first_of(" >"));
    }
    return {};
}

Colors FromCss(std::string_view css) {
    Colors colors;
    while (!css.empty()) {
        const std::string_view rule = css.substr(0, css.find(';'));
        css.remove_prefix(std::min(rule.size() + 1, css.size()));
        const std::size_t colon = rule.find(':');
        if (colon == std::string_view::npos) continue;
        std::string name = Lower(rule.substr(0, colon));
        std::erase(name, ' ');
        if (name == "color") colors.text = ParseColor(rule.substr(colon + 1));
        else if (name == "background" || name == "background-color") colors.background = ParseColor(rule.substr(colon + 1));
    }
    return colors;
}

double Light(COLORREF color) { // Relative luminance, as WCAG defines it.
    const auto part = [](int value) {
        const double c = value / 255.0;
        return c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
    };
    return 0.2126 * part(GetRValue(color)) + 0.7152 * part(GetGValue(color)) + 0.0722 * part(GetBValue(color));
}

constexpr double kLeastContrast = 3.0, kTextContrast = 4.5; // WCAG's for large text and signs, and for any text.

double Contrast(COLORREF one, COLORREF other) {
    const double a = Light(one), b = Light(other);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

COLORREF Mix(COLORREF from, COLORREF to, int part, int whole) {
    const auto mix = [&](int a, int b) { return (a * (whole - part) + b * part) / whole; };
    return RGB(mix(GetRValue(from), GetRValue(to)), mix(GetGValue(from), GetGValue(to)), mix(GetBValue(from), GetBValue(to)));
}

template <typename Good> COLORREF Moved(COLORREF color, COLORREF towards, Good good) { // As little as is good.
    constexpr int kSteps = 10;
    for (int step = 0; step < kSteps; ++step) {
        const COLORREF tried = Mix(color, towards, step, kSteps);
        if (good(tried)) return tried;
    }
    return towards;
}

} // namespace

int StyleMarkupLine(Highlight language, std::string_view line, std::string_view next, int state, unsigned char* styles) {
    if (language == Highlight::None || language == Highlight::Markdown) return 0;
    LineStyler styler(language, line, next, state, styles);
    return styler.Finish(styler.Run());
}

std::optional<COLORREF> ParseColor(std::string_view text) {
    std::string value = Lower(text);
    std::erase_if(value, [](char c) { return c == ' ' || c == '"' || c == '\''; });
    if (value.starts_with('#')) {
        unsigned rgb = 0;
        const auto read = std::from_chars(value.data() + 1, value.data() + value.size(), rgb, 16);
        if (read.ptr != value.data() + value.size()) return std::nullopt;
        if (value.size() == 4) return FromHex((rgb >> 8 & 0xF) * 0x110000 | (rgb >> 4 & 0xF) * 0x1100 | (rgb & 0xF) * 0x11);
        return value.size() == 7 ? std::optional(FromHex(rgb)) : std::nullopt;
    }
    if (value.starts_with("rgb(") || value.starts_with("rgba(")) {
        int parts[3] = {};
        const char* at = value.data() + value.find('(') + 1;
        const char* const end = value.data() + value.size();
        for (int& part : parts) {
            const auto read = std::from_chars(at, end, part);
            if (read.ec != std::errc() || read.ptr == end || part < 0 || part > 255) return std::nullopt;
            at = read.ptr + 1;
        }
        return RGB(parts[0], parts[1], parts[2]);
    }
    const auto named = std::ranges::find(kNames, std::string_view(value), &Named::name);
    return named == std::end(kNames) ? std::nullopt : std::optional(FromHex(named->value));
}

std::vector<Tint> FindTints(Highlight language, std::string_view text) {
    struct Open {
        std::string name;
        std::size_t tag, begin;
        Colors colors;
    };
    constexpr std::size_t kMostOpen = 64, kLongestTag = 1000;
    std::vector<Open> open;
    std::vector<Tint> tints;
    const auto close = [&](std::string_view name, std::size_t begin, std::size_t end) {
        const auto found = std::ranges::find(open.rbegin(), open.rend(), name, &Open::name);
        if (found == open.rend()) return;
        const Open opened = *found;
        open.erase(std::next(found).base(), open.end());
        if (!opened.colors.text && !opened.colors.background && language != Highlight::Markdown) return;
        if (language == Highlight::Markdown) { // Other languages style their own marks.
            tints.push_back({opened.tag, opened.begin, Tint::Kind::Mark, 0});
            tints.push_back({begin, end, Tint::Kind::Mark, 0});
        }
        if (opened.colors.text) tints.push_back({opened.begin, begin, Tint::Kind::Text, *opened.colors.text});
        if (opened.colors.background) tints.push_back({opened.begin, begin, Tint::Kind::Background, *opened.colors.background});
    };
    std::size_t next = 0;
    const auto start = [&](std::string name, std::size_t tag, std::size_t begin, const Colors& colors) {
        next = begin; // A mark that is still being written can reach into the one after it.
        if (open.size() < kMostOpen) open.push_back({std::move(name), tag, begin, colors});
    };
    const char first = language == Highlight::BBCode ? '[' : language == Highlight::Textile ? '%' : '<';
    if (language == Highlight::None || language == Highlight::ReStructuredText || language == Highlight::Rtf) return tints;
    for (std::size_t at = text.find(first); at != std::string_view::npos; at = text.find(first, next)) {
        next = at + 1;
        const std::string_view rest = text.substr(at, kLongestTag);
        if (language == Highlight::Markdown) {
            constexpr std::string_view kOpen = "<!--mdp ", kClose = "<!--/mdp-->";
            if (rest.starts_with(kClose)) {
                close("mdp", at, at + kClose.size());
            } else if (rest.starts_with(kOpen)) {
                const std::size_t end = rest.find("-->");
                if (end == std::string_view::npos) continue;
                const std::string_view tag = rest.substr(0, end);
                start("mdp", at, at + end + 3, {ParseColor(Setting(tag, "color")), ParseColor(Setting(tag, "background"))});
            } else if (rest.starts_with("<!--")) { // Any other comment, the line that says it is an MDP too.
                const std::size_t end = text.find("-->", at + 4);
                if (end == std::string_view::npos) break; // Nothing after it closes either.
                tints.push_back({at, end + 3, Tint::Kind::Mark, 0});
                next = end + 3;
            }
        } else if (language == Highlight::Textile) {
            if (!open.empty()) close("%", at, at + 1);
            else if (const std::size_t end = rest.find('}'); rest.starts_with("%{") && end != std::string_view::npos) start("%", at, at + end + 1, FromCss(rest.substr(2, end - 2)));
        } else {
            const std::size_t end = rest.find(first == '[' ? ']' : '>');
            if (end == std::string_view::npos) continue;
            const std::string tag = Lower(rest.substr(0, end));
            const bool closing = tag.size() > 1 && tag[1] == '/';
            const std::size_t from = closing ? 2 : 1;
            const std::string name = tag.substr(from, std::min(tag.find_first_of(" =/", from), tag.size()) - from);
            if (closing) {
                close(name, at, at + end + 1);
            } else if (first == '[') {
                const std::size_t equals = tag.find('=');
                const auto color = equals == std::string::npos ? std::nullopt : ParseColor(std::string_view(tag).substr(equals + 1));
                if (name == "color") start(name, at, at + end + 1, {color, {}});
                else if (name == "highlight" || name == "bgcolor" || name == "background" || name == "mark") start(name, at, at + end + 1, {{}, color});
            } else if (name == "span" || name == "font" || name == "mark" || name == "p" || name == "div" || name == "td" || name == "th") {
                Colors colors = FromCss(Setting(tag, "style"));
                if (name == "font" && !colors.text) colors.text = ParseColor(Setting(tag, "color"));
                start(name, at, at + end + 1, colors);
            }
        }
    }
    std::ranges::stable_sort(tints, {}, &Tint::begin);
    return tints;
}

COLORREF Readable(COLORREF color, COLORREF page, COLORREF text) {
    return Moved(color, text, [&](COLORREF c) { return Contrast(c, page) >= kLeastContrast; });
}

std::vector<Tint> PaintedOn(const Paper& paper, const std::vector<Tint>& tints) {
    std::vector<Tint> painted, inks, highlights; // The last two: what the current place lies in, innermost last.
    const auto on = [&](COLORREF color, COLORREF back) {
        return Moved(color, paper.text, [&](COLORREF c) { return Contrast(c, back) >= kTextContrast && Contrast(c, paper.page) >= kLeastContrast; });
    };
    for (Tint tint : tints) {
        for (auto* around : {&inks, &highlights}) {
            while (!around->empty() && around->back().end <= tint.begin) around->pop_back();
        }
        if (tint.kind == Tint::Kind::Background) {
            const auto shown = [&](COLORREF c) { return Mix(paper.page, c, paper.alpha, 255); };
            tint.color = Moved(tint.color, paper.page, [&](COLORREF c) { return Contrast(shown(c), paper.text) >= kTextContrast; });
            painted.push_back(tint);
            highlights.push_back({tint.begin, tint.end, tint.kind, shown(tint.color)});
            painted.push_back({tint.begin, tint.end, Tint::Kind::Text, on(inks.empty() ? paper.text : inks.back().color, highlights.back().color)});
            continue;
        }
        if (tint.kind == Tint::Kind::Text) inks.push_back(tint);
        else tint.color = paper.muted;
        if (!highlights.empty()) tint.color = on(tint.color, highlights.back().color);
        else if (tint.kind == Tint::Kind::Text) tint.color = Readable(tint.color, paper.page, paper.text);
        painted.push_back(tint);
    }
    return painted;
}

} // namespace mdpp::editor
