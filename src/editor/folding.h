// The headings of a markup document, and where it can be folded: below them, and its blocks
// of code. Programs are folded by their lexers. Plain text in and numbers out, so it needs no window.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "markup_colors.h"

namespace mdpp::editor {

struct FoldLine {
    int level = 0;      // How deep it lies.
    bool folds = false; // The deeper lines below it can be hidden.
    bool operator==(const FoldLine&) const = default;
};
// One for each line. Empty for a language that has no headings we know.
std::vector<FoldLine> FoldLines(std::string_view text, Highlight highlight);
bool CanFold(Highlight highlight);

struct Heading {
    int level = 1; // To 6.
    std::string title; // Without its marks.
    std::size_t line = 0;
    bool operator==(const Heading&) const = default;
};
std::vector<Heading> FindHeadings(std::string_view text, Highlight highlight); // Also of HTML.

} // namespace mdpp::editor
