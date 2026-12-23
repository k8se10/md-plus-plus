// Other markup languages in the middle of MDP: what is found, what is guessed and what
// becomes of it.
#ifndef MDPP_SLOWNESS
#define MDPP_SLOWNESS 1 // How many times slower a build with checks may be.
#endif
#include <algorithm>
#include <chrono>
#include <fstream>
#include <iterator>
#include <iostream>
#include <random>
#include <string>
#include <vector>

#include "../src/convert/mdp_to_markdown.h"
#include "../src/markdown/gfm.h"
#include "../src/markup/mixed.h"

using namespace mdpp;
using convert::Markup;

static int failures = 0;

static void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::cout << "FAIL " << name << "\n--- got\n" << got << "\n--- want\n" << want << "\n---\n";
}

static std::string Applied(const std::string& text) {
    convert::Report report;
    const std::string out = convert::ApplyMixed(text, report);
    return out.empty() ? text : out;
}

// "textile?[*x*]" for each part that is not plain Markdown; "?" for a guess.
static std::string Parts(const std::string& text) {
    std::string out;
    for (const auto& part : convert::FindMixed(text)) {
        if (part.language == Markup::Markdown && !part.guessed && !part.chosen) continue;
        out += std::string(convert::MarkupName(part.language)) + (part.guessed ? "?" : part.chosen ? "!" : "") + "[" + text.substr(part.begin, part.end - part.begin) + "]";
    }
    return out;
}

static void Clear() {
    Equal("BBCode", Applied("A [b]bold[/b] and [color=red]red[/color] word.\n"), "A **bold** and <!--mdp color=red-->red<!--/mdp--> word.\n");
    Equal("wiki", Applied("'''Bold''', ''slanted'' and [[Lakes|a link]].\n"), "**Bold**, *slanted* and [a link](Lakes).\n");
    Equal("Textile link", Applied("See \"the site\":https://e.com/a.\n"), "See [the site](https://e.com/a).\n");
    Equal("reST link", Applied("See `the site <https://e.com>`_ now.\n"), "See [the site](https://e.com) now.\n");
    Equal("Textile heading", Applied("Words\nh2. Title\nmore\n"), "Words\n\n## Title\n\nmore\n");
    Equal("wiki heading", Applied("== Title ==\n\ntext\n"), "## Title\n\ntext\n");
    Equal("reST note", Applied("a\n\n.. note:: Careful\n   here\n\nb\n"), "a\n\n> [!NOTE]\n> Careful here\n\nb\n");
    Equal("wiki table", Applied("{|\n! A\n! B\n|-\n| 1 || 2\n|}\n"), "| A | B |\n| --- | --- |\n| 1 | 2 |\n");
    Equal("BBCode list", Applied("Before\n[list]\n[*]One\n[*]Two\n[/list]\nafter\n"), "Before\n\n- One\n- Two\n\nafter\n");
    Equal("all on one line", Applied("[b]A[/b] '''B''' \"C\":/c **D** <b>E</b>\n"), "**A** **B** [C](/c) **D** <b>E</b>\n");
}

static void Nested() {
    Equal("Markdown inside", Applied("[quote]Some **bold** and [a](b.md)[/quote]\n"), "> Some **bold** and [a](b.md)\n");
    Equal("another inside", Applied("[b]a ''b'' c[/b]\n"), "**a *b* c**\n");
    Equal("code inside", Applied("[u]a `[b]x[/b]` c[/u]\n"), "<ins>a `[b]x[/b]` c</ins>\n");
    Equal("marks inside", Applied("[u]a <!--mdp color=red-->b<!--/mdp--> c[/u]\n"), "<ins>a <!--mdp color=red-->b<!--/mdp--> c</ins>\n");
    Equal("inside a mark", Applied("<!--mdp color=red-->[u]b[/u]<!--/mdp-->\n"), "<!--mdp color=red--><ins>b</ins><!--/mdp-->\n");
    Equal("BBCode code", Applied("[code]'''x''' [b]y[/b][/code]\n"), "```\n'''x''' [b]y[/b]\n```\n");
    Equal("crossing", Applied("[u]a '''b[/u] c'''\n"), "<ins>a '''b</ins> c'''\n");
    Equal("in a quote", Applied("> h2. Title\n> words\n"), "> ## Title\n>\n> words\n");
    Equal("a list in a quote", Applied("> [list]\n> [*]One\n> [*]Two\n> [/list]\n"), "> - One\n> - Two\n");
    Equal("in a list", Applied("- [b]a[/b]\n- '''b'''\n"), "- **a**\n- **b**\n");
    Equal("blocks on one line", Applied("[quote]a[/quote] [quote]b[/quote] [quote]c[/quote] [quote]d[/quote] [quote]e[/quote] [quote]f[/quote] g\n"), "> a\n\n> b\n\n> c\n\n> d\n\n> e\n\n> f\n\ng\n");
    Equal("a fence inside", Applied("[spoiler]\n```\ncode\n```\n[/spoiler]\n"), "<details>\n<summary>Spoiler</summary>\n\n```\ncode\n```\n\n</details>\n");
}

