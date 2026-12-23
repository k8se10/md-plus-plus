#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "../src/editor/markup_colors.h"

using namespace mdpp::editor;

namespace {
int failures = 0;
void Equal(const char* name, const std::string& got, const std::string& want) {
    if (got != want) ++failures, std::printf("FAIL %s\n  got  %s\n  want %s\n", name, got.c_str(), want.c_str());
}

// One letter per byte: . plain, m mark, h heading, b, i, B bold italic, l link, c code, x comment.
std::string Styles(Highlight language, const std::string& line, int& state, const std::string& next = {}) {
    std::string styles(line.size(), '?');
    state = StyleMarkupLine(language, line, next, state, reinterpret_cast<unsigned char*>(styles.data()));
    for (char& c : styles) c = c == 0 ? '.' : c >= kMark && c < kMarkupStyleEnd ? "mhbiBlcx"[c - kMark] : '?';
    return styles;
}
std::string One(Highlight language, const std::string& line, const std::string& next = {}) {
    int state = 0;
    return Styles(language, line, state, next);
}

std::string Tints(Highlight language, const std::string& text) {
    std::string out;
    for (const Tint& tint : FindTints(language, text)) {
        if (tint.kind == Tint::Kind::Mark) continue;
        char color[16];
        std::snprintf(color, sizeof color, "%02x%02x%02x ", GetRValue(tint.color), GetGValue(tint.color), GetBValue(tint.color));
        out += (tint.kind == Tint::Kind::Text ? "" : "behind ") + text.substr(tint.begin, tint.end - tint.begin) + "=" + color;
    }
    return out;
}
} // namespace

