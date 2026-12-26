// Tables in Markdown, edited by their cells. The lines of one table in and out, so it needs no
// window. Columns come out lined up, so nobody has to.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::editor {

enum class TableEdit { Tidy, NextCell, PreviousCell, NextRow, AddRow, DeleteRow, AddColumn, DeleteColumn, AlignLeft, AlignCenter, AlignRight };

struct TablePlace {
    std::size_t row = 0;    // 0 is the header; the line below it, which only aligns, has no number.
    std::size_t column = 0;
};

struct EditedTable {
    std::string text; // With \n, and none at the end.
    std::size_t begin = 0, end = 0; // What to select: the words of a cell.
    bool gone = false; // Nothing is left of the table.
};

// Whether these lines are one: a header, a line such as |---|:--:|, and rows.
bool IsTable(const std::vector<std::string_view>& lines);
// line and column: where the caret is, in bytes. Nothing if there is no table.
std::optional<EditedTable> EditTable(const std::vector<std::string_view>& lines, std::size_t line, std::size_t column, TableEdit edit);

} // namespace mdpp::editor