static void Untouched() {
    for (const std::string text : {"```rst\n`a <https://e.com>`_ :sup:`2`\n```\n", "    `a <https://e.com>`_\n", "```\n[b]x[/b] '''y'''\n```\n", "`[b]x[/b]`\n", "    '''x'''\n", "<script>\n[b]x[/b]\n</script>\n", "<div>\n'''x'''\n</div>\n", "a[i] = b[i];\n", "[b] alone\n", "'' and ''' alone\n",
                                   "{\"a\": 1, \"b\":2}\n", "[[nodiscard]] int f();\n", "\\[b]x\\[/b] \\'''x'''\n", "# Heading\n\n*slanted* and __bold__ -x- ^y^\n", "Wow! That is great!\n", "| a | b |\n|---|---|\n| 1 | 2 |\n",
                                   "[x](https://e.com/''a''/[b]c[/b])\n", "https://e.com/~a~/_b_\n", "<!-- [b]x[/b] -->\n", "It's 5'11'' tall, isn't it''\n", "a@b.org and c@d.org\n"}) {
        Equal("untouched", Applied(text), text);
    }
}

static void Guesses() {
    Equal("the same line", Parts("*x* and \"a\":/b\n"), "textile?[*x*]textile[\"a\":/b]");
    Equal("the same line is stronger", Parts("h2. Title\n\n*x* and [a](b)\n"), "textile[h2. Title]markdown?[*x*]");
    Equal("the nearest on a line", Parts("[a](b) and words and words *x* \"a\":/b\n"), "textile?[*x*]textile[\"a\":/b]");
    Equal("the paragraph", Parts("*x*\nand \"a\":/b\n"), "textile?[*x*]textile[\"a\":/b]");
    Equal("the paragraph beside it", Parts("# One\n# Two\n\nSee \"a\":/b.\n"), "textile?[# One\n# Two]textile[\"a\":/b]");
    Equal("wiki or Textile", Parts("# One\n# Two\n\nSee '''a'''.\n"), "wiki?[# One\n# Two]wiki['''a''']");
    Equal("the document", Parts("*x*\n\na\n\nb\n\nc\n\nSee \"a\":/b.\n"), "textile?[*x*]textile[\"a\":/b]");
    Equal("the document is mostly Markdown", Parts("*x*\n\na\n\n[b](c) [d](e)\n\nc\n\nSee \"a\":/b.\n"), "textile[\"a\":/b]");
    Equal("a title is no list", Parts("# One\n\nSee \"a\":/b.\n"), "textile[\"a\":/b]");
    Equal("only Markdown", Parts("# One\n\n*x* `y` [[z]] [a](b)\n"), "");
    Equal("BBCode has no such marks", Parts("[b]a[/b] *x*\n"), "bbcode[[b]a[/b]]");
    Equal("guessed Textile", Applied("*x* and \"a\":/b\n"), "**x** and [a](/b)\n");
    Equal("a guessed list", Applied("'''Steps'''\n\n# One\n# Two\n## Deeper\n"), "**Steps**\n\n1. One\n2. Two\n   1. Deeper\n");
    Equal("reST code", Parts("`x` and :sup:`2`\n"), "rst?[`x`]rst[:sup:`2`]");
}

static void Choices() {
    Equal("chosen", Parts("<!--mdp markup=textile-->*x*<!--/mdp--> y\n"), "textile![<!--mdp markup=textile-->*x*<!--/mdp-->]");
    Equal("a choice", Applied("<!--mdp markup=textile-->*x*<!--/mdp--> and *y*\n"), "**x** and **y**\n");
    Equal("chosen Markdown", Applied("<!--mdp markup=markdown-->*x* [b]y[/b]<!--/mdp--> \"a\":/b\n"), "*x* [b]y[/b] [a](/b)\n");
    Equal("chosen lines", Applied("a\n\n<!--mdp markup=wiki-->\n# One\n# Two\n<!--/mdp-->\n\nb\n"), "a\n\n1. One\n2. Two\n\nb\n");
    Equal("only its own language counts", Applied("<!--mdp markup=bbcode-->[b]x[/b] **y**<!--/mdp-->\n"), "**x** \\*\\*y\\*\\*\n");
    Equal("with a style", Applied("<!--mdp markup=textile color=red-->*x*<!--/mdp-->\n"), "<!--mdp color=\"red\"-->**x**<!--/mdp-->\n");
    Equal("a mark in code", Parts("`<!--mdp markup=textile-->*x*<!--/mdp-->`\n"), "");
}

