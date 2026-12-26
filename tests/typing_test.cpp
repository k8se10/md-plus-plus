// Languages and typing aids: which file is what, how Lexilla reads it, and what Enter,
// comments and indentation do.
#include <ILexer.h>
#include <Lexilla.h>
#include <Scintilla.h>

#include <windows.h>

#include <cstdio>
#include <random>
#include <set>
#include <string>

#include "../src/editor/folding.h"
#include "../src/editor/languages.h"
#include "../src/editor/typing.h"

using namespace mdpp::editor;

namespace {
int failures = 0;
void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got != want) ++failures, std::printf("FAIL %s\n  got  %s\n  want %s\n", name.c_str(), got.c_str(), want.c_str());
}
std::string Name(const Language* language) { return language ? language->name : "none"; }

// What the text becomes, with | where the caret is.
std::string Enter(const std::string& text, Writing writing, bool colon = false, Indent indent = {}, bool lists = true) {
    const std::size_t caret = text.find('|'), begin = text.rfind('\n', caret) == std::string::npos ? 0 : text.rfind('\n', caret) + 1;
    const std::string rest = text.substr(caret + 1);
    const NextLine next = AfterEnter(std::string_view(text).substr(begin, caret - begin), rest, writing, colon, indent, lists);
    if (next.endsList) return text.substr(0, begin) + "|" + rest;
    return text.substr(0, caret) + "\n" + next.begin + "|" + (next.splits ? "\n" + next.below : "") + rest;
}

std::string Describe(std::optional<Indent> found) {
    if (!found) return "nothing";
    const Indent indent = *found;
    return (indent.spaces ? "spaces " : "tabs ") + std::to_string(indent.width);
}

HWND scintilla;
LRESULT Send(unsigned message, WPARAM w = 0, LPARAM l = 0) { return SendMessageW(scintilla, message, w, l); }

// The looks of a text's words, such as "Keyword:int".
std::string Colours(const Language& language, const std::string& text) {
    Send(SCI_SETILEXER, 0, reinterpret_cast<LPARAM>(CreateLexer(language.lexer.c_str())));
    for (const auto& [key, value] : language.settings) Send(SCI_SETPROPERTY, reinterpret_cast<WPARAM>(key.c_str()), reinterpret_cast<LPARAM>(value.c_str()));
    for (std::size_t i = 0; i < language.words.size(); ++i) Send(SCI_SETKEYWORDS, i, reinterpret_cast<LPARAM>(language.words[i].c_str()));
    Send(SCI_SETTEXT, 0, reinterpret_cast<LPARAM>(text.c_str()));
    Send(SCI_COLOURISE, 0, -1);
    static constexpr const char* kNames[] = {"Plain", "Comment", "Keyword", "Type", "String", "Number", "Directive", "Name", "Variable", "Tag", "Added", "Removed", "Error"};
    std::string out;
    Look before = Look::Plain;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto style = static_cast<unsigned char>(Send(SCI_GETSTYLEAT, i));
        Look look = Look::Plain;
        for (const auto& [number, meaning] : LooksOf(language.lexer)) {
            if (number == style) look = meaning;
        }
        if (look != before && look != Look::Plain) out += (out.empty() ? "" : " ") + std::string(kNames[static_cast<int>(look)]) + ":";
        if (look != Look::Plain) out += text[i] == '\n' ? '~' : text[i];
        before = look;
    }
    return out;
}
} // namespace

