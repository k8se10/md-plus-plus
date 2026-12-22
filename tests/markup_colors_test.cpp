#include <chrono>
#include <cstdio>
#include <random>
#include <string>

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

    Equal("mdp colour", Tints(Highlight::Markdown, "<!--mdp color=red background=#ff0-->a<!--/mdp-->"), "a=ff0000 behind a=ffff00 ");
    Equal("bbcode colour", Tints(Highlight::BBCode, "[color=#0969da]a[/color]"), "a=0969da ");
    Equal("html colour", Tints(Highlight::Html, "<span style='color:rgb(1,2,3); background-color: teal'>a</span>"), "a=010203 behind a=008080 ");
    Equal("textile colour", Tints(Highlight::Textile, "%{color:blue;}a%"), "a=0000ff ");
    Equal("inner colour comes last", Tints(Highlight::BBCode, "[color=red]a[color=blue]b[/color][/color]"), "a[color=blue]b[/color]=ff0000 b=0000ff ");
    Equal("not a colour", Tints(Highlight::BBCode, "[color=x;y]a[/color][color=red]b"), "");
    Equal("readable colours stay", Readable(RGB(0, 0, 200), RGB(255, 255, 255), 0) == RGB(0, 0, 200) ? "same" : "changed", "same");
    Equal("black on a dark page is lifted", Readable(0, RGB(13, 17, 23), RGB(240, 246, 252)) != 0 ? "lifted" : "black", "lifted");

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
