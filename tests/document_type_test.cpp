// Tests for the type line, and for files in other languages read as MDP.
#include <cstdio>
#include <random>
#include <string>

#include "../src/convert/mdp_to_markdown.h"
#include "../src/mdp/document_type.h"

using namespace mdpp;

namespace {

int failures = 0;

void Equal(const char* name, const std::string& actual, const std::string& expected) {
    if (actual == expected) return;
    ++failures;
    std::printf("FAIL %s\n--- expected\n%s\n--- actual\n%s\n", name, expected.c_str(), actual.c_str());
}

std::string Read(std::string_view text) {
    const auto type = mdp::ReadDocumentType(text);
    return type.type + "/" + type.language;
}

std::string Write(std::string text, const mdp::DocumentType& type, std::string_view eol = "\n") {
    const auto edit = mdp::WriteDocumentType(text, type, eol);
    return text.replace(edit.begin, edit.end - edit.begin, edit.text);
}

std::string State(std::string text, std::string_view eol = "\n") {
    if (const auto edit = mdp::StateVersion(text, eol)) text.replace(edit->begin, edit->end - edit->begin, edit->text);
    return text;
}

} // namespace

int main() {
    Equal("version", std::to_string(mdp::ReadDocumentType("<!--mdp-type webpage mdp=3-->\n").version), "3");
    Equal("version without a type", Read("<!--mdp-type mdp=1-->\n") + std::to_string(mdp::ReadDocumentType("<!--mdp-type mdp=1-->\n").version), "/1");
    for (const char* bad : {"0", "-1", "1x", "", "99999999999"}) Equal("not a version", std::to_string(mdp::ReadDocumentType(std::string("<!--mdp-type text mdp=") + bad + "-->\n").version), "0");
    Equal("stated", State("# Hi\n"), "<!--mdp-type mdp=1-->\n\n# Hi\n");
    Equal("stated in nothing", State(""), "<!--mdp-type mdp=1-->\n");
    Equal("stated beside a type", State("<!--mdp-type webpage new=\"a b\" -->\n"), "<!--mdp-type webpage new=\"a b\" mdp=1 -->\n");
    Equal("stated in a comment", State("; <!--mdp-type config lang=ini-->\r\n[a]\r\n", "\r\n"), "; <!--mdp-type config lang=ini mdp=1-->\r\n[a]\r\n");
    Equal("stated despite an open quote", State("<!--mdp-type text a=\"b-->\n"), "<!--mdp-type text mdp=1 a=\"b-->\n");
    for (const char* kept : {"<!--mdp-type text mdp=9-->\n", "<!--mdp-type text mdp=new-->\n", "<!--mdp-type mdp=1-->\n"}) Equal("a version is left alone", State(kept), kept);
    Equal("a new type keeps the rest", Write("<!--mdp-type text mdp=2 new=x-->\n", {"webpage", "", 2}), "<!--mdp-type webpage mdp=2 new=\"x\"-->\n");
    Equal("no type keeps the version", Write("<!--mdp-type text mdp=1-->\n\n# Hi\n", {"", "", 1}), "<!--mdp-type mdp=1-->\n\n# Hi\n");
    Equal("the line is not in the text", convert::ConvertMdp("<!--mdp-type text mdp=1-->\n\n# Hi\n", {}).markdown, "# Hi\n");
    const auto future = convert::ConvertMdp("<!--mdp-type mdp=9-->\n\n# Hi\n", {});
    Equal("newer ones are read with a warning", future.markdown + std::to_string(future.warnings.size()), "# Hi\n1");
    Equal("this one has none", std::to_string(convert::ConvertMdp("<!--mdp-type mdp=1-->\n\n# Hi\n", {}).warnings.size()), "0");
    Equal("plain", Read("<!--mdp-type webpage-->\n\n# Hi\n"), "webpage/");
    Equal("ini", Read("; <!--mdp-type config lang=ini-->\r\n[a]\r\n"), "config/ini");
    Equal("after #!", Read("#!/usr/bin/env python3\n# <!--mdp-type Script lang=Python-->\n"), "script/python");
    Equal("css", Read("/* <!--mdp-type code lang=css--> */\na{}\n"), "code/css");
    Equal("mark at the front", Read("\xEF\xBB\xBF; <!--mdp-type config lang=ini-->"), "config/ini");
    Equal("mdp is no other language", Read("<!--mdp-type text lang=mdp-->\n"), "text/");
    Equal("none", Read("# Hi\n<!--mdp-type config-->\n"), "/");
    Equal("an example is not it", Read("```\n; <!--mdp-type config lang=ini-->\n```\n"), "/");
    Equal("nor a sentence", Read("Write <!--mdp-type config--> first.\n"), "/");
    Equal("nor a broken one", Read("<!--mdp-type con<fig-->\n"), "/");
    Equal("nor an open one", Read("<!--mdp-type config\n-->\n"), "/");

    Equal("write", Write("# Hi\n", {"text", ""}), "<!--mdp-type text-->\n\n# Hi\n");
    Equal("write ini", Write("[a]\r\n", {"config", "ini"}, "\r\n"), "; <!--mdp-type config lang=ini-->\r\n[a]\r\n");
    Equal("write after #!", Write("#!/bin/sh\nls\n", {"script", "sh"}), "#!/bin/sh\n# <!--mdp-type script lang=sh-->\nls\n");
    Equal("stated after a last line without an ending", State("#!/bin/sh"), "#!/bin/sh\n<!--mdp-type mdp=1-->\n");
    Equal("stated where it is looked for", std::to_string(mdp::ReadDocumentType(State("#!a\n#!b\n#!c\n#!d\n#!e\nx\n")).version), "1");
    Equal("write css", Write("a{}\n", {"code", "css"}), "/* <!--mdp-type code lang=css--> */\na{}\n");
    Equal("write xml", Write("<?xml version=\"1.0\"?>\n<a/>\n", {"data", "xml"}), "<?xml version=\"1.0\"?>\n<!--mdp-type data lang=xml-->\n<a/>\n");
    Equal("xml", Read("<?xml version=\"1.0\"?>\n<!--mdp-type data lang=xml-->\n<a/>\n"), "data/xml");
    Equal("change", Write("# <!--mdp-type config lang=toml-->\na=1\n", {"config", "ini"}), "; <!--mdp-type config lang=ini-->\na=1\n");
    Equal("remove", Write("<!--mdp-type text-->\n\n# Hi\n", {}), "# Hi\n");
    Equal("write into nothing", Write("", {"text", ""}), "<!--mdp-type text-->\n");

    Equal("readable", mdp::ToReadable("; <!--mdp-type config lang=ini-->\n; # Title\n;\n; Text.\n\n[a]\nb=1\n;c=2\n# More\n", "ini"),
          "# Title\n\nText.\n\n```ini\n[a]\nb=1\n;c=2\n```\n\nMore\n");
    Equal("readable xml", mdp::ToReadable("<!--mdp-type data lang=xml-->\n<!-- # Title -->\n<a/>\n", "xml"), "\n# Title \n\n\n```xml\n<a/>\n```\n\n");
    Equal("fence is long enough", mdp::ToReadable("x = '```'\n", "python"), "\n````python\nx = '```'\n````\n\n");
    Equal("indented comments stay with their code", mdp::ToReadable("if a:\n    # why\n    b()\n", "python"), "\n```python\nif a:\n    # why\n    b()\n```\n\n");
    Equal("unknown language is all code", mdp::ToReadable("# a\n", "foo"), "\n```foo\n# a\n```\n\n");
    Equal("batch", mdp::ToReadable("@echo off\nrem Hello\nremove\n", "bat"), "\n```bat\n@echo off\n```\n\nHello\n\n```bat\nremove\n```\n\n");

    const auto html = convert::ConvertMdp("; <!--mdp-type config lang=ini-->\n; <!--mdp color=red-->Red<!--/mdp-->\na=<!--mdp color=red-->1\n", {"x", convert::StyleMode::AsHtml});
    Equal("styles work in comments only", html.markdown, "<span data-mdp style=\"color:red;\">Red</span >\n\n```ini\na=<!--mdp color=red-->1\n```\n\n");

    std::mt19937 random(7);
    const std::string parts[] = {"<!--mdp-type ", "-->", "lang=", "ini", "; ", "#", "\n", "\r", "\r\n", "```", "REM", " ", "\"", "\xEF\xBB\xBF", "//", "=", "mdp=", "text", "#!x", "<?xml", std::string(1, '\0')};
    for (int i = 0; i < 50000; ++i) {
        std::string text;
        for (unsigned n = random() % 14; n-- > 0;) text += parts[random() % std::size(parts)];
        for (const char* language : {"ini", "css", "bat", "html", "nothing"}) mdp::ToReadable(text, language);
        const mdp::DocumentType wanted{"config", "ini"};
        if (Read(Write(text, wanted)) != "config/ini") Equal("written lines are read back", text, "");
        const std::string once = State(text);
        if (State(once) != once) Equal("stated once", text, "");
        if (once != text && mdp::ReadDocumentType(once).version != 1) Equal("a stated version is read back", text, "");
        if (failures > 3) break;
    }
    std::puts(failures ? "" : "All passed");
    return failures ? 1 : 0;
}
