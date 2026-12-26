// Line differences between two versions of a text.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::history {

// Lines [oldBegin, oldEnd) of the old text correspond to [newBegin, newEnd) of
// the new one. Lines count from 0.
struct Difference {
    std::size_t oldBegin, oldEnd, newBegin, newEnd;
};

// Splits after each line ending (CRLF, LF or CR), keeping it.
std::vector<std::string_view> SplitLines(std::string_view text);

// With join, differences a line or less apart become one, so that they read as one change.
std::vector<Difference> Compare(const std::vector<std::string_view>& before, const std::vector<std::string_view>& after, bool join = true);

} // namespace mdpp::history
