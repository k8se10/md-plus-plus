// SPDX-License-Identifier: MIT
// Wraps the vendored GFM parser: finds which parts of a document are code, and
// renders HTML. No UI dependencies.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::markdown {

struct Range {
    std::size_t begin = 0;
    std::size_t end = 0;
};

struct FencedBlock {
    Range range;         // From the opening fence to the end of the last line,
                         // excluding container prefixes and the line ending.
    std::string info;    // Info string, unescaped.
    std::string literal; // Content without fences or container prefixes.
};

struct CodeMap {
    std::vector<Range> code; // Sorted, whole code blocks and code spans.
    std::vector<FencedBlock> fences;

    bool IsCode(std::size_t offset) const;
};

// `text` must not start with a byte order mark.
CodeMap MapCode(std::string_view text);

// A span written with these two goes on through every paragraph, list item and table
// cell up to its end, where HTML would stop it at the first.
constexpr std::string_view kSpanOpens = "<span data-mdp ", kSpanCloses = "</span >";

// Renders GFM to HTML. Raw HTML in the document passes through, so the caller
// MUST sanitise the result before showing it.
std::string RenderUnsafeHtml(std::string_view text);

} // namespace mdpp::markdown
