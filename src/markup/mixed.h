// SPDX-License-Identifier: MIT
// Other markup languages in the middle of MDP text, without a block of their own. Some
// marks mean different things in different languages: *this* is italic in Markdown and
// bold in Textile. Which one is meant is guessed from what stands around it.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "markup.h"

namespace mdpp::convert {

enum class Markup : unsigned char { Markdown, BBCode, Textile, MediaWiki, ReStructuredText };
inline constexpr std::size_t kMarkups = 5;

// As written in a mark: <!--mdp markup=textile-->.
std::string_view MarkupName(Markup language);
std::optional<Markup> MarkupNamed(std::string_view name);

struct MixedPart {
    std::size_t begin = 0, end = 0;
    Markup language = Markup::Markdown; // What it is taken for.
    unsigned could = 0;                 // Every language it could be, one bit each.
    bool guessed = false;               // Another language is about as likely, so ask.
    bool chosen = false;                // The document says so; the range is that of its marks.
    bool lines = false;                 // Whole lines, such as a list.
    bool verbatim = false;              // Nothing inside it counts.
};
// Sorted by where they begin, the outer one first. text is MDP without its data block.
std::vector<MixedPart> FindMixed(std::string_view text);

// The text with every part in another language turned into MDP; empty if there is none.
std::string ApplyMixed(std::string_view text, Report& report);

} // namespace mdpp::convert
