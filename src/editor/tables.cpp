#include "tables.h"

#include <algorithm>

namespace mdpp::editor {
namespace {

using Row = std::vector<std::string>;
enum class Align { None, Left, Center, Right };

constexpr std::size_t kMostPadded = 80; // Cells wider than this do not widen the others.

std::string_view Trimmed(std::string_view text) {
    const std::size_t begin = text.find_first_not_of(" \t\r\n");
    return begin == std::string_view::npos ? std::string_view() : text.substr(begin, text.find_last_not_of(" \t\r\n") - begin + 1);
}

// Of the "|" that part cells. One after a backslash is a letter; GitHub counts those in code too.
std::vector<std::size_t> Bars(std::string_view line) {
    std::vector<std::size_t> bars;
    for (std::size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '\\') ++i;
        else if (line[i] == '|') bars.push_back(i);
    }
    return bars;
}

std::string_view Indentation(std::string_view line) { return line.substr(0, std::min(line.find_first_not_of(" \t>"), line.size())); }

Row Cells(std::string_view line) {
    line = Trimmed(line.substr(Indentation(line).size()));
    std::vector<std::size_t> bars = Bars(line);
    if (!bars.empty() && bars.front() == 0) line.remove_prefix(1), bars = Bars(line);
    if (!bars.empty() && bars.back() + 1 == line.size()) line.remove_suffix(1), bars.pop_back();
    Row cells;
    std::size_t at = 0;
    for (const std::size_t bar : bars) cells.emplace_back(Trimmed(line.substr(at, bar - at))), at = bar + 1;
    cells.emplace_back(Trimmed(line.substr(at)));
    return cells;
}

std::optional<std::vector<Align>> Aligns(std::string_view line) {
    if (line.find('-') == std::string_view::npos || Bars(line).empty()) return std::nullopt;
    std::vector<Align> aligns;
    for (const std::string& cell : Cells(line)) {
        const bool left = cell.starts_with(':'), right = cell.size() > 1 && cell.ends_with(':');
        const std::string_view dashes = std::string_view(cell).substr(left, cell.size() - left - right);
        if (dashes.empty() || dashes.find_first_not_of('-') != std::string_view::npos) return std::nullopt;
        aligns.push_back(left && right ? Align::Center : right ? Align::Right : left ? Align::Left : Align::None);
    }
    return aligns;
}

// On screen, in letters. Chinese, Japanese and Korean ones and emoji take two places, marks above others none.
std::size_t Width(std::string_view text) {
    std::size_t width = 0;
    for (std::size_t i = 0; i < text.size();) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t size = std::min<std::size_t>(lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4, text.size() - i);
        unsigned code = lead < 0x80 ? lead : lead < 0xE0 ? lead & 0x1Fu : lead < 0xF0 ? lead & 0x0Fu : lead & 0x07u;
        for (std::size_t j = 1; j < size; ++j) code = code << 6 | (static_cast<unsigned char>(text[i + j]) & 0x3Fu);
        i += size;
        const bool none = (code >= 0x300 && code < 0x370) || code == 0x200B || code == 0x200D || (code >= 0xFE00 && code < 0xFE10);
        const bool two = (code >= 0x1100 && code < 0x1160) || (code >= 0x2E80 && code < 0xA4D0) || (code >= 0xAC00 && code < 0xD7A4) || (code >= 0xF900 && code < 0xFB00) || (code >= 0xFE30 && code < 0xFE70) ||
                         (code >= 0xFF00 && code < 0xFF61) || (code >= 0x1F300 && code < 0x1F650) || (code >= 0x1F900 && code < 0x1FA00) || code >= 0x20000;
        width += none ? 0 : two ? 2 : 1;
    }
    return width;
}

struct Table {
    std::vector<Row> rows; // The header first.
    std::vector<Align> aligns;
    std::string indentation;
};

std::optional<Table> Read(const std::vector<std::string_view>& lines) {
    if (lines.size() < 2 || Bars(lines[0]).empty()) return std::nullopt;
    const auto aligns = Aligns(lines[1]);
    if (!aligns) return std::nullopt;
    Table table;
    table.aligns = *aligns;
    table.indentation = Indentation(lines[0]);
    for (std::size_t i = 0; i < lines.size(); ++i) if (i != 1) table.rows.push_back(Cells(lines[i]));
    if (table.rows[0].size() != table.aligns.size()) return std::nullopt; // As GitHub sees it, no table.
    // GitHub drops cells beyond the header's. They are somebody's words, so the header grows instead.
    std::size_t widest = table.aligns.size();
    for (const Row& row : table.rows) widest = std::max(widest, row.size());
    for (Row& row : table.rows) row.resize(widest);
    table.aligns.resize(widest, Align::None);
    return table;
}

