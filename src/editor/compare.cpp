#include "compare.h"

#include <algorithm>

namespace mdpp::editor {
namespace {

constexpr std::size_t kLongLine = 4000;   // Of a longer one, only the line is marked.
constexpr std::size_t kMostInside = 3000; // Pairs of lines to look into.

std::vector<std::string_view> WithoutEndings(std::vector<std::string_view> lines) {
    for (std::string_view& line : lines) line = line.substr(0, line.find_last_not_of("\r\n") + 1); // npos + 1 is 0.
    return lines;
}

// Words, and everything else one by one.
std::vector<std::string_view> Pieces(std::string_view line) {
    const auto word = [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 0x80; };
    std::vector<std::string_view> pieces;
    for (std::size_t at = 0; at < line.size();) {
        std::size_t end = at + 1;
        while (word(line[at]) && end < line.size() && word(line[end])) ++end;
        pieces.push_back(line.substr(at, end - at));
        at = end;
    }
    return pieces;
}

void Inside(std::string_view text, std::string_view line, const std::vector<std::string_view>& pieces, std::size_t from, std::size_t to, ComparedSide& side) {
    if (from >= to) return;
    const auto begin = static_cast<std::size_t>(pieces[from].data() - text.data()), end = static_cast<std::size_t>(pieces[to - 1].data() - text.data()) + pieces[to - 1].size();
    if (end - begin < line.size()) side.parts.emplace_back(begin, end); // All of it says no more than the line does.
}

void Room(ComparedSide& side, std::size_t before, std::size_t lines) { // Above the line "before".
    if (lines == 0) return;
    if (before == 0) side.above += lines;
    else side.gaps.emplace_back(before - 1, lines);
}

} // namespace

Comparison CompareTexts(std::string_view left, std::string_view right) {
    Comparison result;
    const std::string_view texts[] = {left, right};
    const std::vector<std::string_view> lines[] = {WithoutEndings(history::SplitLines(left)), WithoutEndings(history::SplitLines(right))};
    result.differences = history::Compare(lines[0], lines[1], false);
    result.endings = result.differences.empty() && left != right;
    std::size_t pairs = 0;
    for (const history::Difference& each : result.differences) {
        const std::size_t begins[] = {each.oldBegin, each.newBegin}, counts[] = {each.oldEnd - each.oldBegin, each.newEnd - each.newBegin}, both = std::min(counts[0], counts[1]);
        for (int side = 0; side < 2; ++side) {
            for (std::size_t i = 0; i < counts[side]; ++i) result.sides[side].lines.push_back({begins[side] + i, i >= both});
            Room(result.sides[side], begins[side] + counts[side], std::max(counts[0], counts[1]) - counts[side]);
        }
        for (std::size_t i = 0; i < both && pairs < kMostInside; ++i, ++pairs) {
            const std::string_view old = lines[0][begins[0] + i], now = lines[1][begins[1] + i];
            if (old.empty() || now.empty() || old.size() > kLongLine || now.size() > kLongLine) continue;
            const std::vector<std::string_view> pieces[] = {Pieces(old), Pieces(now)};
            for (const history::Difference& part : history::Compare(pieces[0], pieces[1])) {
                Inside(texts[0], old, pieces[0], part.oldBegin, part.oldEnd, result.sides[0]);
                Inside(texts[1], now, pieces[1], part.newBegin, part.newEnd, result.sides[1]);
            }
        }
    }
    return result;
}

} // namespace mdpp::editor
