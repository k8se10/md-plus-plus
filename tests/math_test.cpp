// Formulas in Markdown: what is one, and that nothing in them is read as Markdown.
#include <cstdio>
#include <random>
#include <string>

#include "../src/markdown/gfm.h"
#include "../src/markdown/math.h"

using namespace mdpp::markdown;

namespace {
int failures = 0;

void Equal(const char* name, const std::string& got, const std::string& expected) {
    if (got == expected) return;
    ++failures;
    std::printf("FAIL %s\n  got      %s\n  expected %s\n", name, got.c_str(), expected.c_str());
}

std::string In(std::string_view text) { // Each formula in brackets, twice if it is on its own.
    std::string all;
    for (const Formula& each : FindFormulas(text, MapCode(text))) all += (each.display ? "[[" : "[") + each.tex + (each.display ? "]]" : "]");
    return all;
}

std::string Html(std::string_view text) {
    std::string html = RenderUnsafeHtml(text);
    while (html.ends_with('\n')) html.pop_back();
    return html;
}
} // namespace

int main() {
    Equal("one", In("a $x^2$ b"), "[x^2]");
    Equal("on its own", In("$$\nx\n= y\n$$"), "[[x\n= y]]");
    Equal("two", In("$a$, $b$."), "[a][b]");
    Equal("money", In("$5 and $6, US$5 to US$6, ($5 or $6)\n5$ and 6$"), "");
    Equal("variables", In("$HOME/bin:$PATH"), "");
    Equal("escaped", In("\\$x$ and $y$"), "[y]");
    Equal("an escaped dollar inside", In("$5\\$ x$"), "[5\\$ x]");
    Equal("in code", In("`$x$` and\n\n```\n$x$\n```"), "");
    Equal("with code marks", In("$`a_b`$ x"), "[a_b]");
    Equal("in tags", In("<a title=\"$x$\">$y$</a> <!-- $z$ --> <script>$a$</script><pre>$b$</pre>"), "[y]");
    Equal("in addresses", In("[a](http://b/$c$) http://b/$c$ $d$"), "[d]");
    Equal("over a blank line", In("$$a\n\nb$$"), "");
    Equal("over lines", In("$a\nb$"), "");
    Equal("nothing inside", In("$$$$ $ $ $$ $$"), "");
    Equal("in a quote", In("> $$\n> a\n> b\n> $$"), "[[a\nb]]");
    Equal("written for HTML", In("$a &lt; b &amp; c$"), "[a < b & c]");
    Equal("a comment inside", In("$a <!--mdp color=red-->b<!--/mdp--> c$"), "");

    Equal("no emphasis", Html("$a_b + c_d$ and _e_"), "<p><span data-math=\"inline\">$a_b + c_d$</span> and <em>e</em></p>");
    Equal("backslashes stay", Html("$$a \\\\ \\{b\\}$$"), "<p><span data-math=\"display\">$$a \\\\ \\{b\\}$$</span></p>");
    Equal("letters are escaped", Html("$a < b & \"c\"$"), "<p><span data-math=\"inline\">$a &lt; b &amp; &quot;c&quot;$</span></p>");
    Equal("in a table", Html("|a|\n|-|\n|$x|y$|"), "<table>\n<thead>\n<tr>\n<th>a</th>\n</tr>\n</thead>\n<tbody>\n<tr>\n<td><span data-math=\"inline\">$x|y$</span></td>\n</tr>\n</tbody>\n</table>");
    Equal("a line that would be a list", Html("$$\n- a\n+ b\n$$"), "<p><span data-math=\"display\">$$- a\n+ b$$</span></p>");
    Equal("words for a picture", Html("![$x$](a.png)"), "<p><img src=\"a.png\" alt=\"$x$\" /></p>");
    Equal("bold around", Html("**$x$**"), "<p><strong><span data-math=\"inline\">$x$</span></strong></p>");
    Equal("a link's name", Html("[$x$]\n\n[$x$]: http://a"), "<p><a href=\"http://a\"><span data-math=\"inline\">$x$</span></a></p>");
    Equal("our own letters", Html("\xEE\x80\x80" "0\xEE\x80\x81 $x$"), "<p>\xEE\x80\x80" "0\xEE\x80\x81 $x$</p>");
    Equal("no dollars", Html("a"), "<p>a</p>");

    std::mt19937 random(11);
    for (int i = 0; i < 100000; ++i) {
        std::string text;
        for (int n = random() % 25; n > 0; --n) text += "$$$ab1 \n`\\<>/!-[](]&_\xC3>"[random() % 25];
        std::size_t before = 0;
        for (const Formula& each : FindFormulas(text, MapCode(text))) {
            if (each.range.begin < before || each.range.end > text.size() || text[each.range.begin] != '$' || text[each.range.end - 1] != '$') Equal("random", text, "a formula between dollars");
            before = each.range.end;
        }
        if (RenderUnsafeHtml(text).find("\xEE\x80") != std::string::npos) Equal("random", text, "no stand-in left");
    }
    std::string many;
    for (int i = 0; i < 100000; ++i) many += "$a" + std::to_string(i) + "$ ";
    if (Html(many).size() < many.size()) Equal("many", "fewer", "all");
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
