// Where a markup document can be folded: its headings, and its blocks of code. Programs
// are folded by their lexers. Plain text in and numbers out, so it needs no window.
#pragma once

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

} // namespace mdpp::editor
