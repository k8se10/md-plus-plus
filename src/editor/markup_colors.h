// What to colour in the markup languages, so they are easy to read while
// editing. No window needed. Markdown itself uses Lexilla's lexer; the colours
// people give their words are found here for every language.
#pragma once

#include <windows.h>

#include <optional>
#include <string_view>
#include <vector>

namespace mdpp::editor {

enum class Highlight { None, Markdown, BBCode, Html, Textile, MediaWiki, ReStructuredText, Rtf, Code /* languages.h */ };

// Scintilla style numbers, above the ones it keeps for itself.
enum MarkupStyle : unsigned char { kPlainText = 0, kMark = 40, kHeading, kBold, kItalic, kBoldItalic, kLink, kCode, kComment, kMarkupStyleEnd };

// Gives each byte of a line a style. state is what the line before returned, 0
// for the first; next is the line below, which can turn this one into a heading.
int StyleMarkupLine(Highlight language, std::string_view line, std::string_view next, int state, unsigned char* styles);

// Words with a colour of their own, and the marks that give it to them.
struct Tint {
    enum class Kind { Text, Background, Mark };
    std::size_t begin = 0, end = 0;
    Kind kind = Kind::Text;
    COLORREF color = 0;
    bool operator==(const Tint&) const = default;
};
std::vector<Tint> FindTints(Highlight language, std::string_view text); // Outer ones first.
std::optional<COLORREF> ParseColor(std::string_view text); // #rgb, #rrggbb, rgb() and common names.
// The color, moved towards "text" until it can be read on the page.
COLORREF Readable(COLORREF color, COLORREF page, COLORREF text);

// How the tints are painted: words stand out from the page and from the
// highlight they lie on. On glass, a color close to the page's is a hole, so
// text never takes one, and a highlight gives way to the text instead.
struct Paper {
    COLORREF page, text, muted;
    int alpha; // How solid highlights are drawn, up to 255.
};
std::vector<Tint> PaintedOn(const Paper& paper, const std::vector<Tint>& tints); // In FindTints' order.

} // namespace mdpp::editor
