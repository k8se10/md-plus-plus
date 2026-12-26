// Two texts beside each other: which lines differ, where in them, and how much room to leave
// so that equal lines stay level. Plain text in and numbers out, so it needs no window.
#pragma once

#include <cstddef>
#include <string_view>
#include <utility>
#include <vector>

#include "../history/diff.h"

namespace mdpp::editor {

struct ComparedSide {
    struct Line {
        std::size_t line = 0;
        bool only = false; // The other text has nothing in its place.
        bool operator==(const Line&) const = default;
    };
    std::vector<Line> lines;
    std::vector<std::pair<std::size_t, std::size_t>> parts; // What differs within changed lines: from and to, in bytes.
    std::vector<std::pair<std::size_t, std::size_t>> gaps;  // Below which line, and how many lines of room.
    std::size_t above = 0;                                  // Room above the first line, which has nothing to put it below.
};

struct Comparison {
    ComparedSide sides[2];
    std::vector<history::Difference> differences;
    bool endings = false; // The lines are the same, but some end in another way.
};

Comparison CompareTexts(std::string_view left, std::string_view right);

} // namespace mdpp::editor
