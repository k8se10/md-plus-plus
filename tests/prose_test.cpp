// What the spell checker gets to see, and Windows' own checker on a thread.
#include <windows.h>

#include <objbase.h>

#include <cstdio>
#include <memory>
#include <random>
#include <string>

#include "../src/editor/prose.h"
#include "../src/editor/spell_checker.h"
#include "../src/platform/spelling.h"

using namespace mdpp::editor;

namespace {
int failures = 0;

std::string Words(std::string_view text, Highlight highlight = Highlight::Markdown) { // With one space between.
    const std::string prose = OnlyProse(text, highlight);
    if (prose.size() != text.size()) return "another size";
    std::string words;
    for (const char c : prose) {
        if (c != ' ' && c != '\n' && c != '\r' && c != '\t') words += c;
        else if (!words.empty() && words.back() != ' ') words += ' ';
    }
    while (words.ends_with(' ')) words.pop_back();
    return words;
}

void Equal(const char* name, const std::string& got, const std::string& expected) {
    if (got == expected) return;
    ++failures;
    std::printf("FAIL %s\n  got      %s\n  expected %s\n", name, got.c_str(), expected.c_str());
}
} // namespace

int main() {
    Equal("words", Words("Hello, big world!"), "Hello, big world!");
    Equal("code", Words("a `cod x` b ``c ` d`` e"), "a b e");
    Equal("no code", Words("a ` b\n\nc ` d"), "a b c d");
    Equal("fences", Words("a\n```py\nimprot x\n```\nb\n~~~\nq\n```\n~~~\nc"), "a b c");
    Equal("a fence without an end", Words("a\n```\nx\ny"), "a");
    Equal("links", Words("[words](http://x.y/z_(1) \"titel\") on ![pic](a.png)"), "[words on ![pic");
    Equal("addresses", Words("see https://exampel.org/a?b=c, www.foo.bar or me@you.com ok"), "see or ok");
    Equal("definitions", Words("[a]: http://b.c 'titel'\n[^1]: a note"), "[^ ]: a note");
    Equal("tags", Words("a <b class=\"klass\">bold</b> <script>var x</script> c < d"), "a bold c < d");
    Equal("comments", Words("a <!-- hiden\n\nhiden --> b <!--mdp color=red-->c<!--/mdp-->"), "a b c");
    Equal("files and names", Words("open file.txt and foo_bar, iPhone x86 NASA @kye #tag and/or it's"), "open and , # and/or it's");
    Equal("emoji and entities", Words("a :smile: b &nbsp; c 10:30 d"), "a : : b & ; c : d");
    Equal("settings on top", Words("---\ntitel: x\n---\nb"), "--- b");
    Equal("a line on top", Words("---\nb"), "--- b");
    Equal("formulas", Words("a $x^2 frac$ b $$\nfrac\n$$ c, 5$ and 6$"), "a b c, $ and $");
    Equal("other letters", Words("na\xC3\xAFve caf\xC3\xA9"), "na\xC3\xAFve caf\xC3\xA9");
    Equal("plain text", Words("a <b> `c` file.txt", Highlight::None), "a <b> `c`");
    Equal("HTML", Words("<p titel=x>Hi <style>.a{}</style> there</p>", Highlight::Html), "Hi there");
    Equal("BBCode", Words("[b]Hi[/b] [code]improt[/code] there", Highlight::BBCode), "Hi there");
    Equal("Textile", Words("h1. Hi @cod@ there", Highlight::Textile), ". Hi there");
    Equal("a program", Words("improt x", Highlight::Code), "");

    const auto count = [](std::string_view text, Highlight highlight = Highlight::Markdown) {
        const Counted counted = CountWords(text, highlight);
        return std::to_string(counted.words) + "/" + std::to_string(counted.letters) + "/" + std::to_string(counted.withSpaces) + "/" + std::to_string(counted.paragraphs);
    };
    Equal("counted", count("Hello, big world!\n\nIt's a well-known  one."), "7/34/40/2");
    Equal("nothing to count", count("") + count(" \n") + count("---"), "0/0/0/00/0/0/00/3/3/0");
    Equal("only what is read", count("# A [link](http://x.y) `code` <b>b</b>"), "3/8/11/1");
    Equal("Chinese", count("\xE4\xBD\xA0\xE5\xA5\xBD ok"), "3/4/5/1");
    Equal("numbers", count("1,000.5 and 3"), "3/11/13/1");

    std::mt19937 random(5);
    for (int i = 0; i < 100000; ++i) {
        std::string text;
        for (int n = random() % 30; n > 0; --n) text += "ab1 \n`~<>/!-[](]:$\\&;.\xC3"[random() % 26];
        for (const Highlight highlight : {Highlight::None, Highlight::Markdown, Highlight::Html, Highlight::BBCode, Highlight::Textile, Highlight::MediaWiki, Highlight::ReStructuredText}) {
            if (OnlyProse(text, highlight).size() != text.size()) Equal("random", text, "the same size");
            const Counted counted = CountWords(text, highlight);
            if (counted.words > counted.letters || counted.letters > counted.withSpaces) Equal("random", text, "fewer words than letters");
        }
    }

    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (mdpp::platform::Speller speller(L"en-US"); !speller.Ready()) {
        std::puts("Windows has no spell checker here; the rest is skipped");
    } else {
        Equal("a wrong word", std::to_string(speller.Wrong(L"This is wrrong here").size()), "1");
        const auto better = speller.Suggestions(L"wrrong");
        Equal("a better one", !better.empty() && better[0] == L"wrong" ? "yes" : "no", "yes");
        Equal("a right word has none", std::to_string(speller.Suggestions(L"right").size()), "0");
        Equal("languages", mdpp::platform::SpellingLanguages().empty() ? "none" : "some", "some");
        const HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
        SpellChecker checker;
        checker.SetLanguage(L"en-US");
        checker.Start(window, WM_APP);
        const auto ask = [&](unsigned job, const std::string& text) {
            checker.Check(job, text, Highlight::Markdown, {0, 100});
            std::string found;
            const ULONGLONG end = GetTickCount64() + 20000;
            for (MSG message; GetTickCount64() < end; Sleep(5)) {
                if (!PeekMessageW(&message, window, WM_APP, WM_APP, PM_REMOVE)) continue;
                const std::unique_ptr<SpellChecker::Places> places(reinterpret_cast<SpellChecker::Places*>(message.lParam));
                if (message.wParam != job) continue;
                for (const auto& [from, to] : *places) found += text.substr(from, to - from) + "@" + std::to_string(from) + " ";
                return found;
            }
            return std::string("nothing came");
        };
        Equal("places", ask(1, "caf\xC3\xA9 wrrong\n`wrrong`\n\nrigth wrrong"), "wrrong@6 rigth@23 wrrong@29 ");
        Equal("again, a line lower", ask(2, "a\nrigth wrrong"), "rigth@2 wrrong@8 ");
        checker.Ignore(L"wrrong");
        Equal("ignored", ask(3, "rigth wrrong"), "rigth@0 ");
        checker.Stop();
        DestroyWindow(window);
    }
    CoUninitialize();
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
