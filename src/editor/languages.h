// Programming languages: which files are written in one, how Lexilla reads it, its
// comments and its words. No window needed. The markup languages are in markup_colors.
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mdpp::editor {

// What a piece of code is. The theme has a colour for each.
enum class Look : unsigned char { Plain, Comment, Keyword, Type, String, Number, Directive, Name, Variable, Tag, Added, Removed, Error, Count };

struct Language {
    std::string name;  // "C++"
    std::string id;    // Other names for it, with spaces around each: " cpp c++ ". What an .mdp's type line and a #! line use.
    std::string lexer; // Lexilla's.
    std::string files; // "*.cpp;*.hpp", without capitals.
    std::string line, open, close; // Its comments. Empty: it has none of that kind.
    std::vector<std::string> words; // For the lexer, in the order it wants.
    std::vector<std::pair<std::string, std::string>> settings; // Of the lexer.
    bool colon = false; // A line that ends with : begins a block.
};

const std::vector<Language>& Languages(); // By name.
const Language* LanguageOfFile(std::string_view name); // In UTF-8, with or without its folder.
const Language* LanguageNamed(std::string_view name);  // By name or id, whatever its capitals.
const Language* LanguageOfFirstLine(std::string_view text); // From "#!/usr/bin/env python3".

// What each style of a lexer means. The ones not listed are plain.
const std::vector<std::pair<int, Look>>& LooksOf(std::string_view lexer);

// A language of the user's own, from a small file:
//     name=My game script
//     files=*.quest;*.npc
//     like=C++
//     comment=//
//     words=quest reward npc
//     types=number text
// Returns what is wrong with it, or nothing. Only call it at the start: others keep pointers.
std::string AddLanguage(std::string_view definition);

} // namespace mdpp::editor
