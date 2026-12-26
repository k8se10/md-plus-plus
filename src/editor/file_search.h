// Looks for words in all the text files of a folder. No window, and meant for a thread of
// its own.
#pragma once

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::editor {

struct FileQuery {
    std::wstring folder;
    std::string text;
    bool matchCase = false, wholeWord = false, regex = false;
    std::wstring only; // "*.md; *.txt". Empty: every file.
    bool operator==(const FileQuery&) const = default;
};

struct FileHit {
    std::size_t line = 0;            // From 0.
    std::size_t column = 0, size = 0; // In bytes of UTF-8, in that line.
    std::wstring shown;              // The line, or the part of a long one around the hit,
    std::size_t begin = 0, length = 0; // and where the hit is in it.
};

struct FileHits {
    std::wstring path;
    std::vector<FileHit> hits;
};

struct SearchTotals {
    std::size_t files = 0; // Looked at.
    std::size_t hits = 0;
    std::size_t tooLarge = 0, unreadable = 0;
    bool more = false; // It stopped after a great many.
};

bool GoodPattern(const FileQuery& query); // A regex can be wrong.
// At most most of them. Each line is searched by itself, so nothing is found across two.
std::vector<FileHit> HitsIn(std::string_view utf8, const FileQuery& query, std::size_t most);
// found gets one file at a time; stop is asked often. open: texts to use instead of what is
// on disk, by path in lower case.
SearchTotals SearchFolder(const FileQuery& query, const std::map<std::wstring, std::string>& open, const std::function<void(FileHits)>& found, const std::function<bool()>& stop);

std::wstring LowerPath(std::wstring path);
// Folders that nobody writes in by hand, such as .git and node_modules.
bool SkippedFolder(const std::wstring& name, unsigned long attributes);

} // namespace mdpp::editor