int main() {
    // --- Which language ---
    for (const auto& [file, want] : std::initializer_list<std::pair<const char*, const char*>>{
             {"a.py", "Python"}, {"C:\\x\\Main.CPP", "C++"}, {"/home/a/main.c", "C"}, {"x.h", "C++"}, {"CMakeLists.txt", "CMake"}, {"Makefile", "Makefile"}, {"notes.txt", "none"},
             {"a.ts", "TypeScript"}, {"a.d.ts", "TypeScript"}, {"package.json", "JSON"}, {".gitconfig", "INI"}, {"x.rs", "Rust"}, {"py", "none"}, {"", "none"}, {"folder.py\\file", "none"}, {"a.vcxproj", "XML data"}, {"Dockerfile", "Dockerfile"}}) {
        Equal(std::string("language of ") + file, Name(LanguageOfFile(file)), want);
    }
    Equal("by id", Name(LanguageNamed("Shell")) + Name(LanguageNamed("c#")) + Name(LanguageNamed("golang")) + Name(LanguageNamed("nothing")) + Name(LanguageNamed(" ")) + Name(LanguageNamed("visual basic")), "ShellC#GononenoneVisual Basic");
    Equal("#!", Name(LanguageOfFirstLine("#!/usr/bin/env python3\nx")) + Name(LanguageOfFirstLine("#!/bin/sh")) + Name(LanguageOfFirstLine("#! /usr/bin/env -S node --x\n")) + Name(LanguageOfFirstLine("#!/usr/bin/python3.13\n")) + Name(LanguageOfFirstLine("# a")) + Name(LanguageOfFirstLine("#!")), "PythonShellJavaScriptPythonnonenone");

    // --- Colours: every lexer exists and knows its own words ---
    WNDCLASSW type{};
    type.lpfnWndProc = DefWindowProcW;
    type.lpszClassName = L"typing_test";
    RegisterClassW(&type);
    Scintilla_RegisterClasses(GetModuleHandleW(nullptr));
    scintilla = CreateWindowExW(0, L"Scintilla", L"", WS_CHILD, 0, 0, 100, 100, CreateWindowW(L"typing_test", L"", 0, 0, 0, 100, 100, nullptr, nullptr, nullptr, nullptr), nullptr, nullptr, nullptr);
    std::set<std::string> files;
    std::mt19937 random(7);
    for (const Language& language : Languages()) {
        Scintilla::ILexer5* lexer = CreateLexer(language.lexer.c_str());
        Equal(language.name + " has its lexer " + language.lexer, lexer ? "yes" : "no", "yes");
        if (lexer) lexer->Release();
        Equal(language.name + " has looks", LooksOf(language.lexer).empty() ? "no" : "yes", "yes");
        for (std::size_t at = 0; at < language.files.size();) {
            const std::size_t end = std::min(language.files.find(';', at), language.files.size());
            const std::string file = language.files.substr(at, end - at);
            Equal(file + " belongs to one language", files.insert(file).second ? "yes" : "no", "yes");
            at = end + 1;
        }
        if (!language.line.empty()) { // Its own comment must look like one.
            const std::string made = Colours(language, (language.name == "PHP" ? "<?php " : "") + ToggleComment("words", language.line, "", ""));
            Equal(language.name + " comments", made.find("Comment:") != std::string::npos ? "yes" : "no: " + made, "yes");
        }
        if (!language.open.empty()) {
            const std::string made = Colours(language, (language.name == "PHP" ? "<?php " : "") + language.open + " words " + language.close);
            Equal(language.name + " block comments", made.find("Comment:") != std::string::npos ? "yes" : "no: " + made, "yes");
        }
        std::string noise(4000, ' '); // Any text at all must be safe.
        for (char& c : noise) c = static_cast<char>(random() % 100 < 70 ? 32 + random() % 95 : random() % 256 | 1);
        Colours(language, noise);
    }
    const auto look = [](const char* name, const std::string& text) { return Colours(*LanguageNamed(name), text); };
    Equal("Python", look("python", "def go(x):\n    return \"hi\" # no"), "Keyword:def Name:go Keyword:return String:\"hi\" Comment:# no");
    Equal("C++", look("c++", "#include <a>\nint x = 5; // y"), "Directive:#include <a>~ Type:int Number:5 Comment:// y");
    Equal("C++ in #if is not dimmed", look("c++", "#if A\nint x;\n#endif"), "Directive:#if A~ Type:int Directive:#endif");
    Equal("JSON", look("json", "{\"a\": [1, true, \"b\"]}"), "Tag:\"a\" Number:1 Number:true String:\"b\"");
    Equal("JavaScript", look("js", "const a = `x ${b}`;"), "Keyword:const String:`x ${b}`");
    Equal("SQL", look("sql", "SELECT a FROM b WHERE c = 'd'"), "Keyword:SELECT Keyword:FROM Keyword:WHERE String:'d'");
    Equal("PHP", look("php", "<p><?php echo $a; ?></p>"), "Tag:<p> Directive:<?php Keyword:echo Variable:$a Directive:?> Tag:</p>");
    Equal("INI", look("ini", "; a\n[b]\nc=1"), "Comment:; a~ Name:[b]~ Tag:c Keyword:=");
    Equal("PowerShell", look("powershell", "if ($a) { Get-ChildItem }"), "Keyword:if Variable:$a Name:Get-ChildItem");
    Equal("Diff", look("diff", "-old\n+new"), "Removed:-old~ Added:+new");

    // --- Enter ---
    const auto markdown = [](const std::string& text) { return Enter(text, Writing::Markdown); };
    Equal("a list goes on", markdown("- milk|"), "- milk\n- |");
    Equal("numbers go up", markdown("9. a|"), "9. a\n10. |");
    Equal("further in", markdown("  * a|"), "  * a\n  * |");
    Equal("a task starts open", markdown("- [x] a|"), "- [x] a\n- [ ] |");
    Equal("an empty item ends the list", markdown("- a\n- |"), "- a\n|");
    Equal("an empty task too", markdown("- [ ] |"), "|");
    Equal("a quote goes on", markdown("> a|"), "> a\n> |");
    Equal("a list in a quote", markdown("> 1) a|"), "> 1) a\n> 2) |");
    Equal("in the middle", markdown("- a|b"), "- a\n- |b");
    Equal("a line is no list", markdown("---|"), "---\n|");
    Equal("bold is no list", markdown("**a**|"), "**a**\n|");
    Equal("a year is no list", markdown("2024|"), "2024\n|");
    Equal("a huge number", markdown("999999999. a|"), "999999999. a\n1000000000. |");
    Equal("nothing at all", markdown("|"), "\n|");
    Equal("indentation stays", markdown("    code|"), "    code\n    |");
    Equal("switched off", Enter("- a|", Writing::Markdown, false, {}, false), "- a\n|");
    Equal("wiki", Enter("*# a|", Writing::Repeated), "*# a\n*# |");
    Equal("wiki, bold", Enter("*bold*|", Writing::Repeated), "*bold*\n|");
    Equal("wiki, the end", Enter("* |", Writing::Repeated), "|");
    Equal("BBCode", Enter("[*]a|", Writing::BBCode), "[*]a\n[*]|");
    Equal("code", Enter("  x;|", Writing::Code), "  x;\n  |");
    Equal("code, no list", Enter("- a|", Writing::Code), "- a\n|");
    Equal("a block", Enter("if (a) {|", Writing::Code), "if (a) {\n    |");
    Equal("between braces", Enter("  f() {|}", Writing::Code), "  f() {\n      |\n  }");
    Equal("tabs", Enter("\tf() {|}", Writing::Code, false, {false, 4}), "\tf() {\n\t\t|\n\t}");
    Equal("Python", Enter("def a():|", Writing::Code, true), "def a():\n    |");
    Equal("a colon elsewhere", Enter("case 1:|", Writing::Code), "case 1:\n|");

    // --- Comments ---
    Equal("comment", ToggleComment("  a\n\n    b", "//", "", ""), "  // a\n\n  //   b");
    Equal("and back", ToggleComment("  // a\n\n  //   b", "//", "", ""), "  a\n\n    b");
    Equal("half of them", ToggleComment("// a\nb", "//", "", ""), "// // a\n// b");
    Equal("one pair", ToggleComment("  a\nb  ", "", "<!--", "-->"), "  <!-- a\nb -->  ");
    Equal("one pair back", ToggleComment("  <!-- a\nb -->  ", "", "<!--", "-->"), "  a\nb  ");
    Equal("an empty line", ToggleComment("", "#", "", ""), "# ");
    Equal("rem", ToggleComment("remove x", "rem ", "", ""), "rem remove x");
    Equal("no comments at all", ToggleComment("a", "", "", ""), "a");
    Equal("Windows line ends", ToggleComment("a\r\nb\r", "#", "", ""), "# a\r\n# b\r");

    // --- Indentation ---
    Equal("two spaces", Describe(GuessIndent("a\n  b\n    c\n  d\n", {})), "spaces 2");
    Equal("tabs", Describe(GuessIndent("a\n\tb\n\t\tc\n", {})), "tabs 4");
    Equal("nothing to see", Describe(GuessIndent("a\nb\n", {false, 8})), "nothing");
    Equal("comments do not count", Describe(GuessIndent("/*\n * a\n * b\n */\nx {\n    y\n    z\n}\n", {})), "spaces 4");
    Equal("only one depth", Describe(GuessIndent("a:\n  b\nc:\n  d\n", {})), "spaces 2");

    // --- Folding ---
    const auto folds = [](std::string_view text, Highlight highlight = Highlight::Markdown) {
        std::string levels;
        for (const FoldLine& line : FoldLines(text, highlight)) levels += std::to_string(line.level) + (line.folds ? "+" : "");
        return levels;
    };
    Equal("headings", folds("a\n# b\nc\n## d\ne\n# f\ng"), "00+11+20+1");
    Equal("nothing below", folds("# a\n# b\n"), "00+1");
    Equal("underlined", folds("a\n===\nb\n\nc\n---\nd"), "0+1111+22");
    Equal("no heading in code", folds("# a\n```py\n# b\n```\nc"), "0+1+221");
    Equal("a longer fence", folds("~~~~\n~~~\n~~~~\na"), "0+110");
    Equal("no fence", folds("```a`b\n# c\nd"), "00+1");
    Equal("a hashtag", folds("#a\nb"), "00");
    Equal("a line below a list", folds("- a\n---\nb"), "000");
    Equal("settings on top", folds("---\na: b\n---\n# c\nd"), "0+110+1");
    Equal("wiki", folds("== a ==\nb\n=== c ===\nd", Highlight::MediaWiki), "1+22+3");
    Equal("Textile", folds("h1. a\r\nb\r\nh2(x). c\r\nd", Highlight::Textile), "0+11+2");
    Equal("no headings", folds("[b]a[/b]", Highlight::BBCode), "");
    Equal("empty", folds(""), "0");
    const auto headings = [](std::string_view text, Highlight highlight = Highlight::Markdown) {
        std::string all;
        for (const Heading& each : FindHeadings(text, highlight)) all += std::to_string(each.line) + ":" + std::to_string(each.level) + ":" + each.title + " ";
        return all;
    };
    Equal("outline", headings("# A **b** `c` #\n\n## [d](e)\n```\n# no\n```\nx\n===\n# "), "0:1:A b c 2:2:d 6:1:x 8:1: ");
    Equal("outline of a wiki", headings("== a b ==\n", Highlight::MediaWiki), "0:2:a b ");
    Equal("outline of Textile", headings("a\nh2(x). c", Highlight::Textile), "1:2:c ");
    Equal("outline of HTML", headings("<p>\n<h1 class=x>A <b>b</b></h1>\r\n<H2>c</H2><hr><h3>", Highlight::Html), "1:1:A b 2:2:c ");

    // --- The user's own languages ---
    Equal("no name", AddLanguage("files=*.q"), "It has no name= line.");
    Equal("no files", AddLanguage("name=Q"), "It has no files= line.");
    Equal("unknown", AddLanguage("name=Q\nfiles=*.q\nlike=Klingon"), "like= names no language that MD++ knows.");
    Equal("own", AddLanguage("; mine\nname=Quest\r\nfiles=*.quest; *.PY\nlike=C++\ncomment=--\nblock={ }\nwords=reward\nwords=npc\n"), "");
    const Language* own = LanguageOfFile("a.quest");
    Equal("own is found", Name(own) + Name(LanguageOfFile("x.py")), "QuestQuest");
    if (own) Equal("own words", Colours(*own, "npc reward int") + own->line + own->open + own->close, "Keyword:npc Keyword:reward Type:int--{}");

    for (int i = 0; i < 200000; ++i) { // Enter on anything at all.
        std::string text;
        for (int n = random() % 12; n > 0; --n) text += "-*+>#[]x 1.)\t{:\n"[random() % 17];
        text.insert(random() % (text.size() + 1), "|");
        for (const Writing writing : {Writing::Plain, Writing::Markdown, Writing::Repeated, Writing::BBCode, Writing::Code}) Enter(text, writing, true);
        ToggleComment(text, "#", "", ""), ToggleComment(text, "", "/*", "*/"), GuessIndent(text, {});
        for (const Highlight highlight : {Highlight::Markdown, Highlight::MediaWiki, Highlight::Textile}) FoldLines(text, highlight);
    }
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
