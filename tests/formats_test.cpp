// Converts real snippets of every format into MDP and back.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "../src/convert/formats.h"
#include "../src/convert/native_format.h"
#include "../src/convert/zip.h"

using namespace mdpp::convert;

namespace {
int failures = 0;
void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- want\n%s\n---\n", name.c_str(), got.c_str(), want.c_str());
}
void True(const std::string& name, bool value) { Equal(name, value ? "yes" : "no", "yes"); }

void Read(Format format, const std::string& name, const std::string& source, const std::string& mdp) { Equal(name, ToMdp(source, format).text, mdp); }
void Write(Format format, const std::string& name, const std::string& mdp, const std::string& want) { Equal(name, FromMdp(mdp, format).text, want); }

void Html() {
    constexpr Format f = Format::Html;
    Read(f, "html inline", "<p>a <b>bold</b>, <i>it</i> <u>under</u> <s>gone</s> H<sub>2</sub>O</p>", "a **bold**, *it* <ins>under</ins> ~~gone~~ H<sub>2</sub>O\n");
    Read(f, "html style", "<span style='color:red; font-size:20px'>x</span>", "<!--mdp color=red size=20-->x<!--/mdp-->\n");
    Read(f, "full html is kept", "<!doctype html>\n<style>p { color: red }</style>\n\n<p onclick='go()'>x</p>\n<pre>a\n\nb</pre>\n\n<script>\n\ngo = 1;\n</script>", "<div>\n<style>p { color: red }</style>\n<p onclick='go()'>x</p>\n<pre>a\n&#32;\nb</pre>\n<script>\ngo = 1;\n</script>\n</div>\n");
    Read(f, "html font", "<font color=blue size=5>x</font>", "<!--mdp color=blue size=24-->x<!--/mdp-->\n");
    Read(f, "html unclosed", "<ul><li>a<li>b<ul><li>c</ul></ul><p>x<p>y", "- a\n- b\n  - c\n\nx\n\ny\n");
    Read(f, "html table", "<table><tr><th>a<th align=right>b<tr><td>1|2<td><b>3</b></table>", "| a | b |\n| --- | ---: |\n| 1\\|2 | **3** |\n");
    Read(f, "html break in italics", "<p><em>One</em><em><br></em><span style='color:#5d4037'><em><br>Two<br></em></span>Three</p>", "*One*\\\n<!--mdp color=#5d4037-->\\\n*Two*\\\n<!--/mdp-->Three\n");
    Read(f, "html coloured cells", "<table><tr><th style='background-color:#123456'><span style='color:#fff'>a</span></th><td>b</td></tr></table>", "| <!--mdp color=#fff background=#123456-->a<!--/mdp--> | b |\n| --- | --- |\n");
    True("html merged cells stay html", ToMdp("<table><tr><td colspan=2>a</td></tr></table>", f).text.starts_with("<table>"));
    Read(f, "html code", "<pre><code class='language-js'>a\n```\nb</code></pre>", "````js\na\n```\nb\n````\n");
    Read(f, "html bad link", "<a href='java&#10;script:x'>k</a>", "k\n");
    True("full html is reported when lost", !FromMdp("<script>x()</script>\n\ntext\n", Format::BBCode).simplified.empty());
    True("and not run by a converter", FromMdp("<script>x()</script>\n\ntext\n", Format::BBCode).text == "text\n");
    Read(f, "html blocks in inline", "<b><p>a</p><p>b</p></b>", "**a**\n\n**b**\n");
}

