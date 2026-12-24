// Elements asked for in plain words.
#include "../src/ui/quick_commands.h"

#include <cstdio>
#include <random>

#include "../src/convert/formats.h"

using namespace mdpp;
using convert::Format;

namespace {

int failures = 0;

void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- want\n%s\n---\n", name.c_str(), got.c_str(), want.c_str());
}
void True(const std::string& name, bool good) { Equal(name, good ? "yes" : "no", "yes"); }

std::string Narrow(const std::wstring& text) {
    std::string out;
    for (const wchar_t c : text) out += c < 128 ? static_cast<char>(c) : '?';
    return out;
}

const ui::QuickPlace kMdp{{}, true, false}, kMarkdown{{}, false, false}, kNotMarkup{{}, false, true};

std::vector<ui::QuickMade> All(const std::wstring& typed, const ui::QuickPlace& place, bool all = true) {
    std::vector<ui::QuickMade> made;
    for (const auto& request : ui::UnderstandQuick(typed, all)) {
        if (auto one = ui::MakeQuick(request, place)) made.push_back(std::move(*one));
    }
    return made;
}

std::string First(const std::wstring& typed, const ui::QuickPlace& place = kMdp) {
    const auto made = All(typed, place);
    return made.empty() ? "(nothing)" : made[0].text.empty() ? Narrow(made[0].detail) : made[0].text;
}

void Is(const std::wstring& typed, const std::string& want, const ui::QuickPlace& place = kMdp) { Equal(Narrow(typed), First(typed, place), want); }

