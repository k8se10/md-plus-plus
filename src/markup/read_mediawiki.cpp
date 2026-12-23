// SPDX-License-Identifier: MIT
// MediaWiki markup, as used by Wikipedia and Fandom.
#include <algorithm>

#include "markup.h"

namespace mdpp::convert {
namespace {

constexpr int kMaxNesting = 20;
constexpr int kMaxUnclosed = 100;

std::string InlineHtml(std::string_view text, int depth = 0);

// Finds the end of nested {{ }} or [[ ]]; npos if it never closes.
std::size_t Closing(std::string_view text, std::size_t at, std::string_view open, std::string_view close) {
    int level = 0;
    for (std::size_t i = at; i + 1 < text.size() && i < at + 20000;) {
        if (text.substr(i, 2) == open) ++level, i += 2;
        else if (text.substr(i, 2) == close) {
            i += 2;
            if (--level == 0) return i;
        } else ++i;
    }
    return std::string_view::npos;
}

std::string Link(std::string_view inner, int depth) {
    const std::size_t bar = inner.find('|');
    const std::string target(Trim(inner.substr(0, bar)));
    const std::string lower = Lower(target);
    if (lower.starts_with("file:") || lower.starts_with("image:")) {
        std::string alt, width;
        for (std::string_view rest = bar == std::string_view::npos ? std::string_view{} : inner.substr(bar + 1); !rest.empty();) {
            const std::size_t end = std::min(rest.find('|'), rest.size());
            const std::string option(Trim(rest.substr(0, end)));
            rest.remove_prefix(std::min(end + 1, rest.size()));
            if (option.ends_with("px") && option.find_first_not_of("0123456789px") == std::string::npos) width = option.substr(0, option.size() - 2);
            else if (option != "thumb" && option != "frame" && option != "left" && option != "right" && option != "center" && option != "frameless") alt = option;
        }
        return "<img src=\"" + EscapeHtml(target.substr(target.find(':') + 1)) + "\" alt=\"" + EscapeHtml(alt) + "\"" + (width.empty() ? "" : " width=" + width) + ">";
    }
    const std::string_view label = bar == std::string_view::npos ? std::string_view(target) : inner.substr(bar + 1);
    std::string address = target;
    std::ranges::replace(address, ' ', '_');
    if (address.find(':') < address.find_first_of("/#") && address.find("://") == std::string::npos) address.insert(0, "./"); // A namespace, as in Help:Links, not an address's scheme.
    return "<a href=\"" + EscapeHtml(address) + "\">" + (depth < kMaxNesting ? InlineHtml(label, depth + 1) : EscapeHtml(label)) + "</a>";
}

std::string InlineHtml(std::string_view text, int depth) {
    std::string out;
    bool bold = false, italic = false;
    int unclosed = 0; // Each failed search looks far ahead, so stop after a few.
    std::size_t bracket = 0; // The next end of an outside link, or of the line.
    for (std::size_t i = 0; i < text.size();) {
        const std::string_view rest = text.substr(i);
        if (rest.starts_with("''")) {
            const std::string_view run = rest.substr(0, 5); // More than five are taken five at a time.
            const std::size_t count = std::min<std::size_t>(run.find_first_not_of('\''), run.size());
            const auto toggle = [&](bool& on, const char* tag) { out += std::string(on ? "</" : "<") + tag + ">", on = !on; };
            if (count >= 5) {
                if (bold && italic) toggle(italic, "i"), toggle(bold, "b");
                else toggle(bold, "b"), toggle(italic, "i");
                i += 5;
            } else if (count >= 3) {
                toggle(bold, "b");
                i += 3;
            } else {
                toggle(italic, "i");
                i += 2;
            }
            continue;
        }
        if (rest.starts_with("[[") && unclosed < kMaxUnclosed) {
            if (const std::size_t end = Closing(text, i, "[[", "]]"); end != std::string_view::npos) {
                out += Link(text.substr(i + 2, end - i - 4), depth);
                i = end;
                continue;
            }
            ++unclosed;
        }
        if (rest.starts_with("{{") && unclosed < kMaxUnclosed) {
            if (const std::size_t end = Closing(text, i, "{{", "}}"); end != std::string_view::npos) {
                out += "<code>" + EscapeHtml(text.substr(i, end - i)) + "</code>"; // Templates stay as their source.
                i = end;
                continue;
            }
            ++unclosed;
        }
        if (rest.starts_with("[http") || rest.starts_with("[mailto:")) {
            if (bracket <= i) bracket = std::min(text.find_first_of("]\n", i), text.size());
            const std::size_t end = bracket - i;
            if (bracket < text.size() && text[bracket] == ']') {
                const std::string_view inner = rest.substr(1, end - 1);
                const std::size_t space = std::min(inner.find(' '), inner.size());
                const std::string_view label = space < inner.size() ? inner.substr(space + 1) : inner;
                out += "<a href=\"" + EscapeHtml(inner.substr(0, space)) + "\">" + (depth < kMaxNesting ? InlineHtml(label, depth + 1) : EscapeHtml(label)) + "</a>";
                i += end + 1;
                continue;
            }
        }
        if (rest.starts_with("<nowiki>")) {
            const std::size_t end = std::min(rest.find("</nowiki>"), rest.size());
            out += EscapeHtml(rest.substr(8, end - 8));
            i += std::min(end + 9, rest.size());
            continue;
        }
        if (rest[0] == '<') { // MediaWiki allows HTML; the parser sorts it out.
            const std::size_t end = rest.substr(0, 2000).find('>');
            const bool tag = end != std::string_view::npos && end > 1 && (isalpha(static_cast<unsigned char>(rest[1])) || rest[1] == '/' || rest[1] == '!');
            out += tag ? std::string(rest.substr(0, end + 1)) : "&lt;";
            i += tag ? end + 1 : 1;
            continue;
        }
        if (rest[0] == '&') {
            out += '&';
        } else {
            out += rest[0] == '\n' ? " " : EscapeHtml(rest.substr(0, 1));
        }
        ++i;
    }
    if (italic) out += "</i>";
    if (bold) out += "</b>";
    return out;
}

// Takes <ref>...</ref> out of the text, leaves a reference in its place and gives the
// footnotes. Code and comments keep theirs.
std::string TakeFootnotes(std::string& text) {
    if (text.find("<ref") == std::string::npos) return {};
    std::string out, notes;
    std::vector<std::string> names; // The name of each footnote; empty for most.
    std::vector<bool> written;
    bool closes = true; // Whether there may be a "</ref>" ahead.
    for (std::size_t i = 0; i < text.size();) {
        const std::string_view rest = std::string_view(text).substr(i);
        if (rest[0] != '<') {
            const std::size_t next = std::min(rest.find('<'), rest.size());
            out += rest.substr(0, next);
            i += next;
            continue;
        }
        bool verbatim = false;
        for (const auto& [open, close] : {std::pair<std::string_view, std::string_view>{"<nowiki>", "</nowiki>"}, {"<pre", "</pre>"}, {"<syntaxhighlight", "</syntaxhighlight>"}, {"<source", "</source>"}, {"<!--", "-->"}}) {
            if (!rest.starts_with(open)) continue;
            const std::size_t end = rest.find(close), length = end == std::string_view::npos ? rest.size() : end + close.size();
            out += rest.substr(0, length);
            i += length;
            verbatim = true;
            break;
        }
        if (verbatim) continue;
        const bool begins = rest.starts_with("<ref") && rest.size() > 4 && (rest[4] == ' ' || rest[4] == '>' || rest[4] == '/');
        const std::size_t tag = begins ? rest.substr(0, 1000).find('>') : std::string_view::npos;
        const bool single = tag != std::string_view::npos && rest[tag - 1] == '/';
        const std::size_t end = tag == std::string_view::npos || single || !closes ? std::string_view::npos : rest.find("</ref>", tag);
        if (tag == std::string_view::npos || (!single && end == std::string_view::npos)) {
            if (begins && tag != std::string_view::npos) closes = false;
            out += '<';
            ++i;
            continue;
        }
        const Node opening = ParseHtml(rest.substr(0, tag + 1));
        const std::string name(opening.children.empty() ? std::string_view{} : opening.children[0].Attribute("name"));
        auto known = name.empty() ? names.end() : std::ranges::find(names, name);
        const std::size_t index = static_cast<std::size_t>(known - names.begin());
        if (known == names.end()) {
            names.push_back(name);
            written.push_back(false);
        }
        const std::string number = std::to_string(index + 1);
        const std::string_view words = single ? std::string_view{} : Trim(rest.substr(tag + 1, end - tag - 1));
        if (!words.empty() && !written[index]) {
            written[index] = true;
            notes += "<fnote name=" + number + "><p>" + InlineHtml(words) + "</p></fnote>";
        }
        out += "<fnref name=" + number + "></fnref>";
        i += single ? tag + 1 : end + 6;
    }
    text = std::move(out);
    return notes;
}

} // namespace

Node ReadMediaWiki(std::string_view source) {
    std::string text(source);
    ReplaceAll(text, "\r\n", "\n");
    const std::string notes = TakeFootnotes(text);
    std::vector<std::string> lines = Lines(text);
    std::string html, paragraph;
    std::string open; // Current list markers, such as "*#".
    const auto flush = [&] {
        if (!Trim(paragraph).empty()) html += "<p>" + InlineHtml(Trim(paragraph)) + "</p>";
        paragraph.clear();
    };
    const auto closeTo = [&](std::size_t depth) {
        while (open.size() > depth) {
            const char kind = open.back();
            html += kind == '#' ? "</li></ol>" : kind == '*' ? "</li></ul>" : "</blockquote>";
            open.pop_back();
        }
    };
    for (std::size_t i = 0; i < lines.size(); ++i) {
        const std::string& line = lines[i];
        const std::string_view trimmed = Trim(line);
        if (line.starts_with(';') && !Trim(std::string_view(line).substr(1)).empty()) { // "; term : meaning", or the meanings on lines of their own.
            flush();
            closeTo(0);
            html += "<dl>";
            for (; i < lines.size() && (lines[i].starts_with(';') || lines[i].starts_with(':')); ++i) {
                const std::string_view entry = lines[i];
                std::string_view words = Trim(entry.substr(std::min(entry.find_first_not_of(";:"), entry.size())));
                if (entry[0] == ';') {
                    const std::size_t meaning = words.find(" : ");
                    html += "<dt>" + InlineHtml(Trim(words.substr(0, meaning))) + "</dt>";
                    if (meaning == std::string_view::npos) continue;
                    words = Trim(words.substr(meaning + 3));
                }
                html += "<dd>" + InlineHtml(words) + "</dd>";
            }
            html += "</dl>";
            --i;
            continue;
        }
        const std::size_t marks = std::min(line.find_first_not_of("*#:"), line.size());
        if (marks > 0 && marks <= kMaxNesting && marks < line.size()) {
            flush();
            const std::string wanted = line.substr(0, marks);
            std::size_t same = 0;
            while (same < open.size() && same < marks && open[same] == wanted[same]) ++same;
            closeTo(same);
            if (same == marks && wanted.back() != ':') html += "</li><li>";
            while (open.size() < marks) {
                const char kind = wanted[open.size()];
                html += kind == '#' ? "<ol><li>" : kind == '*' ? "<ul><li>" : "<blockquote>";
                open += kind;
            }
            html += wanted.back() == ':' ? "<p>" + InlineHtml(Trim(std::string_view(line).substr(marks))) + "</p>" : InlineHtml(Trim(std::string_view(line).substr(marks)));
            continue;
        }
        closeTo(0);
        if (trimmed.empty()) {
            flush();
            continue;
        }
        const std::size_t equals = std::min(trimmed.find_first_not_of('='), trimmed.size());
        if (equals > 0 && equals <= 6 && trimmed.size() > equals * 2 && trimmed.ends_with(std::string(equals, '='))) {
            flush();
            const std::string level = std::to_string(equals);
            html += "<h" + level + ">" + InlineHtml(Trim(trimmed.substr(equals, trimmed.size() - equals * 2))) + "</h" + level + ">";
            continue;
        }
        if (trimmed.starts_with("----") && trimmed.find_first_not_of('-') == std::string_view::npos) {
            flush();
            html += "<hr>";
            continue;
        }
        bool verbatim = false;
        for (const std::string tag : {"syntaxhighlight", "source", "pre"}) {
            if (!trimmed.starts_with("<" + tag) || trimmed.size() < tag.size() + 2 || (trimmed[tag.size() + 1] != ' ' && trimmed[tag.size() + 1] != '>')) continue;
            flush();
            const std::size_t end = trimmed.find('>');
            if (end == std::string_view::npos) break;
            const Node opening = ParseHtml(std::string(trimmed.substr(0, end + 1)));
            std::string code(trimmed.substr(end + 1));
            const std::string close = "</" + tag + ">";
            while (code.find(close) == std::string::npos && i + 1 < lines.size()) code += "\n" + lines[++i];
            code = code.substr(0, code.find(close));
            if (code.starts_with('\n')) code.erase(0, 1);
            const std::string language(opening.children.empty() ? std::string_view{} : opening.children[0].Attribute("lang"));
            html += "<pre lang=\"" + EscapeHtml(language == "text" ? "" : language) + "\">" + EscapeHtml(code) + "</pre>";
            verbatim = true;
            break;
        }
        if (verbatim) continue;
        if (trimmed.starts_with("{|")) {
            flush();
            html += "<table>";
            bool row = false;
            for (++i; i < lines.size() && !Trim(lines[i]).starts_with("|}"); ++i) {
                std::string_view cells = Trim(lines[i]);
                if (cells.starts_with("|+")) {
                    html += "<caption>" + InlineHtml(Trim(cells.substr(2))) + "</caption>";
                } else if (cells.starts_with("|-")) {
                    html += row ? "</tr><tr>" : "<tr>";
                    row = true;
                } else if (cells.starts_with('|') || cells.starts_with('!')) {
                    if (!row) html += "<tr>", row = true;
                    const bool header = cells[0] == '!';
                    const std::string_view separator = header ? "!!" : "||";
                    cells.remove_prefix(1);
                    for (;;) {
                        const std::size_t end = std::min(cells.find(separator), cells.size());
                        std::string_view cell = cells.substr(0, end);
                        std::string attributes;
                        const std::size_t bar = cell.find('|');
                        if (bar != std::string_view::npos && cell.substr(0, bar).find("[[") == std::string_view::npos && cell.substr(0, bar).find('=') != std::string_view::npos) {
                            attributes = " " + std::string(Trim(cell.substr(0, bar)));
                            std::erase(attributes, '>');
                            std::erase(attributes, '<');
                            cell.remove_prefix(bar + 1);
                        }
                        html += (header ? "<th" : "<td") + attributes + ">" + InlineHtml(Trim(cell)) + (header ? "</th>" : "</td>");
                        if (end == cells.size()) break;
                        cells.remove_prefix(end + 2);
                    }
                } else if (!cells.empty()) {
                    html += InlineHtml(cells);
                }
            }
            html += "</tr></table>";
            continue;
        }
        if (trimmed.starts_with("{{") && paragraph.empty()) {
            // A template on its own lines keeps its source, marked as wiki markup.
            std::string whole(trimmed);
            std::size_t next = i;
            while (Closing(whole, 0, "{{", "}}") == std::string_view::npos && next + 1 < lines.size() && next < i + 200) whole += "\n" + lines[++next];
            if (Closing(whole, 0, "{{", "}}") == whole.size()) {
                html += "<pre lang=mediawiki>" + EscapeHtml(whole) + "</pre>";
                i = next;
                continue;
            }
        }
        paragraph += line + "\n";
    }
    closeTo(0);
    flush();
    Node document = ParseHtml(html + notes);
    SettleFootnotes(document);
    return document;
}

} // namespace mdpp::convert
