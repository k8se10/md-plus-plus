// Which variant of Markdown a text is in, and what becomes of it in MDP.
#ifndef MDPP_SLOWNESS
#define MDPP_SLOWNESS 1 // How many times slower a build with checks may be.
#endif
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "../src/convert/markdown_variants.h"

using namespace mdpp::convert;

namespace {
int failures = 0;
void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- want\n%s\n---\n", name.c_str(), got.c_str(), want.c_str());
}

void Is(Variant variant, const std::string& text, int atLeast = 80) {
    const VariantGuess guess = GuessVariant(text);
    if (guess.Best() == variant && guess.Percent(variant) >= atLeast) return;
    ++failures;
    std::printf("FAIL %s %d%%, not %s: %s\n", VariantName(guess.Best()), guess.Percent(guess.Best()), VariantName(variant), text.substr(0, 60).c_str());
}

void Becomes(const std::string& name, const std::string& text, const std::string& want) { Equal(name, VariantToMdp(text, GuessVariant(text)).text, want); }
void As(Variant variant, const std::string& name, const std::string& text, const std::string& want) { Equal(name, VariantToMdp(text, Certainly(variant)).text, want); }

void Language(const std::string& name, const std::string& text, bool markdown, std::optional<Format> format) {
    constexpr int kSure = 90; // What the app asks for.
    const LanguageGuess guess = GuessLanguage(text);
    const bool sure = guess.percent >= kSure;
    if ((sure && guess.markdown) == markdown && (sure ? guess.format : std::nullopt) == format) return;
    ++failures;
    std::printf("FAIL language of %s: markdown %d, format %d, %d%%\n", name.c_str(), guess.markdown, guess.format ? static_cast<int>(*guess.format) : -1, guess.percent);
}

void Detecting() {
    Is(Variant::GitHub, "# Title\n\nSome *text*, ~~gone~~, [link](a.md), a[^1].\n\n- [x] done\n\n| a | b |\n| - | - |\n| 1 | 2 |\n\n> [!NOTE]\n> x\n\n[^1]: note\n");
    Is(Variant::GitHub, "Run `[[ -f x ]]` or `==`.\n\n```sh\nif [[ a == b ]]; then %%x%% ||y||\n```\n\nif a == b and c == d\n");
    Is(Variant::GitHub, "");
    Is(Variant::Obsidian, "See [[Other note]] and [[Page|that]].\n");
    Is(Variant::Obsidian, "> [!tip]- Folded\n> text\n");
    Is(Variant::Obsidian, "![[picture.png]]\n");
    Is(Variant::Pandoc, "% A title\n% Somebody\n\nText [@smith2004].\n");
    Is(Variant::MultiMarkdown, "Title: A thing\nAuthor: Somebody\n\nText\n");
    Is(Variant::Kramdown, "A paragraph\n{: .note}\n");
    Is(Variant::Quarto, "---\nformat: html\n---\n\n```{r}\n1 + 1\n```\n");
    Is(Variant::Quarto, "::: {.callout-note}\nx\n:::\n");
    Is(Variant::Mdx, "import Chart from './chart'\n\n# Hi\n\n<Chart size={3} />\n");
    Is(Variant::MkDocs, "!!! warning \"Careful\"\n    Hot.\n");
    Is(Variant::GitLab, "[[_TOC_]]\n\n# A\n\n{+ new +}\n");
    Is(Variant::Discord, "hi <@123456789012345678>, ||the end||\n");
    Is(Variant::Reddit, "They >!all live!< in the end\n");
    Is(Variant::Slack, "Look at <https://example.com|this page>, *now*\n");
}

