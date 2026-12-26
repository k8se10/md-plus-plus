// SPDX-License-Identifier: MIT
#include "gfm.h"

#include "math.h"

#include <algorithm>
#include <cstdlib>
#include <map>
#include <memory>
#include <mutex>
#include <new>

#include <cmark-gfm-core-extensions.h>
#include <cmark-gfm.h>

namespace mdpp::markdown {
namespace {

struct ParserDeleter {
    void operator()(cmark_parser* p) const { cmark_parser_free(p); }
};
struct NodeDeleter {
    void operator()(cmark_node* n) const { cmark_node_free(n); }
};
struct IterDeleter {
    void operator()(cmark_iter* i) const { cmark_iter_free(i); }
};

constexpr int kOptions = CMARK_OPT_FOOTNOTES;

struct Parsed {
    std::unique_ptr<cmark_parser, ParserDeleter> parser; // Owns the extension list.
    std::unique_ptr<cmark_node, NodeDeleter> document;
};

Parsed Parse(std::string_view text) {
    static std::once_flag registered;
    std::call_once(registered, cmark_gfm_core_extensions_ensure_registered);

    Parsed out;
    out.parser.reset(cmark_parser_new(kOptions));
    if (!out.parser) throw std::bad_alloc();
    for (const char* name : {"table", "strikethrough", "autolink", "tasklist"}) {
        if (auto* extension = cmark_find_syntax_extension(name)) {
            cmark_parser_attach_syntax_extension(out.parser.get(), extension);
        }
    }
    cmark_parser_feed(out.parser.get(), text.data(), text.size());
    out.document.reset(cmark_parser_finish(out.parser.get()));
    if (!out.document) throw std::bad_alloc();
    return out;
}

// cmark counts \n, \r\n and a lone \r as line endings; so must we.
struct Line {
    std::size_t begin;
    std::size_t end; // Excludes the line ending.
};

std::vector<Line> SplitLines(std::string_view text) {
    std::vector<Line> lines;
    std::size_t begin = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\n' && text[i] != '\r') continue;
        lines.push_back({begin, i});
        if (text[i] == '\r' && i + 1 < text.size() && text[i + 1] == '\n') ++i;
        begin = i + 1;
    }
    if (begin < text.size() || lines.empty()) lines.push_back({begin, text.size()});
    return lines;
}

void AddCodeSpans(std::string_view text, Range region, std::vector<Range>& out) {
    // Lengths of runs already known to have no closing partner, so that many
    // unmatched runs cannot make this quadratic.
    std::vector<std::size_t> hopeless;
    std::size_t i = region.begin;
    while (i < region.end) {
        if (text[i] == '\\') {
            i += 2;
            continue;
        }
        if (text[i] != '`') {
            ++i;
            continue;
        }
        const std::size_t open = i;
        while (i < region.end && text[i] == '`') ++i;
        const std::size_t length = i - open;
        if (std::find(hopeless.begin(), hopeless.end(), length) != hopeless.end()) continue;

        bool closed = false;
        for (std::size_t j = i; j < region.end;) {
            if (text[j] != '`') {
                ++j;
                continue;
            }
            const std::size_t run = j;
            while (j < region.end && text[j] == '`') ++j;
            if (j - run == length) {
                out.push_back({open, j});
                i = j;
                closed = true;
                break;
            }
        }
        if (!closed) hopeless.push_back(length);
    }
}

// Closes our spans at the end of each block and opens them again in the next.
void CarrySpans(cmark_node* document) {
    constexpr std::size_t kMostCarried = 8; // The innermost; more would only grow the page.
    struct Place {
        cmark_node* block;
        std::vector<std::string> before;
        std::size_t unclosed;
    };
    std::vector<Place> places;
    std::vector<std::string> open;
    const std::unique_ptr<cmark_iter, IterDeleter> iter(cmark_iter_new(document));
    cmark_event_type event;
    while ((event = cmark_iter_next(iter.get())) != CMARK_EVENT_DONE) {
        cmark_node* node = cmark_iter_get_node(iter.get());
        const cmark_node_type type = cmark_node_get_type(node);
        if (type == CMARK_NODE_HTML_INLINE && event == CMARK_EVENT_ENTER) {
            const char* literal = cmark_node_get_literal(node);
            const std::string_view tag = literal ? literal : "";
            if (tag.starts_with(kSpanOpens)) open.emplace_back(tag);
            else if (tag == kSpanCloses && !open.empty()) open.pop_back();
        } else if (type == CMARK_NODE_PARAGRAPH || type == CMARK_NODE_HEADING || std::string_view(cmark_node_get_type_string(node)) == "table_cell") {
            if (event == CMARK_EVENT_ENTER) {
                if (!open.empty() && cmark_node_first_child(node)) places.push_back({node, {open.end() - static_cast<std::ptrdiff_t>(std::min(open.size(), kMostCarried)), open.end()}, 0});
            } else if (!open.empty()) {
                if (places.empty() || places.back().block != node) places.push_back({node, {}, 0});
                places.back().unclosed = std::min(open.size(), kMostCarried);
            }
        }
    }
    const auto make = [](std::string_view tag) {
        cmark_node* made = cmark_node_new(CMARK_NODE_HTML_INLINE);
        if (!made || !cmark_node_set_literal(made, std::string(tag).c_str())) throw std::bad_alloc();
        return made;
    };
    const auto put = [](cmark_node* made, bool done) {
        if (!done) cmark_node_free(made);
    };
    for (const Place& place : places) {
        for (auto tag = place.before.rbegin(); tag != place.before.rend(); ++tag) {
            cmark_node* made = make(*tag);
            put(made, cmark_node_prepend_child(place.block, made) != 0);
        }
        for (std::size_t i = 0; i < place.unclosed; ++i) {
            cmark_node* made = make(kSpanCloses);
            put(made, cmark_node_append_child(place.block, made) != 0);
        }
    }
}

} // namespace

