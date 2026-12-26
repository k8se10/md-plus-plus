// Which documents were open, so the next start can bring them back. Unsaved text
// is not in here: it stays in each document's history log.
#pragma once

#include <string>
#include <vector>

#include "../editor/text_file.h"

namespace mdpp::ui {

struct SessionTab {
    std::wstring path; // Empty if never saved: then log has its text.
    std::wstring log;
    std::wstring name;
    editor::FileStamp stamp; // The file as it was, to notice changes made since.
    std::size_t caret = 0;
    double viewPosition = 0;
    bool viewing = false;
    bool current = false;
    std::vector<long long> bookmarks; // Lines, from 0.
};

std::wstring WriteSession(const std::vector<SessionTab>& tabs);
std::vector<SessionTab> ReadSession(const std::wstring& text); // Skips lines it does not understand.

} // namespace mdpp::ui