// Editor commands inside another format.
void Native() {
    using mdpp::editor::LineStyle;
    const auto marks = [](Format f, const char* open, const char* close) {
        const auto made = MarksIn(f, open, close);
        return made ? made->open + "|" + made->close : "none";
    };
    Equal("native bold", marks(Format::BBCode, "**", "**") + " " + marks(Format::Html, "**", "**") + " " + marks(Format::Textile, "**", "**") + " " +
                             marks(Format::MediaWiki, "**", "**") + " " + marks(Format::ReStructuredText, "**", "**") + " " + marks(Format::Rtf, "**", "**"),
          "[b]|[/b] <strong>|</strong> *|* '''|''' **|** {\\b |}");
    Equal("native colour", marks(Format::BBCode, "<!--mdp color=red-->", "<!--/mdp-->"), "[color=red]|[/color]");
    Equal("rtf colours need the file's list", marks(Format::Rtf, "<!--mdp color=red-->", "<!--/mdp-->"), "none");
    Equal("rst has no underline", marks(Format::ReStructuredText, "<ins>", "</ins>"), "none");
    Equal("text has no bold", marks(Format::PlainText, "**", "**"), "none");
    Equal("native link", WordsIn(Format::MediaWiki, "[a](b)").value_or("none"), "[[b|a]]");
    Equal("native html table has no page around it", BlockIn(Format::Html, "---").value_or("none"), "<hr>");

    const auto lines = [](Format f, const char* text, LineStyle style) { return RestyleLinesIn(f, text, style).value_or("none"); };
    Equal("native list", lines(Format::BBCode, "a\r\n[b]b[/b]", LineStyle::Bullets), "[list]\n[*]a\n[*][b]b[/b]\n[/list]");
    Equal("native html list", lines(Format::Html, "a\n<p>b</p>", LineStyle::Numbers), "<ol>\n<li>a</li>\n<li>b</li>\n</ol>");
    Equal("native heading", lines(Format::Textile, "T", LineStyle::Heading2), "h2. T");
    Equal("native heading off", lines(Format::Textile, "h2. T", LineStyle::Heading2), "T");
    Equal("rst heading fits its words", lines(Format::ReStructuredText, "Longer title", LineStyle::Heading1), "Longer title\n============");
    Equal("rst heading off takes its line", lines(Format::ReStructuredText, "Title\n=====", LineStyle::Heading1), "Title");
    Equal("nothing is lost quietly", lines(Format::Html, "<p class=\"x\">a</p>", LineStyle::Heading1), "none");
    True("native style", StyleOfLineIn(Format::MediaWiki, "== T ==") == LineStyle::Heading2);
}

void BBCode() {
    constexpr Format f = Format::BBCode;
    Read(f, "bbcode inline", "[b]a[/b] [I]b[/I] [u]c[/u] [s]d[/s] [color=red]e[/color] [size=5]f[/size]",
         "**a** *b* <ins>c</ins> ~~d~~ <!--mdp color=red-->e<!--/mdp--> <!--mdp size=24-->f<!--/mdp-->\n");
    Read(f, "bbcode list", "[list]\n[*]a\n[*]b[list=1]\n[*]c\n[/list]\n[/list]", "- a\n- b\n  1. c\n");
    Read(f, "bbcode code", "[code]\n[b]raw[/b] *x*\n[/code]", "```\n[b]raw[/b] *x*\n```\n");
    Read(f, "bbcode paragraphs", "one\ntwo\n\nthree", "one\\\ntwo\n\nthree\n");
    Read(f, "bbcode spoiler", "[spoiler=End]x[/spoiler]", "<details>\n<summary>End</summary>\n\nx\n\n</details>\n");
    Read(f, "bbcode center", "[center][b]x[/b][/center]", "<div align=\"center\">\n\n**x**\n\n</div>\n");
    Write(f, "to bbcode", "# T\n\na **b** <!--mdp color=red size=20-->c<!--/mdp--> [l](https://x.y)\n\n- 1\n- 2\n\n> q\n",
          "[size=6][b]T[/b][/size]\n\na [b]b[/b] [color=red][size=4]c[/size][/color] [url=https://x.y]l[/url]\n\n[list]\n[*]1\n[*]2\n[/list]\n\n[quote]\nq\n[/quote]\n");
}