double Contrast(COLORREF one, COLORREF other) {
    const auto light = [](COLORREF color) {
        const auto part = [](int value) { return value <= 10 ? value / 255.0 / 12.92 : std::pow((value / 255.0 + 0.055) / 1.055, 2.4); };
        return 0.2126 * part(GetRValue(color)) + 0.7152 * part(GetGValue(color)) + 0.0722 * part(GetBValue(color));
    };
    const double a = light(one), b = light(other);
    return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

// Any words on any highlight can be read, and are never the page's colour, which is a hole in the glass.
void Painting() {
    const Paper papers[] = {{RGB(13, 17, 23), RGB(240, 246, 252), RGB(145, 152, 161), 95}, {RGB(255, 255, 255), RGB(31, 35, 40), RGB(89, 99, 110), 255}};
    std::vector<COLORREF> colors;
    for (int r = 0; r <= 255; r += 51) for (int g = 0; g <= 255; g += 51) for (int b = 0; b <= 255; b += 51) colors.push_back(RGB(r, g, b));
    for (const Paper& paper : papers) {
        const auto shown = [&](COLORREF color) {
            const auto mix = [&](int a, int b) { return (a * (255 - paper.alpha) + b * paper.alpha) / 255; };
            return RGB(mix(GetRValue(paper.page), GetRValue(color)), mix(GetGValue(paper.page), GetGValue(color)), mix(GetBValue(paper.page), GetBValue(color)));
        };
        int unread = 0, holes = 0;
        for (const COLORREF back : colors) {
            for (const COLORREF text : colors) {
                const auto tints = PaintedOn(paper, {{0, 9, Tint::Kind::Text, text}, {0, 9, Tint::Kind::Background, back}});
                if (tints.size() != 3 || tints[1].kind != Tint::Kind::Background || tints[2].kind != Tint::Kind::Text) {
                    Equal("a highlight, then its words", "other", "");
                    return;
                }
                unread += Contrast(tints[2].color, shown(tints[1].color)) < 4.5;
                holes += Contrast(tints[2].color, paper.page) < 3;
            }
        }
        Equal("words on highlights are readable", std::to_string(unread), "0");
        Equal("words are not holes in the glass", std::to_string(holes), "0");
    }
    const Paper& light = papers[1];
    const auto plain = PaintedOn(light, {{0, 9, Tint::Kind::Background, RGB(255, 241, 138)}});
    Equal("a pale highlight keeps its colour", plain[0].color == RGB(255, 241, 138) && plain[1].color == light.text ? "kept" : "changed", "kept");
    const auto after = PaintedOn(light, {{0, 4, Tint::Kind::Background, 0}, {4, 9, Tint::Kind::Text, RGB(0, 0, 200)}});
    Equal("a highlight ends where it ends", after.back().color == RGB(0, 0, 200) ? "same" : "changed", "same");
}

int main() {
    Equal("bbcode", One(Highlight::BBCode, "a [b]c[i]d[/i][/b] [x"), "..mmmbmmmBmmmmmmmm...");
    Equal("bbcode code is raw", One(Highlight::BBCode, "[code][b][/code]"), "mmmmmmcccmmmmmmm");
    Equal("html", One(Highlight::Html, "<b class=\"x\">y</b>&amp;<!--z-->"), "mmmmmmmmmlllmbmmmmmmmmmxxxxxxxx");
    Equal("textile heading", One(Highlight::Textile, "h2. T"), "hhhhh");
    Equal("textile", One(Highlight::Textile, "* a *b* 2*3*4"), "m...mbm......");
    Equal("wiki", One(Highlight::MediaWiki, "* '''a''' [[b|c]]"), "m.mmmbmmm.mmlllmm");
    Equal("wiki heading", One(Highlight::MediaWiki, "== T =="), "hhhhhhh");
    Equal("rst heading", One(Highlight::ReStructuredText, "Title", "====="), "hhhhh");
    Equal("rst", One(Highlight::ReStructuredText, "a **b** ``c``"), "..mmbmm.mmcmm");
    Equal("rtf", One(Highlight::Rtf, "{\\b x}"), "mmm..m");
    int state = 0;
    Styles(Highlight::Html, "<!-- a", state);
    Equal("a comment goes on", Styles(Highlight::Html, "b --> c", state), "xxxxx..");

    // A mark that is still being written takes the next "-->", which is inside another one.
    Equal("unfinished mark", Tints(Highlight::Markdown, "<!--mdp color=red <!--mdp color=blue-->b<!--/mdp-->"), "b=ff0000 ");
    Equal("unfinished mark before an end", Tints(Highlight::Markdown, "<!--mdp background=#fde <!--/mdp--> x"), "");
    Equal("mdp colour", Tints(Highlight::Markdown, "<!--mdp color=red background=#ff0-->a<!--/mdp-->"), "a=ff0000 behind a=ffff00 ");
    Equal("bbcode colour", Tints(Highlight::BBCode, "[color=#0969da]a[/color]"), "a=0969da ");
    Equal("html colour", Tints(Highlight::Html, "<span style='color:rgb(1,2,3); background-color: teal'>a</span>"), "a=010203 behind a=008080 ");
    Equal("textile colour", Tints(Highlight::Textile, "%{color:blue;}a%"), "a=0000ff ");
    Equal("inner colour comes last", Tints(Highlight::BBCode, "[color=red]a[color=blue]b[/color][/color]"), "a[color=blue]b[/color]=ff0000 b=0000ff ");
    Equal("a comment is a mark", std::to_string(FindTints(Highlight::Markdown, "<!--mdp-type mdp=1-->\n\na <!-- b\nc --> d <!-- e").size()), "2");
    Equal("a colour after a comment", Tints(Highlight::Markdown, "<!-- <!--mdp color=blue--> --><!--mdp color=red-->a<!--/mdp-->"), "a=ff0000 ");
    Equal("not a colour", Tints(Highlight::BBCode, "[color=x;y]a[/color][color=red]b"), "");
    Equal("readable colours stay", Readable(RGB(0, 0, 200), RGB(255, 255, 255), 0) == RGB(0, 0, 200) ? "same" : "changed", "same");
    Equal("black on a dark page is lifted", Readable(0, RGB(13, 17, 23), RGB(240, 246, 252)) != 0 ? "lifted" : "black", "lifted");
    Painting();

    // Any text at all, and never outside the line.
    std::mt19937 random(1);
    const std::string pieces = "[]<>/*'\"=|\\{}`_@%&;:!-.#~ ab1\xC3\xA9";
    for (int round = 0; round < 20000; ++round) {
        std::string line(random() % 40, ' ');
        for (char& c : line) c = pieces[random() % pieces.size()];
        for (int language = 2; language <= static_cast<int>(Highlight::Rtf); ++language) {
            int before = static_cast<int>(random() % 128);
            const std::string styles = Styles(static_cast<Highlight>(language), line, before, line);
            if (styles.find('?') != std::string::npos) Equal("every byte has a style", styles, line);
            for (const Tint& tint : FindTints(static_cast<Highlight>(language), line)) {
                if (tint.begin > tint.end || tint.end > line.size()) Equal("tints stay inside", "outside", line);
            }
        }
    }
    const auto start = std::chrono::steady_clock::now();
    for (const char* piece : {"*a", "''", "[b]", "<", "`", "[color=red]", "<!--mdp color=red-->", "%{", "[["}) {
        std::string line;
        while (line.size() < 100'000) line += piece;
        for (int language = 1; language <= static_cast<int>(Highlight::Rtf); ++language) {
            int state2 = 0;
            Styles(static_cast<Highlight>(language), line, state2);
            FindTints(static_cast<Highlight>(language), line);
        }
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::printf("hostile lines: %lld ms\n", static_cast<long long>(ms));
    if (ms > 3000) ++failures, std::puts("FAIL too slow");
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
