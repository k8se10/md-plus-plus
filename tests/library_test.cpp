// The MDP library: its HTML must be safe whatever goes in, and its C interface sound.
#include <cstdio>
#include <iostream>
#include <map>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../src/library/mdp.h"
#include "../src/library/safe_html.h"

extern "C" int UseFromC(void); // library_test.c

namespace {

int failures = 0;

void Check(bool ok, const std::string& name, const std::string& detail = {}) {
    if (ok) return;
    ++failures;
    std::cout << "FAIL " << name << "\n" << detail << "\n";
}

std::string Html(const std::string& text, const char* base = nullptr, unsigned options = 0, const char* prefix = nullptr) {
    mdp_document* document = mdp_open(text.data(), text.size());
    size_t size = 0;
    const char* html = mdp_html(document, base, prefix, options, &size);
    std::string out(html, size);
    mdp_close(document);
    return out;
}

// Reads the output as strictly as it is meant to be written. Empty: nothing is wrong.
std::string Unsafe(const std::string& html) {
    static const std::set<std::string> kTags = {"a", "abbr", "b", "blockquote", "br", "caption", "cite", "code", "col", "colgroup", "dd", "del", "details", "dfn", "div", "dl", "dt", "em",
        "figcaption", "figure", "h1", "h2", "h3", "h4", "h5", "h6", "hr", "i", "img", "ins", "kbd", "li", "mark", "ol", "p", "picture", "pre", "q", "rp", "rt", "ruby", "s", "samp", "section",
        "small", "source", "span", "strike", "strong", "sub", "summary", "sup", "table", "tbody", "td", "tfoot", "th", "thead", "time", "tr", "tt", "ul", "var"};
    static const std::set<std::string> kVoid = {"br", "col", "hr", "img", "input", "source"};
    static const std::set<std::string> kNames = {"align", "alt", "colspan", "rowspan", "dir", "height", "width", "lang", "open", "start", "title", "valign", "datetime", "reversed", "media", "aria-label",
        "aria-hidden", "data-footnote-ref", "data-footnote-backref", "data-footnotes", "style", "id", "class", "href", "src", "srcset", "rel", "download", "referrerpolicy"};
    std::vector<std::string> open;
    for (std::size_t i = 0; i < html.size();) {
        if (html[i] == '\0') return "a zero byte";
        if (html[i] == '>') return "a bare >";
        if (html[i] != '<') {
            ++i;
            continue;
        }
        const bool ending = html.compare(i, 2, "</") == 0;
        i += ending ? 2 : 1;
        std::string tag;
        while (i < html.size() && (islower(static_cast<unsigned char>(html[i])) || isdigit(static_cast<unsigned char>(html[i])))) tag += html[i++];
        if (ending) {
            if (open.empty() || open.back() != tag || html[i] != '>') return "a wrong end of " + tag;
            open.pop_back();
            ++i;
            continue;
        }
        if (tag == "input") {
            if (html.compare(i, 25, " type=\"checkbox\" disabled") != 0 && html.compare(i, 25, " type=\"checkbox\" disabled>", 25) != 0) return "an input";
            i = html.find('>', i) + 1;
            continue;
        }
        if (!kTags.contains(tag)) return "the element " + tag;
        while (i < html.size() && html[i] == ' ') {
            std::string name, value;
            for (++i; i < html.size() && (isalpha(static_cast<unsigned char>(html[i])) || html[i] == '-'); ++i) name += html[i];
            if (html.compare(i, 2, "=\"") != 0) return "an attribute without quotes";
            for (i += 2; i < html.size() && html[i] != '"'; ++i) value += html[i];
            ++i;
            if (!kNames.contains(name)) return "the attribute " + name;
            if (value.find_first_of("<>") != std::string::npos) return "a sign in an attribute";
            const bool packed = value.starts_with("data:application/octet-stream;base64,") || (tag == "img" || tag == "source" ? value.starts_with("data:image/") : false);
            if (name == "href" || name == "src" || name == "srcset") {
                if (value.find_first_of(" \t\r\n") != std::string::npos) return "a space in an address";
                const std::size_t colon = value.find(':');
                if (colon != std::string::npos && colon < value.find_first_of("/?#") && !packed && !value.starts_with("https:") && !value.starts_with("http:") && !(name == "href" && value.starts_with("mailto:"))) return "the address " + value;
            }
            if (name == "style" && (value.find("url") != std::string::npos || value.find("position") != std::string::npos || value.find('\\') != std::string::npos)) return "the style " + value;
        }
        if (html[i] != '>') return "an unfinished " + tag;
        ++i;
        if (!kVoid.contains(tag)) open.push_back(tag);
    }
    return open.empty() ? "" : "an open " + open.back();
}

void Safe(const std::string& text) {
    for (const char* base : {static_cast<const char*>(nullptr), "https://example.com/a/b.mdp", "file:///c:/x", "javascript:x()//"}) {
        const std::string html = Html(text, base, MDP_WEB_PICTURES), wrong = Unsafe(html);
        if (!wrong.empty()) return Check(false, "safe: " + wrong, text.substr(0, 2000) + "\n---\n" + html.substr(0, 2000));
    }
}

const std::vector<std::string> kAttacks = {
    "<script>x()</script>", "<img src=x onerror=x()>", "<svg onload=x()><script>x()</script></svg>", "<a href='javascript:x()'>x</a>", "[x](javascript:x())",
    "[x](data:text/html,<script>x()</script>)", "<iframe srcdoc='<script>x()</script>'></iframe>", "<details open ontoggle=x()>x</details>",
    "<math><mtext><table><mglyph><style><img src=x onerror=x()></style></table></mtext></math>", "<form action=https://example.com><button formaction=javascript:x()>x</button></form>",
    "<div style='position:fixed;inset:0;background:url(https://example.com/x)'>x</div>", "<div style='color:red;color:expression(x())'>x</div>", "<div style='color:\\75rl(x)'>x</div>",
    "<base href='https://example.com/'>", "<meta http-equiv=refresh content='0;url=https://example.com'>", "<link rel=stylesheet href=https://example.com/x.css>",
    "<!--mdp color=\"red;position:fixed\"-->x<!--/mdp-->", "<a href='&#106;avascript:x()'>x</a>", "<a href='java\tscript:x()'>x</a>", "<a href=' \x01javascript:x()'>x</a>",
    "<a title='\"><script>x()</script>'>x</a>", "<p title=\"a&quot; onclick=&quot;x()\">x</p>", "<b><script/x>x()</script></b>", "<scr<script>ipt>x()</script>", "<<img src=x onerror=x()>",
    "<p id='\" onclick=x() \"'>x</p>", "# \" onclick=x()\n", "<noscript><p title=\"</noscript><img src=x onerror=x()>\">", "<textarea></textarea><img src=x onerror=x()>", "<title><img title=\"</title><img src=x onerror=x()>\">",
    "<!--><img src=x onerror=x()>-->", "<!--x--!><img src=x onerror=x()>-->", "<![CDATA[<img src=x onerror=x()>]]>", "<?x <img src=x onerror=x()>?>", "<plaintext><img src=x>", "<xmp><p title='</xmp><img src=x onerror=x()>'>",
    "<template><img src=x onerror=x()></template>", "<img srcset='javascript:x()'>", "<source srcset='javascript:x()'>", "<img src='data:text/html,x'>", "<img src='data:image/svg+xml,<svg onload=x()>'>",
    "<a href='mdp-asset/../x'>x</a>", "<a href='mdp-asset/%00'>x</a>", "<pre class=language-x\"y>\n\n<code class='language-a\" onclick=x()'>x</code></pre>", "<input type=text><input type=checkbox onclick=x() checked>",
    "```mdp-svg\n<svg onload=\"x()\"><script>x()</script></svg>\n```", "```mdp-bbcode\n[url=javascript:x()]a[/url][img]javascript:x()[/img][color=red;position:fixed]b[/color]\n```",
    "```mdp-textile\n\"a\":javascript:x() <script>x()</script> %{position:fixed}x%\n```", "```mdp-wiki\n[javascript:x() a] <span onclick=x()>b</span>\n```", "```mdp-rst\n`a <javascript:x()>`_\n\n.. image:: javascript:x()\n```",
    "```mdp-xml\n<a href='javascript:x()'><script>x()</script>&lt;img src=x onerror=x()&gt;</a>\n```", "<!--mdp font=\"a(url)\"-->x<!--/mdp-->", "<b style='font-family:url(https://example.com)'>x</b>",
    "<!--mdp-type webpage language=html-->\n<script>x()</script>", "<math><annotation-xml encoding=text/html><script>x()</script>", "<a href='//evil'>x</a>", "<a href='http:javascript:x()'>x</a>", "<b own=1 class=x ' own'=1>x</b>"};

void Addresses() {
    const auto resolved = [](const char* address, const char* expected, const char* base = "https://e.com/a/b.md?q#f") {
        const std::string got = mdpp::library::ResolveUrl(address, base);
        Check(got == expected, std::string("address ") + address, got + " instead of " + expected);
    };
    resolved("c.md", "https://e.com/a/c.md");
    resolved("../c.md?x#y", "https://e.com/c.md?x#y");
    resolved("../../../c", "https://e.com/c");
    resolved("./", "https://e.com/a/");
    resolved("/c", "https://e.com/c");
    resolved("//o.org", "https://o.org/");
    resolved("?z", "https://e.com/a/b.md?z");
    resolved("#z", "https://e.com/a/b.md?q#z");
    resolved("HTTP://O.org/A", "http://o.org/A");
    resolved("https:\\\\o.org\\x", "https://o.org/x");
    resolved("\\\\o.org/x", "https://o.org/x");
    resolved("///o.org/x", "https://o.org/x");
    resolved("a b\"c", "https://e.com/a/a%20b%22c");
    resolved("c.md", "c.md", "");
    resolved("../c.md", "../c.md", "");
    resolved("a:b/c", "a:b/c", "");
    resolved("a b:c", "./a%20b:c", "");
}

void Pictures() {
    mdp_document* document = mdp_open("![a](https://o.org/x.png) ![b](y.png)", 37);
    size_t size = 0;
    std::string html = mdp_html(document, "https://e.com/", nullptr, 0, &size);
    Check(html.find("o.org") == std::string::npos && html.find("https://e.com/y.png") != std::string::npos && mdp_has_web_pictures(document) == 1, "pictures wait", html);
    html = mdp_html(document, "https://e.com/", nullptr, MDP_WEB_PICTURES, &size);
    Check(html.find("https://o.org/x.png") != std::string::npos && size == html.size() && mdp_has_web_pictures(document) == 1, "and load when asked", html);
    mdp_close(document);
    for (const char* sly : {"//o.org/x", "https:o.org/x", "https:/o.org/x", "\\\\o.org/x", "https://e.com@o.org/x", "https://e.com:81/x", "http://e.com/x", " ht\ntps://o.org/x"}) {
        const std::string shown = Html("<img src='" + std::string(sly) + "'>", "https://e.com/");
        Check(shown.find("src=") == std::string::npos, std::string("sly picture ") + sly, shown);
    }
}

void Files() {
    const std::string text = "<!--mdp-type webpage mdp=1-->\n\n[a](mdp:a.html) ![p](mdp:p.png) ![a](mdp:a.html) <!--mdp color=red-->r<!--/mdp-->\n\n<!--mdp-data 1\n"
        "file path=\"a.html\" size=5 sha256=2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824 encoding=base64\naGVsbG8=\nend\n"
        "file path=\"p.png\" size=5 sha256=2cf24dba5fb0a30e26e83b2ac5b9e29e1b161e5c1fa7425e73043362938b9824 encoding=base64\naGVsbG8=\nend\n-->\n";
    mdp_document* document = mdp_open(text.data(), text.size());
    size_t size = 0;
    Check(mdp_version(document) == 1 && std::string(mdp_type(document)) == "webpage" && std::string(mdp_language(document)).empty(), "what it says about itself");
    Check(mdp_asset_count(document) == 2 && std::string(mdp_asset_path(document, 0)) == "a.html" && std::string(mdp_asset_bytes(document, 0, &size)) == "hello" && size == 5, "packed files");
    const std::string inside = mdp_html(document, nullptr, nullptr, 0, nullptr);
    Check(inside.find("href=\"data:application/octet-stream;base64,aGVsbG8=\" download=\"a.html\"") != std::string::npos && inside.find("src=\"data:image/png;base64,aGVsbG8=\"") != std::string::npos &&
              inside.find("data:text") == std::string::npos, "files inside the HTML", inside);
    const std::string linked = mdp_html(document, nullptr, "/files?x&y=", 0, nullptr);
    Check(linked.find("href=\"/files?x&amp;y=a.html\"") != std::string::npos && linked.find("src=\"/files?x&amp;y=p.png\"") != std::string::npos, "files beside it", linked);
    Check(std::string(mdp_unsafe_html(document, nullptr)).find("mdp-asset/a.html") != std::string::npos, "uncleaned HTML");
    const std::string markdown = mdp_markdown(document, "f", &size);
    Check(markdown.find("(f/a.html)") != std::string::npos && size == markdown.size(), "Markdown", markdown);
    Check(mdp_note_count(document) == 1 && mdp_note_kind(document, 0) == MDP_NOTE_SIMPLIFIED && *mdp_note(document, 0), "notes");
    Check(!mdp_asset_path(document, 2) && !mdp_asset_path(document, -1) && !mdp_asset_bytes(document, 9, &size) && size == 0 && !mdp_note(document, 5) && mdp_note_kind(document, -1) == 0, "out of range");
    mdp_close(document);
    document = mdp_open(nullptr, 0);
    Check(document && mdp_html(document, nullptr, nullptr, 0, &size) && size == 0, "an empty document");
    mdp_close(document);
    mdp_close(nullptr);
    Check(!mdp_html(nullptr, nullptr, nullptr, 0, &size) && !mdp_markdown(nullptr, nullptr, nullptr) && mdp_asset_count(nullptr) == 0 && mdp_note_count(nullptr) == 0 && !mdp_uses_full_html(nullptr), "no document");
    Check(mdp_format_version() >= 1, "format version");
}

void Random() {
    std::vector<std::string> pieces = kAttacks;
    for (const char* each : {"<", ">", "\"", "'", "=", "&", "/", "<!--", "-->", "<p ", "<a href=", "</p>", " onclick=", "style='", "\n", "\n\n", "```\n", "> ", "- ", "| a |\n|-|\n", "&#x3c;", "&lt;", "\xff", "\xc3", "[a](", ")", "[!NOTE]", "**", "<pre>", "<table><td>", "mdp:"}) pieces.push_back(each);
    pieces.emplace_back(1, '\0');
    std::mt19937 random(7);
    for (int i = 0; i < 6000 && failures < 5; ++i) {
        std::string text;
        for (int count = static_cast<int>(random() % 7) + 1; count > 0; --count) {
            std::string piece = pieces[random() % pieces.size()];
            if (random() % 2) piece = piece.substr(random() % piece.size());
            if (random() % 3 == 0) piece.resize(random() % (piece.size() + 1));
            text += piece;
        }
        Safe(text);
    }
}

void Threads() {
    const std::string text = "# T\n\n> [!NOTE]\n> a\n\n- [x] b[^1]\n\n```mdp-bbcode\n[b]c[/b]\n```\n\n[^1]: d\n", expected = Html(text);
    std::vector<int> wrong(8);
    std::vector<std::thread> threads;
    for (int& each : wrong) threads.emplace_back([&] { for (int i = 0; i < 300; ++i) each += Html(text) != expected; });
    for (std::thread& each : threads) each.join();
    for (const int each : wrong) Check(each == 0, "the same from every thread");
}

} // namespace

int main() {
    for (const std::string& each : kAttacks) Safe(each);
    std::string all;
    for (const std::string& each : kAttacks) all += each + "\n\n";
    Safe(all);
    Safe(std::string(100000, '<') + std::string(100000, '>'));
    std::string deep;
    for (int i = 0; i < 100000; ++i) deep += "<div>";
    Safe(deep);
    Addresses();
    Pictures();
    Files();
    Random();
    Threads();
    Check(UseFromC() == 0, "use from C");
    std::cout << (failures ? std::to_string(failures) + " failure(s)" : "All passed") << "\n";
    return failures ? 1 : 0;
}