void Words() {
    const std::string two = "| Column 1 | Column 2 |\n| --- | --- |\n|  |  |";
    for (const wchar_t* typed : {L"table 2x1", L"Table 2 X 1", L"table 2 by 1", L"table two by one", L"table 2 columns 1 row", L"table with 1 row and 2 columns", L"2x1 table", L"2 column table 1 row",
                                 L"please make me a table 2x1", L"tabel 2x1", L"table 2\xD7" L"1"}) Is(typed, two);
    Is(L"table Name, Price", "| Name | Price |\n| --- | --- |\n|  |  |\n|  |  |");
    Is(L"table Name, Price 1 row", "| Name | Price |\n| --- | --- |\n|  |  |");
    Is(L"table name price 1 row", "| name | price |\n| --- | --- |\n|  |  |");
    Is(L"table A|B, C 1 row", "| A\\|B | C |\n| --- | --- |\n|  |  |");
    Is(L"list milk, eggs and bread", "- milk\n- eggs\n- bread");
    Is(L"list milk, eggs, and bread", "- milk\n- eggs\n- bread");
    Is(L"list black and white", "- black and white");
    Is(L"list 2", "- Item 1\n- Item 2");
    Is(L"list 2 items", "- Item 1\n- Item 2");
    Is(L"list 2 eggs", "- 2 eggs");
    Is(L"3 bullets", "- Item 1\n- Item 2\n- Item 3");
    Is(L"how do I make a table 2x1", two);
    Is(L"how to add a list 2", "- Item 1\n- Item 2");
    Is(L"keys Ctrl+Shift+P", "<kbd>Ctrl</kbd>+<kbd>Shift</kbd>+<kbd>P</kbd>");
    Is(L"keys Ctrl++", "<kbd>Ctrl</kbd>+<kbd>+</kbd>");
    Is(L"keys <", "<kbd>&lt;</kbd>");
    Is(L"timeline 1969 Moon landing, 1989 The web", "```mermaid\ntimeline\n    1969 : Moon landing\n    1989 : The web\n```");
    const std::string march = First(L"calendar March 2027");
    True("a month has its days", march.starts_with("**March 2027**\n\n| ") && march.find(" 31 |") != std::string::npos && march.find(" 32 |") == std::string::npos);
    Is(L"calendar 2027 3", march);
    Is(L"calendar Mar 2027", march);
    True("February in a leap year", First(L"calendar february 2028").find(" 29 |") != std::string::npos && First(L"calendar february 2027").find(" 29 |") == std::string::npos);
    True("not a month", First(L"calendar of saints").find("| Mon |") == std::string::npos);
    const std::string bar = First(L"progress 70% Paint <the> \"shed\"");
    True("a progress bar says what and how much: " + bar, bar.starts_with("```mdp-svg alt=\"Paint <the> shed: 70%\"") && bar.find("Paint &lt;the&gt;") != std::string::npos && bar.find("width=\"266\"") != std::string::npos);
    True("more than all is all", First(L"progress 250").find(">100%<") != std::string::npos);
    True("a recipe has its name", First(L"recipe Pancakes").starts_with("# Pancakes\n\n**For:** [4] people"));
    True("a letter begins as asked", First(L"letter Dear Kim").find("\n\nDear Kim,\n\n") != std::string::npos && First(L"letter").find("Dear Sir or Madam,") != std::string::npos);
    for (const wchar_t* page : {L"letter", L"meeting", L"recipe", L"cv", L"invitation", L"week", L"readme"}) {
        True("nothing is left to fill in by the app: " + Narrow(page), First(page).size() > 80 && First(page).find('{') == std::string::npos);
        for (const wchar_t* language : {L" in HTML", L" in BBCode", L" in wiki", L" in Textile", L" in rst"}) True("a page in any language: " + Narrow(page) + Narrow(language), First(std::wstring(page) + language).size() > 80);
    }
    Is(L"steps open, save", "1. open\n2. save");
    Is(L"to do list call Sam, pay", "- [ ] call Sam\n- [ ] pay");
    Is(L"todo: call Sam", "- [ ] call Sam");
    Is(L"heading My day", "# My day");
    Is(L"heading 2 My day", "## My day");
    Is(L"heading 2024 plans", "# 2024 plans");
    Is(L"heading 2", "## Heading");
    Is(L"h2 My day", "## My day");
    Is(L"quote To be", "> To be");
    Is(L"warning Hot", "> [!WARNING]\n> Hot");
    Is(L"link example.org Our site", "[Our site](https://example.org)");
    Is(L"link Our site example.org", "[Our site](https://example.org)");
    Is(L"link to example.org/a_(b)", "[https://example.org/a_%28b%29](https://example.org/a_%28b%29)");
    Is(L"link sam@example.org Sam", "[Sam](mailto:sam@example.org)");
    Is(L"link notes.md My notes", "[My notes](notes.md)");
    Is(L"link http://a.b x [y]", "[x \\[y\\]](http://a.b)");
    Is(L"link Our site", "[Our site](https://address)");
    Is(L"picture cat.png My cat", "![My cat](cat.png)");
    Is(L"picture pictures/cat.png", "![description](pictures/cat.png)");
    Is(L"picture example.org/cat.png", "![description](https://example.org/cat.png)");
    Is(L"code python", "```python\nYour code\n```");
    Is(L"hidden Answer: a cat", "<details>\n<summary>Answer</summary>\n\na cat\n\n</details>");
    Is(L"spoiler a<b", "<details>\n<summary>a&lt;b</summary>\n\nHidden words\n\n</details>");
    Is(L"bold Hello", "**Hello**");
    Is(L"red Hello", "<!--mdp color=#d1242f-->Hello<!--/mdp-->");
    Is(L"red text Hello", "<!--mdp color=#d1242f-->Hello<!--/mdp-->");
    Is(L"cross out Hello", "~~Hello~~");
    Is(L"line", "---");
    Is(L"formula a+b", "$$\na+b\n$$");
    Is(L"diagram A \"b\", C", "```mermaid\nflowchart LR\n    s1[\"A #quot;b#quot;\"]\n    s1 --> s2[\"C\"]\n```");
    Is(L"chart Rent 60%, Food: 25.5, Fun", "```mermaid\npie\n    \"Rent\" : 60\n    \"Food\" : 25.5\n    \"Fun\" : 1\n```");

    // The other way round is offered too, but not where it says which is which.
    Equal("turned", std::to_string(All(L"table 3x4", kMdp).size()), "2");
    Equal("not turned", std::to_string(All(L"table 3 columns 4 rows", kMdp).size()), "1");
    Equal("turned says so", Narrow(All(L"table 3x4", kMdp).back().detail), "4 columns, 3 rows below the titles");
    True("too much is cut to what makes sense", First(L"table 9999x9999").size() < 40000);

    // Languages.
    Is(L"bold Hello in bbcode", "[b]Hello[/b]");
    Is(L"bold Hello in html", "<strong>Hello</strong>", kMarkdown);
    Is(L"bold Hello", "[b]Hello[/b]", {Format::BBCode});
    Is(L"bold Hello in wiki", "'''Hello'''", kNotMarkup);
    Is(L"list a, b in bbcode", "```mdp-bbcode\n[list]\n[*]a\n[*]b\n[/list]\n```");
    Is(L"list a, b in bbcode", "[list]\n[*]a\n[*]b\n[/list]", kNotMarkup);
    Is(L"list a, b in markdown", "- a\n- b", kNotMarkup);
    Equal("nothing loosely alike", std::to_string(All(L"bold Hi in bbcode", kMdp).size()), "2");
    Is(L"formula in bbcode", "BBCode has no such thing");
    Is(L"hidden a in wiki", "MediaWiki has no such thing");
    Is(L"checklist a, b in bbcode", "[list]\n[*][ ] a\n[*][ ] b\n[/list]", kNotMarkup);
    Is(L"link example.org Site", "[url=https://example.org]Site[/url]", {Format::BBCode});
    Is(L"link", "[url=https://address]text[/url]", {Format::BBCode});
    Is(L"picture example.org/a.png My cat", "[img]https://example.org/a.png[/img]", {Format::BBCode});
    Is(L"code python", "[code]\nYour code\n[/code]", {Format::BBCode});
    Equal("says what is different", Narrow(All(L"heading Hello", {Format::BBCode})[0].detail), "BBCode: headings became large bold text");
    True("nothing without a language where there is no markup", All(L"table 2x2", kNotMarkup).empty());
    Is(L"heading Made in Hungary", "# Made in Hungary");
    Equal("both readings", std::to_string(All(L"heading Made in html", kMdp).size()), "2");
    True("many languages while it is not said", All(L"table in", kMdp).size() >= 6);
    const auto half = All(L"table in bb", kMdp);
    True("only what fits", !half.empty() && half[0].name == L"Table in BBCode");

    std::wstring typed = L"table 2x2";
    std::string round;
    for (int i = 0; i < 7; ++i) round += Narrow(typed = ui::NextQuickLanguage(typed)) + "\n";
    Equal("Tab goes round", round, "table 2x2 in HTML\ntable 2x2 in BBCode\ntable 2x2 in Textile\ntable 2x2 in MediaWiki\ntable 2x2 in reStructuredText\ntable 2x2 in Markdown\ntable 2x2\n");
    Equal("Tab leaves other words alone", Narrow(ui::NextQuickLanguage(L"xyzzy")), "xyzzy");

    // Beside the commands, only what they do not do.
    for (const wchar_t* other : {L"table", L"todo", L"heading", L"list", L"line", L"picture", L"line endings", L"code page", L"save as", L"dark theme", L"42", L"xyzzy", L""}) {
        const auto made = All(other, kMdp, false);
        Equal("no element: " + Narrow(other), made.empty() ? "" : Narrow(made[0].name), "");
    }
}

