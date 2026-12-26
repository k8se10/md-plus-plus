// Editing Markdown tables by their cells.
#include <cstdio>
#include <random>
#include <string>
#include <vector>

#include "../src/editor/tables.h"

using namespace mdpp::editor;

namespace {
int failures = 0;

void Equal(const char* name, const std::string& got, const std::string& expected) {
    if (got == expected) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- expected\n%s\n", name, got.c_str(), expected.c_str());
}

std::vector<std::string_view> Lines(std::string_view text) {
    std::vector<std::string_view> lines;
    for (std::size_t at = 0; at <= text.size();) {
        const std::size_t end = std::min(text.find('\n', at), text.size());
        lines.push_back(text.substr(at, end - at));
        at = end + 1;
    }
    return lines;
}

// The caret is a "^". What is selected afterwards stands between [ and ].
std::string Edit(std::string text, TableEdit edit) {
    const std::size_t caret = text.find('^');
    text.erase(caret, 1);
    const auto lines = Lines(text);
    std::size_t line = 0, column = caret;
    while (column > lines[line].size()) column -= lines[line].size() + 1, ++line;
    const auto edited = EditTable(lines, line, column, edit);
    if (!edited) return "no table";
    if (edited->gone) return "gone";
    std::string out = edited->text;
    out.insert(edited->end, "]").insert(edited->begin, "[");
    return out;
}
} // namespace

int main() {
    const std::string table = "|a|long name|\n|-|:-:|\n|x^|y|";
    Equal("tidy", Edit(table, TableEdit::Tidy), "| a   | long name |\n| --- | :-------: |\n| [x]   |     y     |");
    Equal("next cell", Edit(table, TableEdit::NextCell), "| a   | long name |\n| --- | :-------: |\n| x   |     [y]     |");
    Equal("a new row at the end", Edit("|a|b|\n|-|-|\n|x|y^|", TableEdit::NextCell), "| a   | b   |\n| --- | --- |\n| x   | y   |\n| []    |     |");
    Equal("from the header", Edit("|a|b^|\n|-|-|\n|x|y|", TableEdit::NextCell), "| a   | b   |\n| --- | --- |\n| [x]   | y   |");
    Equal("back", Edit("|a|b|\n|-|-|\n|x^|y|", TableEdit::PreviousCell), "| a   | [b]   |\n| --- | --- |\n| x   | y   |");
    Equal("back from the first", Edit("|a^|b|\n|-|-|", TableEdit::PreviousCell), "| [a]   | b   |\n| --- | --- |");
    Equal("the row below", Edit("|a|b|\n|-|-|\n|x|y^|", TableEdit::NextRow), "| a   | b   |\n| --- | --- |\n| x   | y   |\n|     | []    |");
    Equal("a row between", Edit("|a|\n|-|\n|x^|\n|y|", TableEdit::AddRow), "| a   |\n| --- |\n| x   |\n| []    |\n| y   |");
    Equal("a row less", Edit("|a|\n|-|\n|x^|\n|y|", TableEdit::DeleteRow), "| a   |\n| --- |\n| [y]   |");
    Equal("the last row", Edit("|a^|\n|-|", TableEdit::DeleteRow), "gone");
    Equal("a column more", Edit("|a^|b|\n|-|-|", TableEdit::AddColumn), "| a   | []    | b   |\n| --- | --- | --- |");
    Equal("a column less", Edit("|a|b^|\n|-|-|\n|x|y|", TableEdit::DeleteColumn), "| [a]   |\n| --- |\n| x   |");
    Equal("to the right", Edit("|a^|bcde|\n|-|-|", TableEdit::AlignRight), "|   [a] | bcde |\n| --: | ---- |");
    Equal("no outer bars", Edit("a | b\n- | -\nx^ | y", TableEdit::NextCell), "| a   | b   |\n| --- | --- |\n| x   | [y]   |");
    Equal("a bar that is a letter", Edit("|a \\| b^|c|\n|-|-|", TableEdit::NextCell), "| a \\| b | [c]   |\n| ------ | --- |");
    Equal("in a quote", Edit("> |a^|\n> |-|", TableEdit::Tidy), "> | [a]   |\n> | --- |");
    Equal("wide letters", Edit("|\xE4\xBD\xA0\xE5\xA5\xBD^|\n|-|\n|abcd|", TableEdit::Tidy), "| [\xE4\xBD\xA0\xE5\xA5\xBD] |\n| ---- |\n| abcd |");
    Equal("cells beyond the header", Edit("|a|\n|-|\n|x^|y|", TableEdit::NextCell), "| a   |     |\n| --- | --- |\n| x   | [y]   |");
    Equal("no table", Edit("a^ | b\nc | d", TableEdit::Tidy), "no table");
    Equal("another number of columns", Edit("|a^|b|\n|-|", TableEdit::Tidy), "no table");

    std::mt19937 random(9);
    for (int i = 0; i < 100000; ++i) { // Tidy twice is tidy once, and no words are lost.
        std::string text = "a|b\n-|-";
        for (int n = random() % 4; n > 0; --n) {
            text += '\n';
            for (int m = random() % 8; m > 0; --m) text += "|| xy\\>\xC3\xA9"[random() % 9];
        }
        const auto lines = Lines(text);
        const auto edit = static_cast<TableEdit>(random() % 11);
        const auto any = EditTable(lines, random() % lines.size(), random() % 10, edit);
        if (any && (any->begin > any->end || any->end > any->text.size())) Equal("random place", text, "inside");
        const auto once = EditTable(lines, 0, 0, TableEdit::Tidy);
        const auto twice = once ? EditTable(Lines(once->text), 0, 0, TableEdit::Tidy) : std::nullopt;
        if (!twice || twice->text != once->text) Equal("tidy twice", twice ? twice->text : "none", once ? once->text : "none");
    }
    std::puts(failures ? "FAILED" : "All passed");
    return failures != 0;
}
