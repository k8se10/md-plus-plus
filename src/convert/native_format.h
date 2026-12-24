// Formatting inside another markup language. The marks are not listed anywhere:
// they are what the converters write, so an editor command and an export always
// agree. Nothing is returned for what a format cannot express.
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "../editor/markdown_edits.h"
#include "formats.h"

namespace mdpp::convert {

struct NativeMarks {
    std::string open, close;
};
std::optional<NativeMarks> MarksIn(Format format, std::string_view open, std::string_view close); // From MDP's marks.
std::optional<std::string> WordsIn(Format format, std::string_view mdp); // Part of a line, such as a link.
std::optional<std::string> BlockIn(Format format, std::string_view mdp);
// The same, but with whatever comes closest where the format has no such thing, and what
// was simplified for it. The text is empty if it needs more than its own place in the file.
Converted NearestIn(Format format, std::string_view mdp, bool block);

// Whole lines, given a style or made plain again. Nothing if part of them would
// be lost, such as an HTML attribute that MDP does not have.
std::optional<std::string> RestyleLinesIn(Format format, std::string_view lines, editor::LineStyle style);
editor::LineStyle StyleOfLineIn(Format format, std::string_view line);
// Whether a line only underlines the heading above it.
bool UnderlinesHeading(Format format, std::string_view line);

} // namespace mdpp::convert