// Whatever is offered works: it is not empty, what is to be typed over is there, and it reads back.
void Everywhere() {
    std::vector<ui::QuickPlace> places{kMdp, kMarkdown};
    for (const Format each : {Format::Html, Format::BBCode, Format::Textile, Format::MediaWiki, Format::ReStructuredText}) places.push_back({each});
    const auto everything = ui::UnderstandQuick(L"", true);
    True("there is a list", everything.size() > 15);
    for (std::size_t p = 0; p < places.size(); ++p) {
        std::string missing;
        std::size_t can = 0;
        for (ui::QuickRequest request : everything) {
            for (const wchar_t* words : {L"", L"Zebra", L"Zebra, Lion"}) {
                request.words = words;
                const auto made = ui::MakeQuick(request, places[p]);
                if (made && made->text.empty() && !*words) missing += Narrow(made->name) + "; ";
                if (!made || made->text.empty()) continue;
                const std::string name = Narrow(made->name) + " " + Narrow(words) + " in " + std::to_string(p);
                ++can;
                True(name + ": has what to type over", made->select.empty() || made->text.find(made->select) != std::string::npos);
                True(name + ": says what it is", !made->detail.empty());
                if (!*words || made->name == L"Line across" || made->name == L"Today's date" || made->name == L"Code") continue;
                if (made->detail.find(L"descriptions of pictures were left out") != std::wstring::npos) continue; // And it says so.
                const std::string back = places[p].language ? convert::ToMdp(made->text, *places[p].language).text : made->text;
                True(name + ": the words are in it", back.find("Zebra") != std::string::npos);
            }
        }
        std::printf("place %zu: %zu of %zu; not %s\n", p, can, everything.size() * 3, missing.c_str());
        True("much can be made in place " + std::to_string(p), can >= 20);
    }
    // HTML in a Markdown document would end at an empty line.
    for (const wchar_t* typed : {L"table 3x4 in html", L"list a, b in html", L"checklist a in html", L"quote a in html"}) True(Narrow(typed) + " is in one piece", First(typed, kMarkdown).find("\n\n") == std::string::npos);
}

void Hostile() {
    std::mt19937 random(5);
    const std::wstring pieces[] = {L"table ", L"3x4 ", L"in ", L"html", L"bbcode ", L", ", L"9999999999 ", L"x", L"%", L"\"", L"<", L"```", L"\xD7", L"list ", L"link ", L"@", L".", L"://", L"chart ", L"\t", L"heading ", L"7 ", L"and ", L"\xD800", L":", L"|", L"\\"};
    for (int i = 0; i < 1500; ++i) {
        std::wstring typed;
        for (int j = static_cast<int>(random() % 9); j >= 0; --j) typed += pieces[random() % std::size(pieces)];
        for (const auto& place : {kMdp, kNotMarkup, ui::QuickPlace{Format::MediaWiki}}) All(typed, place);
        ui::NextQuickLanguage(typed);
    }
    All(std::wstring(200'000, L','), kMdp);
    All(L"table " + std::wstring(200'000, L'9'), kMdp);
}

} // namespace

int main() {
    Words();
    Everywhere();
    Hostile();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
