// Two texts beside each other.
#include <algorithm>
#include <cstdio>
#include <random>
#include <string>

#include "../src/editor/compare.h"

using namespace mdpp::editor;

namespace {
int failures = 0;

void Equal(const char* name, const std::string& got, const std::string& expected) {
    if (got == expected) return;
    ++failures;
    std::printf("FAIL %s\n  got      %s\n  expected %s\n", name, got.c_str(), expected.c_str());
}

// Changed lines as "2", lines without a partner as "2!", then parts, then room as "+3@1".
std::string Side(std::string_view text, const ComparedSide& side) {
    std::string all;
    for (const auto& line : side.lines) all += std::to_string(line.line) + (line.only ? "! " : " ");
    for (const auto& [from, to] : side.parts) all += "[" + std::string(text.substr(from, to - from)) + "] ";
    if (side.above) all += "+" + std::to_string(side.above) + "@top ";
    for (const auto& [below, lines] : side.gaps) all += "+" + std::to_string(lines) + "@" + std::to_string(below) + " ";
    return all;
}
std::string Both(std::string_view left, std::string_view right) {
    const Comparison made = CompareTexts(left, right);
    return Side(left, made.sides[0]) + "| " + Side(right, made.sides[1]) + (made.endings ? "endings" : "");
}
} // namespace

int main() {
    Equal("the same", Both("a\nb\n", "a\nb\n"), "| ");
    Equal("a word", Both("a\none two three\nc", "a\none 2 three\nc"), "1 [two] | 1 [2] ");
    Equal("a new line", Both("a\nc\n", "a\nb\nc\n"), "+1@0 | 1! ");
    Equal("a line less", Both("a\nb\nc\n", "a\nc\n"), "1! | +1@0 ");
    Equal("new at the top", Both("c\n", "a\nb\nc\n"), "+2@top | 0! 1! ");
    Equal("new at the end", Both("a", "a\nb\nc"), "+2@0 | 1! 2! ");
    Equal("more for fewer", Both("a\nx y\nd", "a\nx z\nw\nd"), "1 [y] +1@1 | 1 2! [z] ");
    Equal("nothing alike", Both("abc", "xyz"), "0 | 0 ");
    Equal("two places", Both("a\nb\nc\nd\ne", "A\nb\nc\nd\nE"), "0 4 | 0 4 ");
    Equal("one line between", Both("a\nb\nc", "A\nb\nC"), "0 2 | 0 2 ");
    Equal("only the ends", Both("a\r\nb\r\n", "a\nb\n"), "| endings");
    Equal("empty", Both("", "a\n"), "+1@top | 0! ");
    Equal("spaces count", Both("a b", "a  b"), "0 | 0 [ ] ");

    std::mt19937 random(3);
    for (int i = 0; i < 20000; ++i) { // Beside each other, both are equally long and equal lines are level.
        std::string texts[2];
        for (std::string& text : texts) for (int n = random() % 12; n > 0; --n) text += std::string(1, "abc d"[random() % 5]) + "\n";
        const Comparison made = CompareTexts(texts[0], texts[1]);
        std::vector<std::string> shown[2];
        for (int side = 0; side < 2; ++side) {
            const auto lines = mdpp::history::SplitLines(texts[side]);
            shown[side].assign(made.sides[side].above, "-");
            for (std::size_t line = 0; line < lines.size(); ++line) {
                const bool marked = std::ranges::any_of(made.sides[side].lines, [&](const auto& each) { return each.line == line; });
                shown[side].push_back(marked ? "*" : std::string(lines[line]));
                for (const auto& [below, room] : made.sides[side].gaps) if (below == line) shown[side].insert(shown[side].end(), room, "-");
            }
        }
        bool level = shown[0].size() == shown[1].size();
        for (std::size_t row = 0; level && row < shown[0].size(); ++row) level = shown[0][row] == shown[1][row] || (shown[0][row].size() == 1 && shown[1][row].size() == 1);
        if (!level) Equal("level", texts[0] + "|" + texts[1], "lines beside each other");
    }
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