void Textile() {
    constexpr Format f = Format::Textile;
    Read(f, "textile", "h2. Title\n\nA *b* _i_ -d- +u+ @code@ x^2^ \"link\":https://a.b/c.\n\n* one\n** two\n",
         "## Title\n\nA **b** *i* ~~d~~ <ins>u</ins> `code` x<sup>2</sup> [link](https://a.b/c).\n\n- one\n  - two\n");
    Read(f, "textile table", "|_. a|_. b|\n|1|2|", "| a | b |\n| --- | --- |\n| 1 | 2 |\n");
    Read(f, "textile code", "bc. x *y*\nz\n\nbq. q\n", "```\nx *y*\nz\n```\n\n> q\n");
    Write(f, "to textile", "## T\n\na **b** *c* `d` [l](https://x.y)\n\n- 1\n  - 2\n\n| a | b |\n|---|---|\n| 1 | 2 |\n",
          "h2. T\n\na *b* _c_ @d@ \"l\":https://x.y\n\n* 1\n** 2\n\n|_. a|_. b|\n|1|2|\n");
}

void MediaWiki() {
    constexpr Format f = Format::MediaWiki;
    Read(f, "wiki", "== Title ==\n'''b''' ''i'' [[Main Page|home]] [https://a.b site]\n* one\n** two\n",
         "## Title\n\n**b** *i* [home](Main_Page) [site](https://a.b)\n\n- one\n  - two\n");
    Read(f, "wiki table", "{| class=\"wikitable\"\n! a !! b\n|-\n| 1 || '''2'''\n|}", "| a | b |\n| --- | --- |\n| 1 | **2** |\n");
    Read(f, "wiki template", "{{Info\n|a=1\n}}\n\ntext {{x}} y", "```mediawiki\n{{Info\n|a=1\n}}\n```\n\ntext `{{x}}` y\n");
    Read(f, "wiki code", "<syntaxhighlight lang=\"cpp\">\nint x;\n</syntaxhighlight>\n[[File:a.png|thumb|A cat]]", "```cpp\nint x;\n```\n\n![A cat](a.png)\n");
    Write(f, "to wiki", "## T\n\na **b** *c* [l](https://x.y)\n\n1. x\n2. y\n\n| a |\n|---|\n| 1 |\n",
          "== T ==\n\na '''b''' ''c'' [https://x.y l]\n\n# x\n# y\n\n{| class=\"wikitable\"\n! a\n|-\n| 1\n|}\n");
}

void ReStructuredText() {
    constexpr Format f = Format::ReStructuredText;
    Read(f, "rst", "Title\n=====\n\nSub\n---\n\nA **b** *i* ``c`` `link <https://a.b>`_ and Python_.\n\n.. _Python: https://python.org\n\n- one\n\n  - two\n- three\n",
         "# Title\n\n## Sub\n\nA **b** *i* `c` [link](https://a.b) and [Python](https://python.org).\n\n- one\n  - two\n- three\n");
    Read(f, "rst odd spaces", " \f:t:\n\n\v:a: b\n", "> <strong>t:</strong>\n\n> <strong>a:</strong> b\n"); // It never ended.
    Read(f, "rst code", "Look::\n\n    x = 1\n      y\n\n.. code-block:: python\n   :linenos:\n\n   def f():\n       pass\n",
         "Look:\n\n```\nx = 1\n  y\n```\n\n```python\ndef f():\n    pass\n```\n");
    Read(f, "rst note", ".. note:: Be\n   careful\n\n.. image:: a.png\n   :alt: A\n\n.. a comment\n", "> [!NOTE]\n> Be careful\n\n![A](a.png)\n");
    Read(f, "rst table", "===  ===\na    b\n===  ===\n1    2\n===  ===\n", "| a | b |\n| --- | --- |\n| 1 | 2 |\n");
    Read(f, "rst unknown", ".. toctree::\n   :maxdepth: 2\n\n   a\n", "```rst\n.. toctree::\n   :maxdepth: 2\n\n   a\n```\n");
    Write(f, "to rst", "# T\n\na **b** `c` [l](https://x.y)\n\n- 1\n- 2\n", "T\n===\n\na **b** ``c`` `l <https://x.y>`__\n\n- 1\n- 2\n");
}

