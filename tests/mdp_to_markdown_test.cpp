// Tests for the MDP to Markdown converter and the data block reader.
#include <cstdio>
#include <fstream>
#include <iterator>
#include <random>
#include <string>
#include <vector>

#include "../src/convert/mdp_to_markdown.h"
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
    Equal("html inline", html("a <!--mdp color=#f00 size=20-->b<!--/mdp-->"), "a <span style=\"color:#f00;font-size:20px;\">b</span>");
    Equal("html block", html("<!--mdp color=red-->\nb\n<!--/mdp-->\n"), "\n<div style=\"color:red;\">\n\nb\n\n</div>\n\n");
    Equal("html rejects injection", html("<!--mdp color=\"red;background:url(//x)\" font=\"a'b\" size=9999-->b<!--/mdp-->"), "b");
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
        "<!--mdp color=red-->", "<!--/mdp-->", "<!--mdp", "-->", "`", "```", "```mdp-svg name=a\n<svg/>\n```\n", "\n", "\r", "\r\n",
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

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    Equal("sha256 empty", mdpp::mdp::Sha256Hex(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    Equal("sha256 abc", mdpp::mdp::Sha256Hex("abc"), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    Styles();
    HtmlStyles();
    Drawings();
    Attachments();
    WriteBlock();
    SpecAndFuzz(argv[1]);
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
