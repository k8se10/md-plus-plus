// What the editor adds while someone types: the indentation of a new line, the next
// mark of a list, comments. Plain text in and out, so it needs no window.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace mdpp::editor {

struct Indent {
    bool spaces = true;
    int width = 4;
    std::string One() const { return spaces ? std::string(static_cast<std::size_t>(width), ' ') : "\t"; }
    bool operator==(const Indent&) const = default;
};
// How a text is indented already, if it shows. usual fills in what does not.
std::optional<Indent> GuessIndent(std::string_view text, Indent usual);

enum class Writing { Plain, Markdown, Repeated /* Textile and MediaWiki: "** " */, BBCode, Code };

struct NextLine {
    std::string begin;      // For the start of the new line.
    bool endsList = false;  // The line above was an empty item: it goes, and the list is over.
    bool splits = false;    // What came after the caret goes one more line down,
    std::string below;      // indented like this. For Enter between { and }.
    bool operator==(const NextLine&) const = default;
};
// After Enter: above is the text before the caret's old place in its line, rest what followed it.
NextLine AfterEnter(std::string_view above, std::string_view rest, Writing writing, bool colon, const Indent& indent, bool lists);

// Puts comment marks on whole lines, or takes them off if all have them.
std::string ToggleComment(std::string_view lines, std::string_view line, std::string_view open, std::string_view close);

} // namespace mdpp::editor