void TextAndRtf() {
    Read(Format::PlainText, "text", "a *b*\nc\n\n\n# d", "a \\*b\\*\\\nc\n\n\\# d\n");
    Write(Format::PlainText, "to text", "# T\n\na **b** [l](https://x.y)\n\n- 1\n- 2\n", "T\n\na b l (https://x.y)\n\n- 1\n- 2\n");
    constexpr Format f = Format::Rtf;
    Read(f, "rtf", "{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0 Arial;}}{\\colortbl;\\red255\\green0\\blue0;}\\pard a {\\b bold} \\i it\\i0  \\cf1 red\\cf0 caf\\'e9 \\u" "8364?\\par second\\par}",
         "<!--mdp font=Arial-->\n\na **bold** *it* <!--mdp color=#ff0000-->red<!--/mdp-->caf\xC3\xA9 \xE2\x82\xAC\n\nsecond\n\n<!--/mdp-->\n");
    Read(f, "rtf link", "{\\rtf1 {\\field{\\*\\fldinst HYPERLINK \"https://a.b\"}{\\fldrslt {\\ul here}}} x\\par}", "[here](https://a.b) x\n");
    Read(f, "rtf table", "{\\rtf1 \\trowd\\cellx1\\cellx2\\pard\\intbl a\\cell b\\cell\\row\\pard z\\par}", "|  |  |\n| --- | --- |\n| a | b |\n\nz\n");
    Read(f, "rtf footnote", "{\\rtf1 a{\\super\\chftn}{\\footnote\\pard\\plain {\\super\\chftn} The \\b source\\b0 .} b\\par}", "a[^1] b\n\n[^1]: The **source**.\n");
    Read(f, "rtf word list", "{\\rtf1{\\fonttbl{\\f0 Calibri;}{\\f3\\fcharset2 Symbol;}}\\pard\\li720\\fi-360\\ls1{\\listtext\\pard\\plain\\f3 \\'b7\\tab}one\\par{\\listtext\\f3 \\'b7\\tab}two\\par\\pard\\ilvl1\\ls1{\\listtext 1.\\tab}in\\par\\pard end\\par}",
         "<!--mdp font=Calibri-->\n\n- one\n- two\n  1. in\n\nend\n\n<!--/mdp-->\n");
    Read(f, "rtf code", "{\\rtf1{\\fonttbl{\\f0 Calibri;}{\\f1 Courier New;}}\\f1 a = 1;\\par\\par b\\par\\f0 use {\\f1 x} here\\par}", "<!--mdp font=Calibri-->\n\n```\na = 1;\n\nb\n```\n\nuse `x` here\n\n<!--/mdp-->\n");
    Read(f, "rtf cyrillic", "{\\rtf1\\ansi\\ansicpg1252{\\fonttbl{\\f0 Arial;}{\\f1\\fcharset204 Arial;}}\\f1 \\'cf\\'f0\\f0  \\'e9\\par}", "<!--mdp font=Arial-->\n\n\xD0\x9F\xD1\x80 \xC3\xA9\n\n<!--/mdp-->\n");
    Read(f, "rtf fonts by name", "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\froman Times New Roman;}{\\f1\\fnil{\\*\\falt Arial}Caf\\'e9 Sans 2.0;}{\\f2\\fnil\\fcharset128 \\'82\\'6c\\'82\\'72 Gothic;}}\\pard Most of it is here, {\\f1 this} is {\\f2 not}.\\par}",
         "<!--mdp font=\"Times New Roman\"-->\n\nMost of it is here, <!--mdp font=\"Caf\xC3\xA9 Sans 2.0\"-->this<!--/mdp--> is <!--mdp font=\"\xEF\xBC\xAD\xEF\xBC\xB3 Gothic\"-->not<!--/mdp-->.\n\n<!--/mdp-->\n");
    Read(f, "rtf highlight", "{\\rtf1{\\colortbl;\\red255\\green255\\blue0;}a {\\highlight1 b} c\\par}", "a <!--mdp background=#ffff00-->b<!--/mdp--> c\n");
    const std::string fonts = "<!--mdp font=Georgia-->\n\nOne <!--mdp font=\"Comic Sans MS\"-->two<!--/mdp--> and <!--mdp font=\"\xEF\xBC\xAD\xEF\xBC\xB3 Gothic\"-->three<!--/mdp-->\n\n<!--/mdp-->\n";
    Equal("rtf fonts there and back", ToMdp(FromMdp(fonts, f).text, f).text, fonts);
    const Converted picture = ToMdp("{\\rtf1 a {\\*\\shppict{\\pict\\pngblip\\picwgoal1500 89504e470d0a1a0a\r\n00}}{\\nonshppict{\\pict\\wmetafile8 0100090000}}\\par b {\\pict\\wmetafile8 01000900000355}\\par}", f);
    True("rtf picture is packed: " + picture.text, picture.text.starts_with("a <img src=\"mdp:images/picture-1.png\" alt=\"\" width=\"100\">\n\nb (a picture that could not be brought over)\n\n<!--mdp-data 1\nfile path=\"images/picture-1.png\" size=9"));
    True("and what could not be is said", picture.simplified.size() == 1);
    const Converted inlined = ToMdp("<p><img src='data:image/png;base64,aGVsbG8=' alt=x> <img src='data:image/png;base64,aGVsbG8='></p>", Format::Html);
    True("html picture is packed once: " + inlined.text, inlined.text.starts_with("![x](mdp:images/picture-1.png) ![](mdp:images/picture-1.png)\n") && inlined.text.find("picture-2") == std::string::npos);
    const std::string source = "a **b** *c* <ins>d</ins> \xE6\x97\xA5 {x} <!--mdp color=#ff0000-->e<!--/mdp--> [l](https://x.y)\n\nsecond\n";
    Equal("rtf there and back", ToMdp(FromMdp(source, f).text, f).text, source);
}

