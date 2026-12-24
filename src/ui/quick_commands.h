// Elements for the asking: "table 3x4", "checklist milk, eggs", "red hello in BBCode". Reads
// everyday words and writes the element in the language that is wanted. No window needed.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../convert/formats.h"
#include "icons.h"

namespace mdpp::ui {

// Where the element goes.
struct QuickPlace {
    std::optional<convert::Format> language; // The document's; empty for Markdown and MDP.
    bool mixes = false;                      // An MDP document, which other languages can stand in.
    bool plain = false;                      // No markup at all, such as a program's settings.
};

// One way to understand what was typed.
struct QuickRequest {
    std::size_t element = 0;
    std::wstring words;                      // "3x4"
    bool named = false;                      // A language was asked for:
    std::optional<convert::Format> language; // this one, or MDP.
    bool turned = false;                     // Rows and columns the other way round.
    bool operator==(const QuickRequest&) const = default;
};

struct QuickMade {
    std::wstring name, detail;
    Icon icon = Icon::Insert;
    std::string text;        // Empty if the language has no such thing, which detail then says.
    std::string select;      // What to type over first.
    std::string open, close; // Marks that can go around selected words instead.
    bool block = false;      // Stands on lines of its own.
};

// The likeliest first. all: everything that can be made, for a list of nothing else.
// Otherwise only what the command deck does not have.
std::vector<QuickRequest> UnderstandQuick(std::wstring_view typed, bool all);
std::optional<QuickMade> MakeQuick(const QuickRequest& request, const QuickPlace& place); // Nothing where it makes no sense.
std::wstring NextQuickLanguage(std::wstring_view typed); // The same in another language: "table 2x2 in HTML".

} // namespace mdpp::ui
