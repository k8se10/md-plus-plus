// Tests for the MDP to Markdown converter and the data block reader.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "../src/convert/mdp_to_markdown.h"
#include "../src/markdown/gfm.h"
#include "../src/mdp/data_block.h"
#include "../src/mdp/sha256.h"

using mdpp::convert::ConvertMdp;
using mdpp::convert::MdpResult;
using mdpp::convert::StyleMode;

namespace {

int failures = 0;

void Equal(const char* name, const std::string& actual, const std::string& expected) {
    if (actual == expected) return;
    ++failures;
    std::printf("FAIL %s\n--- expected\n%s\n--- actual\n%s\n", name, expected.c_str(), actual.c_str());
}

void True(const char* name, bool value) {
    if (value) return;
    ++failures;
    std::printf("FAIL %s\n", name);
}

MdpResult Convert(const std::string& source, StyleMode mode = StyleMode::Drop) {
    return ConvertMdp(source, {"doc.assets", mode});
}
std::string Md(const std::string& source) { return Convert(source).markdown; }

const std::string kHello = "file path=\"a b.txt\" size=5 sha256=" + mdpp::mdp::Sha256Hex("hello") + " encoding=base64\naGVsbG8=\nend\n";

std::string Data(const std::string& records) { return "\n<!--mdp-data 1\n" + records + "-->\n"; }

void Styles() {
    Equal("inline", Md("a <!--mdp color=red-->b<!--/mdp--> c\n"), "a b c\n");
    Equal("line start", Md("<!--mdp color=red-->**b**<!--/mdp--> c\n"), "**b** c\n");
    Equal("nested", Md("<!--mdp color=red-->a<!--mdp size=9-->b<!--/mdp--><!--/mdp-->\n"), "ab\n");
    Equal("own line", Md("a\n\n<!--mdp size=9-->\n\nb\n\n<!--/mdp-->\n\nc\n"), "a\n\n\nb\n\n\nc\n");
    Equal("own line splits paragraphs", Md("a\n<!--mdp size=9-->\nb\n<!--/mdp-->\nc"), "a\n\nb\n\nc");
    Equal("crlf", Md("a\r\n<!--mdp size=9-->\r\nb<!--/mdp-->\r\n"), "a\r\n\r\nb\r\n");
    Equal("code span", Md("`<!--mdp x=1-->` <!--mdp x=1-->y<!--/mdp-->"), "`<!--mdp x=1-->` y");
    Equal("fence", Md("```\n<!--mdp x=1-->\ny<!--/mdp-->\n```\n"), "```\n<!--mdp x=1-->\ny<!--/mdp-->\n```\n");
    Equal("unclosed fence", Md("```\n<!--mdp x=1-->"), "```\n<!--mdp x=1-->");
    Equal("indented code", Md("a\n\n    <!--mdp x=1-->\n    b<!--/mdp-->\n"), "a\n\n    <!--mdp x=1-->\n    b<!--/mdp-->\n");
    Equal("quoted fence", Md("> ```\n> <!--mdp x=1-->\n> ```\n"), "> ```\n> <!--mdp x=1-->\n> ```\n");
    Equal("around fence", Md("<!--mdp x=1-->\n```\na\n```\n<!--/mdp-->\n"), "```\na\n```\n");
    Equal("code after mark at line start", Md("<!--mdp x=1-->`<!--mdp y=1-->`<!--/mdp-->"), "`<!--mdp y=1-->`");
    Equal("delimiters stay apart", Md("`a`<!--mdp x=1-->`b`<!--/mdp--> **c**<!--mdp x=1-->*d*<!--/mdp-->"),
          "`a`<!-- -->`b` **c**<!-- -->*d*");
    Equal("other comments", Md("<!-- mdp --> <!--mdpx--> <!--mdp-data 1-->\n"), "<!-- mdp --> <!--mdpx--> <!--mdp-data 1-->\n");
    Equal("bom", Md("\xEF\xBB\xBF<!--mdp x=1-->a<!--/mdp-->"), "\xEF\xBB\xBF" "a");

    const auto result = Convert("<!--mdp color=red-->a<!--/mdp--> b<!--/mdp-->");
    True("reports styling", result.simplified.size() == 1 && result.simplified[0].find("color") != std::string::npos);
    True("reports unmatched", result.warnings.size() == 1);
}

void HtmlStyles() {
    const auto html = [](const std::string& s) { return Convert(s, StyleMode::AsHtml).markdown; };
    Equal("html inline", html("a <!--mdp color=#f00 size=20-->b<!--/mdp-->"), "a <span data-mdp style=\"color:#f00;font-size:20px;\">b</span >");
    Equal("html block", html("<!--mdp color=red-->\nb\n<!--/mdp-->\n"), "\n<div style=\"color:red;\">\n\nb\n\n</div>\n\n");
    Equal("html rejects injection", html("<!--mdp color=\"red;background:url(//x)\" font=\"a'b\" size=9999-->b<!--/mdp-->"), "b");
}

std::string Shown(const std::string& s) { return mdpp::markdown::RenderUnsafeHtml(Convert(s, StyleMode::AsHtml).markdown); }

void StylesAcrossBlocks() {
    const std::string on = "<span data-mdp style=\"color:red;\">", off = "</span >", open = "<!--mdp color=red-->", close = "<!--/mdp-->";
    Equal("one block", Shown("a " + open + "b" + close + " c\n"), "<p>a " + on + "b" + off + " c</p>\n");
    Equal("two paragraphs", Shown("a " + open + "b\n\nc" + close + " d\n"), "<p>a " + on + "b" + off + "</p>\n<p>" + on + "c" + off + " d</p>\n");
    Equal("list items", Shown("- " + open + "a\n- b\n- c" + close + "\n"), "<ul>\n<li>" + on + "a" + off + "</li>\n<li>" + on + "b" + off + "</li>\n<li>" + on + "c" + off + "</li>\n</ul>\n");
    Equal("heading, code and quote between", Shown(open + "a\n\n# b\n\n```\nc\n```\n\n> d" + close + "\n"),
          "<p>" + on + "a" + off + "</p>\n<h1>" + on + "b" + off + "</h1>\n<pre><code>c\n</code></pre>\n<blockquote>\n<p>" + on + "d" + off + "</p>\n</blockquote>\n");
    const std::string table = Shown("|" + open + "a|b|\n|-|-|\n|c" + close + "|d|\n");
    True("table cells", table.find("<th>" + on + "a" + off + "</th>\n<th>" + on + "b" + off + "</th>") != std::string::npos &&
                            table.find("<td>" + on + "c" + off + "</td>\n<td>d</td>") != std::string::npos);
    const std::string nested = Shown(open + "a <!--mdp background=blue-->b\n\nc" + close + " d" + close + " e\n");
    const std::string inner = "<span data-mdp style=\"background-color:blue;\">";
    Equal("nested", nested, "<p>" + on + "a " + inner + "b" + off + off + "</p>\n<p>" + on + inner + "c" + off + " d" + off + " e</p>\n");
    Equal("the user's own span is theirs", Shown("<span style=\"color:red\">a\n\nb</span>\n"), "<p><span style=\"color:red\">a</p>\n<p>b</span></p>\n");
    std::string many;
    for (int i = 0; i < 2000; ++i) many += open;
    many += "x\n\n";
    for (int i = 0; i < 2000; ++i) many += "y\n\n";
    for (int i = 0; i < 2000; ++i) many += close;
    True("deep nesting does not explode", Shown(many).size() < 2'000'000);
}

void LooseEnds() {
    const std::string other = "file path=\"b.txt\" size=1 sha256=" + mdpp::mdp::Sha256Hex("x") + " encoding=base64\neA==\nend\n";
    const std::string sameName = "file path=\"a b.txt\" size=1 sha256=" + mdpp::mdp::Sha256Hex("x") + " encoding=base64\neA==\nend\n";
    const auto files = [](const std::string& text) {
        std::string out;
        for (const auto& each : mdpp::mdp::SplitDataBlock(text).attachments) out += each.path + "=" + each.bytes + ";";
        return out;
    };
    const auto split = [](const std::string& text) { return mdpp::mdp::SplitDataBlock(text); };

    // Text after the block.
    for (const char* eol : {"\n", "\r\n"}) {
        std::string text = "t\n" + Data(kHello) + "Added later.\n";
        if (eol[0] == '\r') for (std::size_t at = 0; (at = text.find('\n', at)) != std::string::npos; at += 2) text.insert(at, 1, '\r');
        const auto r = split(text);
        Equal("text after the block: files", files(text), "a b.txt=hello;");
        Equal("text after the block: text", r.after, std::string("Added later.") + eol);
        True("text after the block: no warning", r.warnings.empty());
    }
    Equal("it is part of the document", Md("[a](mdp:a%20b.txt)\n" + Data(kHello) + "\n**More**\n"), "[a](doc.assets/a%20b.txt)\n\n\n\n**More**\n");
    True("blank lines after it are nothing", split("t\n" + Data(kHello) + "\n \n\n").after.empty());
    Equal("two documents joined", files("one\n" + Data(kHello) + "two\n" + Data(other)), "a b.txt=hello;b.txt=x;");
    Equal("and their text", split("one\n" + Data(kHello) + "two\n" + Data(other) + "three\n").after, "two\n\n\nthree\n");
    Equal("the same file twice is one", files("t\n" + Data(kHello + kHello)), "a b.txt=hello;");
    True("without a warning", split("t\n" + Data(kHello + kHello)).warnings.empty());
    const std::string example = "```\n" + Data(kHello).substr(1) + "```\n\nText.\n";
    Equal("an example in a code block stays text", Md(example), example);
    Equal("a real one after an example", files(example + Data(other)), "b.txt=x;");
    Equal("one that closes on a text line", files("t\n\n<!--mdp-data 1\n" + kHello + "text goes on\n\nmore --> text\n"), "a b.txt=hello;");
    Equal("and the text", split("t\n\n<!--mdp-data 1\n" + kHello + "text goes on\n").after, "text goes on\n");
    Equal("a lost end costs one file", files("t\n" + Data(kHello.substr(0, kHello.size() - 4) + other)), "b.txt=x;");

    // Git conflicts.
    const std::string ours = "<<<<<<< HEAD\n", middle = "=======\n", theirs = ">>>>>>> branch\n", base = "||||||| 1234567\n";
    const auto conflicted = [&](const std::string& name, const std::string& text, const std::string& wanted) {
        Equal(name.c_str(), files(text), wanted);
        True((name + ": says so").c_str(), !split(text).warnings.empty());
    };
    conflicted("a file on each side", "t\n" + Data(ours + kHello + middle + other + theirs), "a b.txt=hello;b.txt=x;");
    conflicted("with the ancestor", "t\n" + Data(ours + kHello + base + sameName + middle + other + theirs), "a b.txt=hello;b.txt=x;");
    conflicted("beside shared files", "t\n" + Data(kHello + ours + middle + other + theirs), "a b.txt=hello;b.txt=x;");
    conflicted("two versions of a file", "t\n" + Data(ours + kHello + middle + sameName + theirs), "a b.txt=hello;");
    const std::size_t line = kHello.find('\n') + 1, sameLine = sameName.find('\n') + 1;
    conflicted("inside a record", "t\n" + Data(ours + kHello.substr(0, line) + "aGVsbG8=\n" + middle + sameName.substr(0, sameLine) + "eA==\n" + theirs + "end\n"), "a b.txt=hello;");
    conflicted("around the end", "t\n\n<!--mdp-data 1\n" + ours + kHello + "-->\n" + middle + other + "-->\n" + theirs, "a b.txt=hello;b.txt=x;");
    conflicted("from above the block", "t\n" + ours + "one\n\n<!--mdp-data 1\n" + kHello + middle + "two\n\n<!--mdp-data 1\n" + other + theirs + "-->\n", "a b.txt=hello;b.txt=x;");
    Equal("only one side has a block", files("t\n" + ours + Data(kHello) + middle + theirs), "a b.txt=hello;");
    Equal("whose marks stay in the text", split("t\n" + ours + Data(kHello) + middle + theirs).after, middle + theirs);
}

void Drawings() {
    const std::string open = "```mdp-svg", close = "\n```\n";
    auto r = Convert("x\n\n" + open + " name=logo alt=\"A [b]\"\n<svg><g/></svg>" + close);
    Equal("drawing link", r.markdown, "x\n\n![A \\[b\\]](doc.assets/logo.svg)\n");
    True("drawing file", r.assets.size() == 1 && r.assets[0].path == "logo.svg" &&
                             r.assets[0].bytes == "<svg xmlns=\"http://www.w3.org/2000/svg\"><g/></svg>\n");
    r = Convert(open + " name=logo width=50% alt='\n<svg xmlns=\"n\"/>" + close);
    True("keeps namespace", r.assets.size() == 1 && r.assets[0].bytes == "<svg xmlns=\"n\"/>\n");
    Equal("drawing width", r.markdown, "<p><img src=\"doc.assets/logo.svg\" alt=\"'\" width=\"50%\"></p>\n");
    Equal("drawing in quote", Md("> " + open + "\n> <svg/>\n> ```\n"), "> ![](doc.assets/drawing.svg)\n");
    r = Convert(open + "\n<svg/>" + close + open + "\n<svg/>" + close);
    True("unique names", r.assets.size() == 2 && r.assets[1].path == "drawing-2.svg");
    r = Convert(open + " name=../../x\n<svg/>" + close);
    True("unsafe name", r.assets.size() == 1 && r.assets[0].path == "drawing.svg" && r.warnings.size() == 1);
    const std::string broken = open + "\n<svgfoo>" + close;
    r = Convert(broken);
    True("not an svg", r.markdown == broken && r.warnings.size() == 1 && r.assets.empty());
    const std::string plain = "```svg\n<svg/>" + close;
    Equal("plain svg code stays code", Md(plain), plain);
}

void Attachments() {
    auto r = Convert("[a](mdp:a%20b.txt) ![b](<mdp:A b.txt>)\n\n[r]: mdp:a%20b.txt \"t\"\n\n<img src='mdp:a%20b.txt#z'>\n" + Data(kHello));
    Equal("references", r.markdown,
          "[a](doc.assets/a%20b.txt) ![b](<doc.assets/a%20b.txt>)\n\n[r]: doc.assets/a%20b.txt \"t\"\n\n<img src='doc.assets/a%20b.txt#z'>\n\n");
    True("attachment", r.assets.size() == 1 && r.assets[0].bytes == "hello" && r.warnings.empty());
    Equal("not references", Convert("mdp:a `](mdp:a%20b.txt)` (mdp:a)" + Data(kHello)).markdown, "mdp:a `](mdp:a%20b.txt)` (mdp:a)\n");
    r = Convert("[a](mdp:gone.png)");
    True("missing", r.markdown == "[a](mdp:gone.png)" && r.warnings.size() == 1);

    const auto bad = [](const std::string& records) {
        const auto result = Convert("t\n" + Data(records));
        return result.markdown == "t\n\n" && result.assets.empty() && result.warnings.size() == 1;
    };
    const std::string tail = kHello.substr(kHello.find(" size="));
    for (const char* path : {"../x", "/x", "C:/x", "a/../x", "a\\x", "nul", "NUL.txt", "com1.svg", "a.", "a//b", "x:y", ".", "a/ b"}) {
        True(path, bad("file path=\"" + std::string(path) + "\"" + tail));
    }
    std::string damaged = kHello;
    damaged.replace(damaged.find("aGVs"), 4, "aGVt");
    True("checksum", bad(damaged));
    True("bad base64", bad("file path=a size=5 sha256=0 encoding=base64\n****\nend\n"));
    True("unknown record", bad("history x=1\nabc\nend\n"));
    True("duplicate", Convert(Data(kHello + kHello)).assets.size() == 1);

    r = Convert("t\n\n<!--mdp-data 1\n" + kHello.substr(0, kHello.size() - 8));
    True("cut short", r.markdown == "t\n\n" && r.assets.empty() && r.warnings.size() == 2);
    r = Convert("t\n\n<!--mdp-data 9\nzzz\n-->\n");
    True("newer version", r.markdown == "t\n\n" && r.warnings.size() == 1);
    const std::string sample = "```\n<!--mdp-data 1\n-->\n```\n";
    Equal("data block shown as code", Md(sample), sample);
}

void WriteBlock() {
    for (std::size_t size : {0, 1, 2, 3, 56, 57, 58, 5000}) {
        std::string bytes;
        for (std::size_t i = 0; i < size; ++i) bytes += static_cast<char>(i * 7);
        const std::string text = "body\n" + mdpp::mdp::WriteDataBlock({{"a/b.bin", bytes}, {"c.txt", "x"}});
        const auto split = mdpp::mdp::SplitDataBlock(text);
        True("data block round trip", split.body == "body\n" && split.warnings.empty() && split.attachments.size() == 2 &&
                                          split.attachments[0].bytes == bytes && split.attachments[1].bytes == "x");
    }
    True("no attachments, no block", mdpp::mdp::WriteDataBlock({}).empty());
}

std::vector<std::string> SpecExamples(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::string text{std::istreambuf_iterator<char>(in), {}};
    std::erase(text, '\r');
    std::vector<std::string> out;
    const std::string fence(32, '`');
    std::size_t at = 0;
    while ((at = text.find("\n" + fence + " example", at)) != std::string::npos) {
        const std::size_t begin = text.find('\n', at + 1) + 1;
        const std::size_t end = text.find("\n.\n", begin - 1);
        if (end == std::string::npos) break;
        std::string example = end + 1 > begin ? text.substr(begin, end + 1 - begin) : std::string{};
        for (std::size_t tab; (tab = example.find("\xE2\x86\x92")) != std::string::npos;) example.replace(tab, 3, "\t");
        out.push_back(std::move(example));
        at = end;
    }
    return out;
}

void SpecAndFuzz(const char* specPath) {
    const auto examples = SpecExamples(specPath);
    True("spec examples found", examples.size() > 600);
    for (const auto& example : examples) Equal("Markdown is unchanged", Md(example), example);

    const std::vector<std::string> pieces = {
        "<!--mdp color=red-->", "<!--/mdp-->", "<!--mdp", "-->", "`", "```", "```mdp-svg name=a\n<svg/>\n```\n", "```mdp-bbcode\n[b]x[/b][list][*]a\n\n```\n", "```mdp-wiki\n", "> ```mdp-rst\n", "\n", "\r", "\r\n",
        "> ", "- ", "    ", "\t", "](mdp:", "src=\"mdp:a", "mdp:", "|a|b|\n|-|-|\n", "\n<!--mdp-data 1\n", kHello, "end\n", "\\", std::string(1, '\0'), "\xFF"};
    std::size_t assets = 0;
    std::mt19937 random(20261222);
    for (int i = 0; i < 20000; ++i) {
        std::string text = examples.empty() ? std::string{} : examples[random() % examples.size()];
        for (unsigned n = random() % 8; n > 0; --n) text.insert(random() % (text.size() + 1), pieces[random() % pieces.size()]);
        for (StyleMode mode : {StyleMode::Drop, StyleMode::AsHtml}) {
            for (const auto& asset : Convert(text, mode).assets) {
                ++assets;
                True("fuzz path is safe", mdpp::mdp::IsSafePath(asset.path));
            }
        }
    }

    std::printf("%zu spec examples, 40000 fuzz conversions, %zu assets\n", examples.size(), assets);

    // Hostile sizes must stay roughly linear; a quadratic step would time out.
    std::string many;
    for (int i = 0; i < 200000; ++i) many += "<!--mdp a=b-->x";
    True("many marks", Md(many) == std::string(200000, 'x'));
    many.clear();
    for (int i = 0; i < 200000; ++i) many += "](mdp:";
    Convert(many);
    many.clear();
    for (int i = 0; i < 200000; ++i) many += "<!--mdp ";
    True("many openers", Md(many) == many);
    many.clear();
    for (int i = 0; i < 20000; ++i) many += "```mdp-svg\n<svg/>\n```\n";
    True("many drawings", Convert(many).assets.size() == 20000);
}

} // namespace

