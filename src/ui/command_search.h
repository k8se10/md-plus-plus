// How well something fits what was typed into the finder. No window needed.
#pragma once

#include <string_view>

namespace mdpp::ui {

// Every typed word has to fit somewhere: in the name, or in the other words
// people use for it. Higher is better; -1 does not fit.
int MatchScore(std::wstring_view typed, std::wstring_view name, std::wstring_view otherWords);

} // namespace mdpp::ui