const std::vector<std::pair<Format, const char*>> kFormats = {{Format::Html, "html"}, {Format::BBCode, "bbcode"}, {Format::Textile, "textile"},
    {Format::MediaWiki, "mediawiki"}, {Format::ReStructuredText, "rst"}, {Format::PlainText, "text"}, {Format::Rtf, "rtf"}, {Format::Docx, "docx"}, {Format::Odt, "odt"}, {Format::Xml, "xml"}};

// The text of a file, also where it lies packed.
std::string Shown(const Converted& made, Format format) {
    if (!IsPacked(format)) return made.text;
    std::string all;
    for (const ZipEntry& each : ReadZip(made.text).value_or(std::vector<ZipEntry>{})) all += each.bytes;
    return all;
}

// What a reader would call the content survives a trip through each format.
void RoundTrips() {
    const std::string document = "## Heading\n\nSome **bold**, *italic* and a [link](https://a.b/c).\n\nSecond paragraph.\n\n- one\n- two\n  - nested\n\n"
                                 "| a | b |\n| --- | --- |\n| 1 | 2 |\n\n```\ncode *here*\n  indented\n```\n\n1. first\n2. second\n";
    for (const auto& [format, name] : kFormats) {
        const std::string back = ToMdp(FromMdp(document, format).text, format).text;
        for (const char* piece : {"Heading", "bold", "italic", "link", "Second paragraph.", "one", "nested", "first", "second", "code", "here", "indented"}) {
            if (back.find(piece) == std::string::npos) Equal(std::string(name) + " keeps " + piece, back, document);
        }
        if (format == Format::Html || format == Format::MediaWiki || format == Format::Textile) Equal(std::string(name) + " round trip", back, document);
    }
}

