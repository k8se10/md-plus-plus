#include <cstdio>
#include <string>

#include "../src/editor/markdown_edits.h"

using namespace mdpp::editor;

int failures = 0;
void Equal(const char* name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- want\n%s\n", name, got.c_str(), want.c_str());
}

int main() {
    Equal("bold", ToggleMarks("word", "**", "**"), "**word**");
    Equal("not bold", ToggleMarks("**word**", "**", "**"), "word");
    Equal("spaces stay outside", ToggleMarks(" word ", "**", "**"), " **word** ");
    Equal("italic inside bold", ToggleMarks("**word**", "*", "*"), "***word***");
    Equal("bold off, italic stays", ToggleMarks("***word***", "**", "**"), "*word*");
    Equal("each line", ToggleMarks("- a\r\n- b\r\n\r\n# c", "~~", "~~"), "- ~~a~~\r\n- ~~b~~\r\n\r\n# ~~c~~");
    Equal("mixed lines all get marks", ToggleMarks("**a**\nb", "~~", "~~"), "~~**a**~~\n~~b~~");
    Equal("only marks", ToggleMarks("****", "**", "**"), "********");
    Equal("nothing", ToggleMarks("", "**", "**"), "");
    Equal("different ends", ToggleMarks("<ins>a</ins>", "<ins>", "</ins>"), "a");
    Equal("heading", RestyleLines("a\n", LineStyle::Heading2), "## a\n");
    Equal("heading off", RestyleLines("## a\n", LineStyle::Heading2), "a\n");
    Equal("heading changes level", RestyleLines("# a", LineStyle::Heading3), "### a");
    Equal("numbers", RestyleLines("- a\n\n- b\n  c", LineStyle::Numbers), "1. a\n\n2. b\n  3. c");
    Equal("tasks off", RestyleLines("- [x] a\n- [ ] b", LineStyle::Tasks), "a\nb");
    Equal("empty line", RestyleLines("", LineStyle::Bullets), "- ");
    const auto around = [](const char* line, std::size_t column, const char* open, const char* close) {
        const auto pair = MarksAround(line, column, open, close);
        return pair ? std::to_string(pair->open) + "," + std::to_string(pair->close) : std::string("none");
    };
    Equal("inside bold", around("a **b** c", 5, "**", "**"), "2,5");
    Equal("between bold words", around("**a** b **c**", 6, "**", "**"), "none");
    Equal("bold is not italic", around("**a**", 3, "*", "*"), "none");
    Equal("bold and italic", around("***a***", 3, "*", "*"), "2,4");
    Equal("a bullet is not a mark", around("* a *b*", 5, "*", "*"), "4,6");
    Equal("escaped marks", around("\\*a\\*", 3, "*", "*"), "none");
    Equal("underline", around("x <ins>y</ins>", 7, "<ins>", "</ins>"), "2,8");
    Equal("unclosed", around("**a", 2, "**", "**"), "none");
    Equal("move up", EditLines("a\r\nb", LineEdit::MoveUp, "\r\n"), "b\r\na");
    Equal("move down", EditLines("a\nb\nc\n", LineEdit::MoveDown, "\n"), "c\na\nb\n");
    Equal("duplicate without a line break", EditLines("a", LineEdit::Duplicate, "\n"), "a\na");
    Equal("sort", EditLines("b10\nB2\na", LineEdit::Sort, "\n"), "a\nB2\nb10");
    Equal("join", EditLines("a \n  b\n\nc\n", LineEdit::Join, "\n"), "a b c\n");
    Equal("trim", EditLines("a \t\nb", LineEdit::Trim, "\n"), "a\nb");
    Equal("upper case", EditLines("- stra\xC3\xA9\n", LineEdit::Upper, "\n"), "- STRA\xC3\x89\n");
    Equal("not text stays", EditLines("a\xFF", LineEdit::Upper, "\n"), "a\xFF");
    Equal("indent skips empty lines", EditLines("a\n\nb", LineEdit::Indent, "\n"), "    a\n\n    b");
    Equal("unindent", EditLines("      a\n\tb\nc", LineEdit::Outdent, "\n"), "  a\nb\nc");
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
