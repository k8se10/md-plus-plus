// Formatting as plain text edits: what each command does to the selected text.
// No window needed, so it can be tested on its own.
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "typing.h"

namespace mdpp::editor {

enum class LineStyle { Paragraph, Heading1, Heading2, Heading3, Bullets, Numbers, Tasks, Quote };

// Puts marks around the words on each line, or takes them off if every line
// has them. List markers and # marks stay outside.
std::string ToggleMarks(std::string_view text, std::string_view open, std::string_view close);
bool HasMarks(std::string_view text, std::string_view open, std::string_view close);

// The pair of marks around a column of one line. "open" and "close" are where
// each mark begins.
struct MarkPair {
    std::size_t open = 0;
    std::size_t close = 0;
};
std::optional<MarkPair> MarksAround(std::string_view line, std::size_t column, std::string_view open, std::string_view close);

// Gives whole lines a style, or makes them plain if they all have it already.
std::string RestyleLines(std::string_view lines, LineStyle style);
LineStyle StyleOfLine(std::string_view line);

// Editing whole lines of any text file. A move takes the neighbouring line as
// well: first for MoveUp, last for MoveDown. "ending" is used where a line break
// has to be added.
enum class LineEdit { Duplicate, Delete, MoveUp, MoveDown, Join, Sort, Trim, Upper, Lower, Indent, Outdent };
std::string EditLines(std::string_view lines, LineEdit edit, std::string_view ending, const Indent& indent = {});

} // namespace mdpp::editor
