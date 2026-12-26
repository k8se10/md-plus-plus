#include "session.h"

#include <algorithm>
#include <array>
#include <cwchar>

namespace mdpp::ui {
namespace {

constexpr wchar_t kBetween = L'|'; // Never part of a Windows file name.
constexpr wchar_t kStart[] = L"tab=", kMarks[] = L"marks="; // The bookmarks of the tab above, with spaces between them.
constexpr std::size_t kMostMarks = 10000;
constexpr std::size_t kFields = 9;

} // namespace

std::wstring WriteSession(const std::vector<SessionTab>& tabs) {
    std::wstring text;
    for (const SessionTab& tab : tabs) {
        std::wstring name = tab.name;
        for (wchar_t& c : name) if (c == kBetween || c < L' ') c = L' ';
        for (const std::wstring& field : {std::wstring(kStart) + (tab.current ? L"1" : L"0"), std::wstring(tab.viewing ? L"1" : L"0"), std::to_wstring(tab.caret),
                                          std::to_wstring(tab.viewPosition), std::to_wstring(tab.stamp.size), std::to_wstring(tab.stamp.modified), tab.log, name}) {
            text += field + kBetween;
        }
        text += tab.path + L"\n";
        if (tab.bookmarks.empty()) continue;
        text += kMarks;
        for (std::size_t i = 0; i < std::min(tab.bookmarks.size(), kMostMarks); ++i) text += std::to_wstring(tab.bookmarks[i]) + L" ";
        text += L"\n";
    }
    return text;
}

std::vector<SessionTab> ReadSession(const std::wstring& text) {
    std::vector<SessionTab> tabs;
    bool known = false; // The line above was a tab.
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = std::min(text.find(L'\n', begin), text.size());
        std::wstring line = text.substr(begin, end - begin);
        begin = end + 1;
        if (line.ends_with(L'\r')) line.pop_back();
        if (line.starts_with(kMarks) && known) {
            const wchar_t* at = line.c_str() + std::size(kMarks) - 1;
            for (wchar_t* stop = nullptr; tabs.back().bookmarks.size() < kMostMarks; at = stop) {
                const long long mark = wcstoll(at, &stop, 10);
                if (stop == at) break;
                tabs.back().bookmarks.push_back(mark);
            }
        }
        known = false;
        if (!line.starts_with(kStart)) continue;
        line.erase(0, std::size(kStart) - 1);
        std::array<std::wstring, kFields> field;
        std::size_t count = 0;
        for (std::size_t at = 0; count < kFields; ++count) {
            const std::size_t stop = count + 1 < kFields ? line.find(kBetween, at) : line.size();
            if (stop == std::wstring::npos) break;
            field[count] = line.substr(at, stop - at);
            at = stop + 1;
        }
        if (count != kFields || (field[8].empty() && field[6].empty())) continue;
        SessionTab tab;
        tab.current = field[0] == L"1";
        tab.viewing = field[1] == L"1";
        tab.caret = static_cast<std::size_t>(wcstoull(field[2].c_str(), nullptr, 10));
        tab.viewPosition = wcstod(field[3].c_str(), nullptr);
        tab.stamp = {wcstoull(field[4].c_str(), nullptr, 10), wcstoull(field[5].c_str(), nullptr, 10), true};
        tab.log = field[6];
        tab.name = field[7];
        tab.path = field[8];
        tabs.push_back(std::move(tab));
        known = true;
    }
    return tabs;
}

} // namespace mdpp::ui
