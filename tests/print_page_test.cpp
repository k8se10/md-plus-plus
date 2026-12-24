// The paper version of a document: complete, light, and unable to call out.
#include <cstdio>
#include <string>

#include "../src/convert/print_page.h"

using namespace mdpp::convert;

namespace {
int failures = 0;
void Check(const char* what, bool good) {
    if (!good) std::printf("FAIL %s\n", what), ++failures;
}
bool Has(const PrintPage& page, std::string_view text) { return page.html.find(text) != std::string::npos; }
} // namespace

int main() {
    const auto mdp = [](std::string_view text) { return PageForPrinting(text, PrintKind::Mdp, "a <b> & \"c\"", "https://doc.mdpp.invalid/", ".x{}"); };
    PrintPage page = mdp("# Hi\n\nSome **bold** text.\n");
    Check("a rendered page", Has(page, "<strong>bold</strong>") && Has(page, "Hi</h1>") && page.html.starts_with("<!doctype html>"));
    Check("the name is only text", Has(page, "<title>a &lt;b> &amp; &quot;c&quot;</title>"));
    Check("in the usual looks, and light", Has(page, ".x{}") && Has(page, "color-scheme: light only") && Has(page, "<base href=\"https://doc.mdpp.invalid/\">"));

    page = mdp("<style>p { color: red }</style>\n\n<LINK rel=preconnect href=https://evil.example>\n\n<p>Styled</p>\n");
    Check("full HTML keeps its styles", Has(page, "color: red") && Has(page, "Styled"));
    Check("but no link element", !Has(page, "<LINK") && !Has(page, "<link"));

    page = PageForPrinting("if (a < b && c)\n\tgo();\n", PrintKind::PlainText, "x.c", "", "");
    Check("text is exactly the text", Has(page, "<pre class=\"plain\">\nif (a &lt; b &amp;&amp; c)\n\tgo();\n</pre>") && !Has(page, "<base"));
    page = PageForPrinting("a<b c", PrintKind::PlainText, "x", "", "", {{2, "color:#cf222e"}, {1, ""}, {99, "font-weight:bold"}});
    Check("in the editor's colours", Has(page, "\n<span style=\"color:#cf222e\">a&lt;</span>b<span style=\"font-weight:bold\"> c</span></pre>"));
    page = PageForPrinting("abc", PrintKind::PlainText, "x", "", "", {{1, ""}});
    Check("nothing is left out", Has(page, "\nabc</pre>"));
    page = PageForPrinting("</pre><script>1</script>", PrintKind::PlainText, "x", "", "");
    Check("text cannot leave its place", !Has(page, "<script") && !Has(page, "</pre><s"));
    page = PageForPrinting("\nfirst line is empty", PrintKind::PlainText, "x", "", "");
    Check("an empty first line stays", Has(page, "\n\nfirst line"));

    page = PageForPrinting("<!DOCTYPE html>\n<HTML lang=en><Head lang=en><title>Own</title></head><body>x</body></html>", PrintKind::Html, "file", "https://doc.mdpp.invalid/", ".x{}");
    Check("a web page stays as it is", page.html.starts_with("<!DOCTYPE html>") && Has(page, "<Head lang=en><base href") && !Has(page, ".x{}") && !Has(page, "<title>file"));
    page = PageForPrinting("<header>x</header>", PrintKind::Html, "file", "", "");
    Check("a header is no head", page.html.starts_with("<meta charset") && Has(page, "</style><header>"));
    for (const char* text : {"", "<", "<head", "<!doctype", "<link", "\xff\xfe", "<!--mdp-type", "=\"mdp-asset/"}) {
        for (const PrintKind kind : {PrintKind::Mdp, PrintKind::Html, PrintKind::PlainText}) Check("odd input gives a page", !PageForPrinting(text, kind, text, "", "").html.empty() || !*text);
    }
    if (!failures) std::puts("All passed");
    return failures != 0;
}
