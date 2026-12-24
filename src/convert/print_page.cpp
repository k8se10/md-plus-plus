#include "print_page.h"

#include <algorithm>
#include <cctype>
#include <memory>

#include "../library/mdp.h"

namespace mdpp::convert {
namespace {

// Dark mode ends at the paper. A page break never comes right after a heading or
// inside a row, and what scrolls or is folded on the screen is there in full.
constexpr std::string_view kPaper = R"(
:root { color-scheme: light only; }
@page { margin: 16mm; }
main { max-width: none; margin: 0; padding: 0; }
.document { font-size: 11pt; }
.document pre { white-space: pre-wrap; overflow-wrap: anywhere; overflow: visible; }
.document table { display: table; width: auto; max-width: 100%; overflow: visible; }
.document thead { display: table-header-group; }
.document :is(h1, h2, h3, h4, h5, h6) { break-after: avoid; }
.document :is(tr, img, svg, figure, .alert) { break-inside: avoid; }
.document :is(p, li) { orphans: 3; widows: 3; }
details::details-content { content-visibility: visible; display: block; block-size: auto; }
.plain { margin: 0; font: 9.5pt/1.4 Consolas, monospace; white-space: pre-wrap; overflow-wrap: anywhere; tab-size: 4; }
)";

// For web pages too. A footer of our own, as the browser's would name an address that
// is nobody's business. On the screen there is only the preview, and nothing around it.
constexpr std::string_view kSheet = "<style>@page { @bottom-center { content: counter(page) \" / \" counter(pages); font: 8pt sans-serif; color: #666; } }"
                                    "@media screen { html { background: #333 !important; overflow: hidden !important; } body { visibility: hidden !important; } }</style>";

std::string Escaped(std::string_view text) {
    std::string out;
    out.reserve(text.size() + text.size() / 16);
    for (const char c : text) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '"') out += "&quot;";
        else if (c != '\0') out += c;
    }
    return out;
}

std::size_t FindTag(std::string_view html, std::string_view tag, std::size_t from = 0) { // "<head", in any case.
    const auto same = [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == b; };
    for (std::size_t at = from;; ++at) {
        const auto found = std::search(html.begin() + static_cast<std::ptrdiff_t>(at), html.end(), tag.begin(), tag.end(), same);
        if (found == html.end()) return std::string_view::npos;
        at = static_cast<std::size_t>(found - html.begin());
        const std::size_t next = at + tag.size();
        if (next >= html.size() || !std::isalnum(static_cast<unsigned char>(html[next]))) return at;
    }
}

void ReplaceAll(std::string& text, std::string_view old, std::string_view next) {
    std::string out;
    std::size_t from = 0;
    for (std::size_t at; (at = text.find(old, from)) != std::string::npos; from = at + old.size()) out.append(text, from, at - from).append(next);
    if (from) text = out.append(text, from);
}

// A link element can call a server before anything is loaded (preconnect), which no
// policy stops. Printing needs none.
void DropLinks(std::string& html) {
    for (std::size_t at = 0; (at = FindTag(html, "<link", at)) != std::string::npos; at += 2) html.insert(at + 1, "x-");
}

// After the start of the head, so that the document's own type stays the first thing.
std::size_t HeadOf(std::string_view html) {
    for (const std::string_view tag : {"<head", "<html", "<!doctype"}) {
        const std::size_t at = FindTag(html, tag);
        if (const std::size_t end = at == std::string_view::npos ? at : html.find('>', at); end != std::string_view::npos) return end + 1;
    }
    return 0;
}

} // namespace

PrintPage PageForPrinting(std::string_view text, PrintKind kind, std::string_view title, std::string_view baseUrl, std::string_view css, const std::vector<PrintRun>& runs) {
    PrintPage page;
    const std::string name = "<meta charset=\"utf-8\"><title>" + Escaped(title) + "</title>";
    const std::string base = baseUrl.empty() ? std::string() : "<base href=\"" + Escaped(baseUrl) + "\">";
    if (kind == PrintKind::Html) { // Its own looks, untouched.
        page.html = text;
        DropLinks(page.html);
        const bool titled = FindTag(page.html, "<title") != std::string::npos;
        page.html.insert(HeadOf(page.html), base + (titled ? "<meta charset=\"utf-8\">" : name) + std::string(kSheet));
        return page;
    }
    const std::string start = "<!doctype html><html><head>" + name + base + "<style>" + std::string(css) + std::string(kPaper) + "</style>" + std::string(kSheet) + "</head><body>";
    if (kind == PrintKind::PlainText) {
        page.html = start + "<pre class=\"plain\">\n";
        std::size_t at = 0;
        for (const PrintRun& run : runs) {
            const std::string words = Escaped(text.substr(std::min(at, text.size()), run.size));
            page.html += run.css.empty() ? words : "<span style=\"" + run.css + "\">" + words + "</span>";
            at += run.size;
        }
        if (at < text.size()) page.html += Escaped(text.substr(at));
        page.html += "</pre></body></html>";
        return page;
    }
    const std::unique_ptr<mdp_document, decltype(&mdp_close)> document(mdp_open(text.data(), text.size()), mdp_close);
    if (!document) throw std::bad_alloc();
    std::string body;
    std::size_t size = 0;
    if (mdp_uses_full_html(document.get())) {
        const char* html = mdp_unsafe_html(document.get(), &size); // Printed where nothing can run or call out.
        if (!html) throw std::bad_alloc();
        body.assign(html, size);
        DropLinks(body);
        for (const char quote : {'"', '\''}) ReplaceAll(body, std::string("=") + quote + "mdp-asset/", std::string("=") + quote + std::string(kPrintFiles));
    } else {
        const char* html = mdp_html(document.get(), nullptr, kPrintFiles.data(), MDP_WEB_PICTURES, &size); // The window decides about pictures.
        if (!html) throw std::bad_alloc();
        body.assign(html, size);
    }
    for (int i = 0; i < mdp_asset_count(document.get()); ++i) {
        const char* bytes = mdp_asset_bytes(document.get(), i, &size);
        if (bytes) page.files[mdp_asset_path(document.get(), i)] = std::string(bytes, size);
    }
    page.html = start + "<main><article class=\"document\">" + body + "</article></main></body></html>";
    return page;
}

} // namespace mdpp::convert