// Found by converting the showcase.
void RealDocuments() {
    const std::string note = "> [!WARNING]\n> Hot\n";
    Write(Format::ReStructuredText, "alert to rst", note, ".. warning::\n\n   Hot\n");
    Equal("alert there and back", ToMdp(FromMdp(note, Format::ReStructuredText).text, Format::ReStructuredText).text, note);
    Write(Format::BBCode, "alert to bbcode", note, "[quote]\n[b]Warning[/b]\n\nHot\n[/quote]\n");
    Write(Format::MediaWiki, "link in a wiki table", "| a |\n|---|\n| [x](y) \\| z |\n", "{| class=\"wikitable\"\n! a\n|-\n| [[y|x]] &#124; z\n|}\n");
    Write(Format::ReStructuredText, "raised link in rst", "a<sup>[1](https://x.y)</sup>\n", "a\\ `1 <https://x.y>`__\\\n");
    Write(Format::Textile, "checkbox", "- [x] a\n- [ ] b\n", "* [x] a\n* [ ] b\n");
}

// Whatever a format cannot keep must be said. Found by posting a README to a forum.
void NothingLostQuietly() {
    const auto says = [](const Converted& made, const char* what) {
        return std::ranges::any_of(made.simplified, [&](const std::string& each) { return each.find(what) != std::string::npos; });
    };
    for (const auto& [format, name] : kFormats) {
        const std::string n = name;
        const Converted code = FromMdp("```python\nx = 1\n```\n", format), picture = FromMdp("![Zebra](https://x.y/a.png)\n", format);
        True(n + " code language", code.text.find("python") != std::string::npos || says(code, "languages of code"));
        True(n + " picture description", Shown(picture, format).find("Zebra") != std::string::npos || says(picture, "descriptions of pictures"));
        True(n + " picture address", Shown(picture, format).find("a.png") != std::string::npos || says(picture, "pictures"));
        const Converted link = FromMdp("[Zebra](https://x.y/q) <!--mdp color=red size=20 font=Arial background=yellow-->w<!--/mdp--> <ins>u</ins> ~~s~~ <kbd>k</kbd> a<sup>2</sup>\n", format);
        True(n + " link address", Shown(link, format).find("x.y/q") != std::string::npos || !link.simplified.empty());
        True(n + " colours", link.text.find("red") != std::string::npos || link.text.find("red255") != std::string::npos || Shown(link, format).find("ff0000") != std::string::npos || !link.simplified.empty());
        True(n + " plain words lose nothing", FromMdp("Just words.\n", format).simplified.empty());
    }
    constexpr Format f = Format::BBCode;
    True("a picture beside the document", says(FromMdp("![](a/b.png)\n", f), "pictures beside"));
    True("a link beside the document", says(FromMdp("[a](b.md)\n", f), "links to files beside"));
    True("html export has none of our own marks", FromMdp("<!--mdp color=red-->x<!--/mdp-->\n", Format::Html).text.find("data-mdp") == std::string::npos);
    True("not those on the web", FromMdp("![](https://x.y/b.png) [a](mailto:a@b.c) [t](#top)\n", f).simplified.empty());
    for (const auto& [size, forum] : std::vector<std::pair<const char*, const char*>>{{"8", "1"}, {"13", "2"}, {"16", "3"}, {"20", "4"}, {"24", "5"}, {"30", "6"}, {"90", "7"}}) {
        Equal(std::string("forum size of ") + size, FromMdp(std::string("<!--mdp size=") + size + "-->x<!--/mdp-->\n", f).text, std::string("[size=") + forum + "]x[/size]\n");
    }
    True("a changed size is said", says(FromMdp("<!--mdp size=20-->x<!--/mdp-->\n", f), "text sizes") && FromMdp("<!--mdp size=24-->x<!--/mdp-->\n", f).simplified.empty());
}