bool CodeMap::IsCode(std::size_t offset) const {
    auto it = std::upper_bound(code.begin(), code.end(), offset,
                               [](std::size_t value, const Range& r) { return value < r.begin; });
    return it != code.begin() && offset < std::prev(it)->end;
}

CodeMap MapCode(std::string_view text) {
    const Parsed parsed = Parse(text);
    std::unique_ptr<cmark_iter, IterDeleter> iter(cmark_iter_new(parsed.document.get()));

    const std::vector<Line> lines = SplitLines(text);
    CodeMap map;
    cmark_event_type event;
    while ((event = cmark_iter_next(iter.get())) != CMARK_EVENT_DONE) {
        if (event != CMARK_EVENT_ENTER) continue;
        cmark_node* node = cmark_iter_get_node(iter.get());
        const cmark_node_type type = cmark_node_get_type(node);
        const bool isCode = type == CMARK_NODE_CODE_BLOCK;
        const bool isRow = std::string_view(cmark_node_get_type_string(node)).starts_with("table_") &&
                           std::string_view(cmark_node_get_type_string(node)) != "table_cell";
        if (!isCode && !isRow && type != CMARK_NODE_PARAGRAPH && type != CMARK_NODE_HEADING) continue;

        const int first = cmark_node_get_start_line(node);
        const int last = std::min(cmark_node_get_end_line(node), static_cast<int>(lines.size()));
        if (first < 1 || last < first) continue;
        const Range whole{lines[first - 1].begin, lines[last - 1].end};
        if (!isCode) {
            AddCodeSpans(text, whole, map.code);
            continue;
        }
        map.code.push_back(whole);
        int fenceLength = 0, fenceOffset = 0;
        char fenceChar = 0;
        if (cmark_node_get_fenced(node, &fenceLength, &fenceOffset, &fenceChar)) {
            // start_column can be wrong after tabs, so find the fence itself.
            const Line open = lines[first - 1];
            const std::size_t fence = text.find(std::string(3, fenceChar), open.begin);
            const char* info = cmark_node_get_fence_info(node);
            const char* literal = cmark_node_get_literal(node);
            if (fence != std::string_view::npos && fence < open.end) {
                map.fences.push_back({{fence, whole.end}, info ? info : "", literal ? literal : ""});
            }
        }
    }
    std::sort(map.code.begin(), map.code.end(),
              [](const Range& a, const Range& b) { return a.begin < b.begin; });
    return map;
}

