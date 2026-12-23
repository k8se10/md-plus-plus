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

} // namespace

int main() {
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
    Equal("write css", Write("a{}\n", {"code", "css"}), "/* <!--mdp-type code lang=css--> */\na{}\n");
    Equal("change", Write("# <!--mdp-type config lang=toml-->\na=1\n", {"config", "ini"}), "; <!--mdp-type config lang=ini-->\na=1\n");
    Equal("remove", Write("<!--mdp-type text-->\n\n# Hi\n", {}), "# Hi\n");
    Equal("write into nothing", Write("", {"text", ""}), "<!--mdp-type text-->\n");

    Equal("readable", mdp::ToReadable("; <!--mdp-type config lang=ini-->\n; # Title\n;\n; Text.\n\n[a]\nb=1\n;c=2\n# More\n", "ini"),
          "# Title\n\nText.\n\n```ini\n[a]\nb=1\n;c=2\n```\n\nMore\n");
    Equal("fence is long enough", mdp::ToReadable("x = '```'\n", "python"), "\n````python\nx = '```'\n````\n\n");
    Equal("indented comments stay with their code", mdp::ToReadable("if a:\n    # why\n    b()\n", "python"), "\n```python\nif a:\n    # why\n    b()\n```\n\n");
    Equal("unknown language is all code", mdp::ToReadable("# a\n", "foo"), "\n```foo\n# a\n```\n\n");
    Equal("batch", mdp::ToReadable("@echo off\nrem Hello\nremove\n", "bat"), "\n```bat\n@echo off\n```\n\nHello\n\n```bat\nremove\n```\n\n");

    const auto html = convert::ConvertMdp("; <!--mdp-type config lang=ini-->\n; <!--mdp color=red-->Red<!--/mdp-->\na=<!--mdp color=red-->1\n", {"x", convert::StyleMode::AsHtml});
    Equal("styles work in comments only", html.markdown, "<span style=\"color:red;\">Red</span>\n\n```ini\na=<!--mdp color=red-->1\n```\n\n");

    std::mt19937 random(7);
    const std::string parts[] = {"<!--mdp-type ", "-->", "lang=", "ini", "; ", "#", "\n", "\r", "\r\n", "```", "REM", " ", "\"", "\xEF\xBB\xBF", "//", "=", std::string(1, '\0')};
    for (int i = 0; i < 50000; ++i) {
        std::string text;
        for (unsigned n = random() % 14; n-- > 0;) text += parts[random() % std::size(parts)];
        for (const char* language : {"ini", "css", "bat", "html", "nothing"}) mdp::ToReadable(text, language);
        const mdp::DocumentType wanted{"config", "ini"};
        if (Read(Write(text, wanted)) != "config/ini") Equal("written lines are read back", text, "");
        if (failures > 3) break;
    }
    std::puts(failures ? "" : "All passed");
    return failures ? 1 : 0;
}