void Hostile() {
    std::mt19937 random(5);
    const std::vector<std::string> pieces = {"[b]", "[/b]", "[list]", "[*]", "[/list]", "[url=", "[code]", "]", "<b>", "</b>", "<table>", "<td>", "<li>", "<!--", "-->", "&#x", "&amp;",
        "{{", "}}", "[[", "]]", "'''", "==", "{|", "|-", "|", "\n|}", "\n* ", "\n# ", "\n\n", "\nh1. ", "bc.. ", "%{", "!", "\"", "\":", "*", "_", "`", "``", ".. note::", "::\n\n  ", "\n===\n",
        "===  ===\n", "{\\rtf1", "{", "}", "\\b ", "\\u-5?", "\\'", "\\cell", "\\row", "\\bin99 ", "\\pard", "a", " ", "x y", "\xE6\x97\xA5", "\xFF", "<!--mdp color=red-->", "<!--/mdp-->"};
    for (int i = 0; i < 30000; ++i) {
        std::string text;
        for (unsigned n = random() % 40; n > 0; --n) text += pieces[random() % pieces.size()];
        const std::string mdp = ToMdp(text, kFormats[random() % kFormats.size()].first).text;
        FromMdp(random() % 2 ? mdp : text, kFormats[random() % kFormats.size()].first);
    }
    for (const auto& [format, name] : kFormats) {
        for (const std::string& piece : pieces) {
            std::string text;
            while (text.size() < 200'000) text += piece;
            const auto began = std::chrono::steady_clock::now();
            const std::string mdp = ToMdp(text, format).text;
            const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - began).count();
            if (took > 2000) Equal(std::string(name) + " is slow on repeated " + piece, std::to_string(took) + " ms", "under 2000 ms");
        }
    }
}
} // namespace

// Whole documents as people have them. Each stands beside the MDP it must become.
void Imports(const char* folder) {
    const auto read = [](const std::string& path) {
        std::ifstream file(path, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(file)), {});
        std::erase(text, '\r'); // Git may have changed the line endings.
        return text;
    };
    const std::string from = MDPP_IMPORTS;
    for (const auto& [name, format] : {std::pair{"mod-page.bbcode", Format::BBCode}, {"article.html", Format::Html}, {"readme.textile", Format::Textile}, {"article.wiki", Format::MediaWiki},
                                       {"guide.rst", Format::ReStructuredText}, {"notes.rtf", Format::Rtf}}) {
        const std::string source = read(from + name);
        True(std::string(name) + " was read", !source.empty());
        const Converted made = ToMdp(source, format);
        if (folder) std::ofstream(std::string(folder) + "/" + name + ".mdp", std::ios::binary) << made.text;
        for (const std::string& each : made.simplified) if (folder) std::printf("%s: %s\n", name, each.c_str());
        Equal(std::string("the whole of ") + name, made.text, read(from + name + ".mdp"));
    }
}

// The showcase uses every MDP feature. With a folder, writes the results there
// to look at.
void Showcase(const char* folder) {
    std::ifstream file(MDPP_SHOWCASE, std::ios::binary);
    const std::string source((std::istreambuf_iterator<char>(file)), {});
    True("showcase was read", source.size() > 1000);
    for (const auto& [format, name] : kFormats) {
        const Converted there = FromMdp(source, format), back = ToMdp(there.text, format);
        True(std::string(name) + " showcase keeps its text", back.text.find("MDP") != std::string::npos && back.text.size() > 1000);
        if (!folder) continue;
        std::ofstream(std::string(folder) + "/showcase." + name, std::ios::binary) << there.text;
        std::ofstream(std::string(folder) + "/showcase." + name + ".mdp", std::ios::binary) << back.text;
        for (const std::string& each : there.simplified) std::printf("%s: %s\n", name, each.c_str());
    }
}

int main(int count, char** arguments) {
    Showcase(count > 1 ? arguments[1] : nullptr);
    Imports(count > 1 ? arguments[1] : nullptr);
    Html();
    Native();
    BBCode();
    Textile();
    MediaWiki();
    ReStructuredText();
    TextAndRtf();
    RoundTrips();
    RealDocuments();
    NothingLostQuietly();
    std::fflush(stdout);
    Hostile();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