// Blocks in another markup language become part of the document.
void OtherLanguages() {
    const auto drop = [](const std::string& text) { return ConvertMdp(text, {"f", StyleMode::Drop}).markdown; };
    const auto html = [](const std::string& text) { return mdpp::markdown::RenderUnsafeHtml(ConvertMdp(text, {"f", StyleMode::AsHtml}).markdown); };
    const auto has = [&](const char* name, const std::string& text, const std::string& part) {
        const std::string made = html(text);
        if (made.find(part) == std::string::npos) Equal(name, made, part);
    };
    const std::string end = "\n```\n";
    Equal("bbcode", drop("a\n```mdp-bbcode\n[b]x[/b] [i]y[/i]" + end + "b\n"), "a\n\n**x** *y*\n\nb\n");
    has("bbcode colour and size", "```mdp-bbcode\n[size=5][color=red]Mod[/color][/size]" + end, "color:red");
    has("bbcode spoiler", "```mdp-bbcode\n[spoiler=Log]Fixed[/spoiler]" + end, "<summary>Log</summary>");
    has("textile", "```mdp-textile\nh2. T\n\n*b*" + end, "<h2>T</h2>");
    has("textile bold is bold", "```mdp-textile\nh2. T\n\n*b*" + end, "<strong>b</strong>");
    for (const char* name : {"mdp-wiki", "mdp-mediawiki"}) has(name, std::string("```") + name + "\n'''b''' [https://x.y l]" + end, "<strong>b</strong> <a href=\"https://x.y\">l</a>");
    has("rst", "```mdp-rst\nTitle\n=====\n\n*i*" + end, "<h1>Title</h1>");
    has("words after the name", "```mdp-bbcode title=x\n[b]x[/b]" + end, "<strong>x</strong>");
    has("tildes", "~~~mdp-bbcode\n[b]x[/b]\n~~~\n", "<strong>x</strong>");
    has("an unknown language stays readable", "```mdp-klingon\n[b]x[/b]" + end, "[b]x[/b]");
    has("ordinary bbcode code stays code", "```bbcode\n[b]x[/b]" + end, "[b]x[/b]");
    has("an example stays an example", "````\n```mdp-bbcode\n[b]x[/b]\n```\n````\n", "[b]x[/b]");
    has("in a quote", "> a\n>\n> ```mdp-bbcode\n> [b]x[/b]\n>\n> [i]y[/i]\n> ```\n>\n> b\n", "<p><em>y</em></p>\n<p>b</p>\n</blockquote>");
    has("in a list", "- a\n\n  ```mdp-bbcode\n  [b]x[/b]\n\n  y\n  ```\n- b\n", "<p>y</p>\n</li>\n<li>");
    has("as a list item", "1. ```mdp-bbcode\n   [b]x[/b]\n\n   y\n   ```\n2. b\n", "<p>y</p>\n</li>\n<li>");
    has("inside a style", "<!--mdp color=red-->a\n\n```mdp-bbcode\n[b]x[/b]" + end + "\nb<!--/mdp-->\n", "color:red;\"><strong>x</strong>");
    has("windows lines", "a\r\n\r\n```mdp-bbcode\r\n[b]x[/b]\r\n[*]\r\n```\r\nb\r\n", "<strong>x</strong>");
    has("markdown in it is only text", "```mdp-bbcode\n**x** # y" + end, "**x** # y");
    has("a packed picture", "```mdp-bbcode\n[img]mdp:a%20b.txt[/img]" + end + Data(kHello), "src=\"f/a%20b.txt\"");
    Equal("an empty block", html("a\n\n```mdp-bbcode\n```\n\nb\n"), "<p>a</p>\n<p>b</p>\n");
    const std::string bad = html("```mdp-textile\n<script>x()</script>\"a\":javascript:x()" + end + "```mdp-bbcode\n[url=javascript:x()]a[/url][color=red;position:fixed]b[/color]" + end);
    if (bad.find("<script") != std::string::npos || bad.find("href=\"javascript") != std::string::npos || bad.find("position:fixed;") != std::string::npos) Equal("nothing dangerous", bad, "");
    if (ConvertMdp("```mdp-bbcode\n[color=red]x[/color]" + end, {"f", StyleMode::Drop}).simplified.empty()) Equal("dropped colour is said", "no", "yes");
}

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Equal("sha256 empty", mdpp::mdp::Sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    Equal("sha256 abc", mdpp::mdp::Sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    Styles();
    HtmlStyles();
    StylesAcrossBlocks();
    LooseEnds();
    OtherLanguages();
    Drawings();
    Attachments();
    WriteBlock();
    SpecAndFuzz(argv[1]);
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