static void Whole() {
    const std::string line = "<!--mdp-type mdp=1-->\n\n", text = "[b]x[/b]\n\n```mdp-wiki\n''y''\n```\n";
    Equal("only in MDP", convert::ConvertMdp("[b]x[/b]\n", {}).markdown, "[b]x[/b]\n");
    Equal("with a block", convert::ConvertMdp(line + text, {}).markdown, "**x**\n\n\n*y*\n\n");
    const std::string html = markdown::RenderUnsafeHtml(convert::ConvertMdp(line + "[color=red]a '''b'''[/color]\n", {"f", convert::StyleMode::AsHtml}).markdown);
    Equal("shown", html, "<p><span data-mdp style=\"color:red;\">a <strong>b</strong></span ></p>\n");
}

static void Hostile() {
    std::mt19937 random(20261223);
    const std::vector<std::string> pieces = {"[b]", "[/b]", "[quote]", "[/quote]", "[code]", "[/code]", "'''", "''", "[[", "]]", "|", "\"a\":/b", "h2. ", "bq. ", "# ", "* ", "*", "-", "`", "```\n", " <u>`_", ".. note:: ", "   ", "\n", "\n\n", "\r\n",
                                             "> ", "x", " word ", "<!--mdp markup=textile-->", "<!--mdp markup=markdown-->", "<!--mdp color=red-->", "<!--/mdp-->", "<div>", "</div>", "<b>", "{|\n", "|}\n", "%{color:red}", "%", "== ", " ==", "!a.png!", "\\", "\xC3\xA9", "\x02" "1\x03", "[*]", "[list]", "[/list]", ":sup:`2`", "~", "^", "@", "??"};
    for (int i = 0; i < 30000; ++i) {
        std::string text;
        for (int n = 1 + static_cast<int>(random() % 25); n > 0; --n) text += pieces[random() % pieces.size()];
        std::size_t last = 0;
        for (const auto& part : convert::FindMixed(text)) {
            if (part.begin >= part.end || part.end > text.size() || part.begin < last) Equal("a range that makes no sense", text, "");
            last = part.begin;
        }
        const std::string out = Applied(text);
        if (text.find('\x02') == std::string::npos && out.find('\x02') != std::string::npos) Equal("a token is left", out, text);
        if (failures > 10) return;
    }
    for (const std::string& piece : pieces) {
        std::string text;
        while (text.size() < 200000) text += piece;
        for (const std::string& tail : {std::string(), std::string(" x")}) {
            const auto start = std::chrono::steady_clock::now();
            Applied(text + tail);
            const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
            if (took > 3000 * MDPP_SLOWNESS) Equal("too slow: " + std::to_string(took) + " ms", piece, "");
        }
    }
}

// Four times the text may take about four times as long. Sixteen means that every mark
// goes over the whole line or document again, which freezes the app on large files.
static void Growth() {
    const auto time = [](const std::string& piece, std::size_t size) {
        std::string text;
        while (text.size() < size) text += piece;
        if (piece == "*a ") text += "x*"; // Closes them all.
        const auto start = std::chrono::steady_clock::now();
        Applied(text);
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    };
    for (const std::string piece : {"'''x''' ", ":sup:`2`", "\"a\":/b ", "!a.png!", " <u>`_", "[quote]x[/quote] ", "{|\n", "> '''x''' ", "](", "[b][", "[[]", "\\``", "\\'''", "%{", "[http://a ", "*a "}) {
        // Large enough that the memory's own costs, which set in below this on Windows, are in both.
        constexpr std::size_t kSmall = 300000;
        double small = time(piece, kSmall), large = time(piece, 4 * kSmall);
        for (int i = 0; i < 2 && large > 9 * small; ++i) { // The PC may have been busy.
            small = std::max(small, time(piece, kSmall));
            large = std::min(large, time(piece, 4 * kSmall));
        }
        if (large > 9 * small) Equal("grows too fast: " + std::to_string(small) + " to " + std::to_string(large) + " ms", piece, "");
    }
}

int main(int count, char** arguments) {
    if (count > 2) { // Each file: its parts, and how long finding them took.
        for (int i = 2; i < count; ++i) {
            std::ifstream file(arguments[i], std::ios::binary);
            const std::string text{std::istreambuf_iterator<char>(file), {}};
            const auto start = std::chrono::steady_clock::now();
            const std::string parts = Parts(text);
            std::cout << arguments[i] << ": " << text.size() << " bytes, " << std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count() << " ms\n" << parts.substr(0, 1500) << "\n";
        }
        return 0;
    }
    if (count > 1) {
        std::cout << Parts(arguments[1]) << "\n" << Applied(arguments[1]) << "\n";
        return 0;
    }
    Clear();
    Nested();
    Untouched();
    Guesses();
    Choices();
    Whole();
    Hostile();
    Growth();
    std::cout << (failures ? std::to_string(failures) + " failure(s)\n" : "All passed\n");
    return failures ? 1 : 0;
}