namespace {

// Formulas go through the parser as one letter it does not know, with a number, so that nothing
// in them is read as Markdown. A text that has these letters already gets no formulas.
constexpr std::string_view kStandIn = "\xEE\x80\x80", kStandInEnd = "\xEE\x80\x81"; // U+E000 and U+E001, private use.

struct WithStandIns {
    std::string text;
    std::vector<const Formula*> formulas; // By number. The same words have the same one, as link names must match.
};

WithStandIns HideFormulas(std::string_view text, const std::vector<Formula>& found) {
    WithStandIns out;
    std::map<std::pair<bool, std::string_view>, std::size_t> numbers;
    std::size_t at = 0;
    for (const Formula& each : found) {
        const auto [place, added] = numbers.emplace(std::pair(each.display, std::string_view(each.tex)), out.formulas.size());
        if (added) out.formulas.push_back(&each);
        out.text.append(text, at, each.range.begin - at).append(kStandIn).append(std::to_string(place->second)).append(kStandInEnd);
        at = each.range.end;
    }
    out.text.append(text, at);
    return out;
}

std::string PutFormulas(std::string_view html, const std::vector<const Formula*>& formulas) {
    std::string out;
    std::size_t at = 0;
    bool inTag = false; // Such as the words for a picture: no element can be there.
    for (std::size_t next; (next = html.find(kStandIn, at)) != std::string_view::npos;) {
        const std::size_t end = html.find(kStandInEnd, next);
        const auto number = static_cast<std::size_t>(std::strtoull(std::string(html.substr(next + kStandIn.size(), 20)).c_str(), nullptr, 10));
        if (end == std::string_view::npos || number >= formulas.size()) break;
        out.append(html, at, next - at);
        const Formula& formula = *formulas[number];
        if (const std::string_view passed = html.substr(at, next - at); passed.find_last_of("<>") != std::string_view::npos) inTag = passed[passed.find_last_of("<>")] == '<';
        if (!inTag) out.append("<span data-math=\"").append(formula.display ? "display" : "inline").append("\">");
        const std::string_view mark = formula.display ? "$$" : "$";
        out += mark;
        for (const char c : formula.tex) {
            if (c == '&') out += "&amp;";
            else if (c == '<') out += "&lt;";
            else if (c == '>') out += "&gt;";
            else if (c == '"') out += "&quot;";
            else out += c;
        }
        out += mark;
        if (!inTag) out += "</span>";
        at = end + kStandInEnd.size();
    }
    return out.append(html, std::min(at, html.size()));
}

} // namespace

std::string RenderUnsafeHtml(std::string_view text) {
    if (text.find('$') != std::string_view::npos && text.find(kStandIn) == std::string_view::npos && text.find(kStandInEnd) == std::string_view::npos) {
        const std::vector<Formula> found = FindFormulas(text, MapCode(text));
        if (!found.empty()) {
            const WithStandIns hidden = HideFormulas(text, found);
            return PutFormulas(RenderUnsafeHtml(hidden.text), hidden.formulas);
        }
    }
    const Parsed parsed = Parse(text);
    if (text.find(kSpanOpens) != std::string_view::npos) CarrySpans(parsed.document.get());
    struct Free {
        void operator()(char* p) const { std::free(p); }
    };
    const std::unique_ptr<char, Free> html(cmark_render_html(
        parsed.document.get(), kOptions | CMARK_OPT_UNSAFE, cmark_parser_get_syntax_extensions(parsed.parser.get())));
    if (!html) throw std::bad_alloc();
    return html.get();
}

} // namespace mdpp::markdown