void Converting() {
    const std::string plain = "# A\r\n\r\nx == y, ~~z~~, [[1]](b) `==c==`\r\n";
    Becomes("GitHub Markdown is untouched, to the byte", plain, plain);
    As(Variant::GitHub, "and stays so if the user says it is GitHub's", "[[a]] ==b==\n", "[[a]] ==b==\n");
    Becomes("wiki links", "[[My note]] [[Page#The part|there]] ![[cat.png]] ![[cat.png|200]] `[[code]]`\n",
            "[My note](My%20note.md) [there](Page.md#the-part) ![](cat.png) <img src=\"cat.png\" width=\"200\"> `[[code]]`\n");
    Becomes("callout", "> [!danger] Hot\n> Do not touch ==this==.\n", "> [!CAUTION]\n> **Hot**\n>\n> Do not touch <mark>this</mark>.\n");
    As(Variant::Obsidian, "comments", "a %%hidden -- x%% b\n%%\nmore\n%%\nc ^id-1\n", "a <!-- hidden - - x --> b\n<!-- \nmore\n -->\nc <!-- ^id-1 -->\n");
    As(Variant::Pandoc, "raised, lowered, named", "## Water {#water .big}\n\nH~2~O and x^2^, ~~no~~\n", "## <a id=\"water\"></a>Water\n\nH<sub>2</sub>O and x<sup>2</sup>, ~~no~~\n");
    As(Variant::Pandoc, "title", "% Hello\n% Me\n\nText\n", "# Hello\n\nMe\n\n\nText\n");
    Becomes("definitions, whichever variant", "Apple\n: A fruit\n: A company\n\nPear\n: Another *fruit*\n\nEnd\n",
            "<dl>\n<dt>\n\nApple\n\n</dt>\n<dd>\n\nA fruit\n\n</dd>\n<dd>\n\nA company\n\n</dd>\n<dt>\n\nPear\n\n</dt>\n<dd>\n\nAnother *fruit*\n\n</dd>\n</dl>\n\nEnd\n");
    As(Variant::Extra, "abbreviations", "The HTML page, XHTML\n\n*[HTML]: Hyper \"Text\"\n", "The <abbr title=\"Hyper &quot;Text&quot;\">HTML</abbr> page, XHTML\n\n");
    Becomes("admonition", "!!! warning \"Careful\"\n    Hot.\n\n    - a\n\nAfter\n", "> [!WARNING]\n> **Careful**\n>\n> Hot.\n>\n> - a\n\nAfter\n");
    Becomes("folded admonition", "??? note \"More\"\n    Text\n", "<details>\n<summary>More</summary>\n\nText\n\n</details>\n\n");
    Becomes("quarto", "::: {.callout-tip title=\"T\"}\nx\n:::\n\n```{python}\n1\n```\n", "> [!TIP]\n> **T**\n>\n> x\n\n\n```python\n1\n```\n");
    Becomes("metadata", "Title: A\nAuthor: B\n\nText\n", "---\nTitle: A\nAuthor: B\n---\n\nText\n");
    As(Variant::GitLab, "gitlab", ">>>\nquoted\n>>>\n{+new+} {-old-}\n", "> quoted\n\n<ins>new</ins> <del>old</del>\n");
    As(Variant::Discord, "discord", "__under__ **bold**\n-# small\n||secret||\n",
       "<ins>under</ins> **bold**  \n<sub>small</sub>\n<!--mdp color=#6e7781 background=#6e7781-->secret<!--/mdp-->\n");
    As(Variant::Slack, "slack", "*bold* ~gone~ <https://a.b/c d|x>\n", "**bold** ~~gone~~ [x](https://a.b/c%20d)\n");
    As(Variant::Reddit, "reddit", "x^(up here) y^2 z\n", "x<sup>up here</sup> y<sup>2</sup> z\n");
    As(Variant::Mdx, "mdx", "import A from 'a'\nimport B from 'b'\n\nHi\n", "<!-- import A from 'a'\nimport B from 'b' -->\n\nHi\n");
}

void Languages() {
    Language("prose", "Dear all,\n\nsee you on Monday [maybe] at 10.\n- Kim\n", false, {});
    Language("a script", "# Set up\n# and more\nx = [1, 2]\nif x == 3:\n    print(\"**\")\n", false, {});
    Language("ini", "# comment\n[section]\nkey=value\n[other]\nb=2\n", false, {});
    Language("empty", "", false, {});
    Language("markdown", "# Title\n\nSome **bold** and a [link](https://example.com).\n", true, {});
    Language("bbcode", "[b]Hi[/b] [url=https://example.com]there[/url]\n", false, Format::BBCode);
    Language("html", "<!DOCTYPE html>\n<html></html>", false, Format::Html);
    Language("wiki", "== History ==\n'''Rome''' is a [[city]].\n", false, Format::MediaWiki);
    Language("textile", "h1. Title\n\nA \"link\":https://example.com here\n", false, Format::Textile);
    Language("rest", "Title\n=====\n\n.. note:: Read this\n\n`x <https://example.com>`_\n", false, Format::ReStructuredText);
    Language("rtf", "{\\rtf1 x}", false, Format::Rtf);
}

// Nothing may crash or take long, whatever is in the file.
void Hostile() {
    const char* const pieces[] = {"[[", "]]", "![[", "==", "%%", "||", ">!", "!<", "^", "~", "^(", ")", "{+", "{-", "+}", "{#", "}", "{:", ":::", ">>>", "\n", " ", "a", "`", "```", "<", "|", "<!--", "-->", "$", "*", "!!! note\n    ", "=== \"a\"\n    ",
                                  "> [!x]", "Term\n: ", "*[a]: b\n", "\\", "---\n", "http://", "](", "    ", "\xF0", "import x from 'y'\n", "<!--mdp color=red-->"};
    std::mt19937 random(7);
    for (int round = 0; round < 20000; ++round) {
        std::string text;
        for (int i = static_cast<int>(random() % 40); i > 0; --i) text += pieces[random() % std::size(pieces)];
        (void)GuessLanguage(text);
        (void)VariantToMdp(text, GuessVariant(text));
        (void)VariantToMdp(text, Certainly(static_cast<Variant>(random() % kVariants)));
    }
    for (const char* piece : pieces) {
        std::string line, text;
        while (line.size() < 15000) line += piece;
        while (text.size() < 1'000'000) text += line + "\n";
        std::string lines;
        while (lines.size() < 1'000'000) lines += std::string(piece) + "\n";
        for (const std::string& each : {text, lines}) {
            const auto began = std::chrono::steady_clock::now();
            (void)GuessLanguage(each);
            (void)GuessVariant(each);
            for (std::size_t i = 0; i < kVariants; ++i) (void)VariantToMdp(each, Certainly(static_cast<Variant>(i)));
            const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
            if (took > 4000 * MDPP_SLOWNESS) Equal(std::string("slow on repeated ") + piece, std::to_string(took) + " ms", "under 4000 ms for all variants");
        }
    }
}
} // namespace

int main() {
    Detecting();
    Converting();
    Languages();
    std::ifstream file(MDPP_SHOWCASE, std::ios::binary);
    const std::string showcase((std::istreambuf_iterator<char>(file)), {});
    Is(Variant::GitHub, showcase);
    std::fflush(stdout);
    Hostile();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