EditedTable Write(const Table& table, TablePlace place) {
    EditedTable out;
    std::vector<std::size_t> widths(table.aligns.size(), 3);
    for (const Row& row : table.rows) for (std::size_t i = 0; i < row.size(); ++i) if (const std::size_t width = Width(row[i]); width <= kMostPadded) widths[i] = std::max(widths[i], width);
    const auto line = [&](auto cell) {
        out.text += table.indentation + "|";
        for (std::size_t i = 0; i < widths.size(); ++i) cell(i);
        out.text += '\n';
    };
    for (std::size_t r = 0; r < table.rows.size(); ++r) {
        line([&](std::size_t i) {
            const std::string& words = table.rows[r][i];
            const std::size_t width = Width(words), room = widths[i] > width ? widths[i] - width : 0;
            const std::size_t before = table.aligns[i] == Align::Right ? room : table.aligns[i] == Align::Center ? room / 2 : 0;
            out.text += ' ' + std::string(before, ' ');
            if (r == place.row && i == place.column) out.begin = out.text.size(), out.end = out.begin + words.size();
            out.text += words + std::string(room - before, ' ') + " |";
        });
        if (r == 0) line([&](std::size_t i) {
            const Align align = table.aligns[i];
            const bool left = align == Align::Left || align == Align::Center, right = align == Align::Right || align == Align::Center;
            out.text += ' ' + std::string(left ? ":" : "") + std::string(widths[i] - left - right, '-') + (right ? ": |" : " |");
        });
    }
    out.text.pop_back();
    return out;
}

} // namespace

bool IsTable(const std::vector<std::string_view>& lines) { return Read(lines).has_value(); }

std::optional<EditedTable> EditTable(const std::vector<std::string_view>& lines, std::size_t line, std::size_t column, TableEdit edit) {
    std::optional<Table> table = Read(lines);
    if (!table || line >= lines.size()) return std::nullopt;
    const std::string_view here = lines[line];
    const std::vector<std::size_t> bars = Bars(here);
    const bool leads = !bars.empty() && bars[0] == Indentation(here).size();
    TablePlace at{line < 2 ? 0 : line - 1, static_cast<std::size_t>(std::ranges::count_if(bars, [&](std::size_t bar) { return bar < column; }))};
    if (leads && at.column > 0) --at.column;
    at.column = std::min(at.column, table->aligns.size() - 1);
    std::vector<Row>& rows = table->rows;
    const std::size_t columns = table->aligns.size();
    const auto addRow = [&](std::size_t before) { rows.insert(rows.begin() + static_cast<std::ptrdiff_t>(before), Row(columns)); };
    switch (edit) {
    case TableEdit::Tidy: break;
    case TableEdit::NextCell:
        if (line == 1) at = {1, 0}; // From the line below the header.
        else if (++at.column == columns) ++at.row, at.column = 0;
        if (at.row == rows.size()) addRow(at.row);
        break;
    case TableEdit::PreviousCell:
        if (line == 1) at.column = columns - 1;
        else if (at.column > 0) --at.column;
        else if (at.row > 0) --at.row, at.column = columns - 1;
        break;
    case TableEdit::NextRow:
        if (++at.row == rows.size()) addRow(at.row);
        break;
    case TableEdit::AddRow:
        addRow(at.row + 1);
        at = {at.row + 1, 0};
        break;
    case TableEdit::DeleteRow:
        if (rows.size() == 1) return EditedTable{{}, 0, 0, true};
        rows.erase(rows.begin() + static_cast<std::ptrdiff_t>(at.row)); // Without its header, the next row is the header.
        at.row = std::min(at.row, rows.size() - 1);
        break;
    case TableEdit::AddColumn:
        for (Row& row : rows) row.emplace(row.begin() + static_cast<std::ptrdiff_t>(at.column + 1));
        table->aligns.insert(table->aligns.begin() + static_cast<std::ptrdiff_t>(at.column + 1), Align::None);
        ++at.column;
        break;
    case TableEdit::DeleteColumn:
        if (columns == 1) return EditedTable{{}, 0, 0, true};
        for (Row& row : rows) row.erase(row.begin() + static_cast<std::ptrdiff_t>(at.column));
        table->aligns.erase(table->aligns.begin() + static_cast<std::ptrdiff_t>(at.column));
        at.column = std::min(at.column, columns - 2);
        break;
    case TableEdit::AlignLeft: table->aligns[at.column] = Align::Left; break;
    case TableEdit::AlignCenter: table->aligns[at.column] = Align::Center; break;
    case TableEdit::AlignRight: table->aligns[at.column] = Align::Right; break;
    }
    return Write(*table, at);
}

} // namespace mdpp::editor
