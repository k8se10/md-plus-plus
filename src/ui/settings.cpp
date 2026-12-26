#include "settings.h"

#include "../editor/text_file.h"
#include "../platform/win32.h"

#include <algorithm>
#include <cwchar>
#include <iterator>

namespace mdpp::ui {
namespace {

constexpr wchar_t kFileName[] = L"\\settings.ini";
constexpr std::size_t kMaxRecent = 15;
constexpr wchar_t kLessonKey[] = L"lesson.", kFormatKey[] = L"edit.", kToMdp[] = L"mdp", kKeep[] = L"keep";

bool SamePath(const std::wstring& a, const std::wstring& b) {
    return CompareStringOrdinal(a.c_str(), -1, b.c_str(), -1, TRUE) == CSTR_EQUAL;
}

} // namespace

Settings::Settings() : file_(platform::RoamingFolder() + kFileName) {
    const std::string bytes = editor::ReadWholeFile(file_).bytes;
    const std::wstring text = platform::ToWide(editor::Decode(bytes).utf8);
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = std::min(text.find(L'\n', begin), text.size());
        std::wstring line = text.substr(begin, end - begin);
        if (line.ends_with(L'\r')) line.pop_back(); // Edited by hand.
        begin = end + 1;
        const std::size_t equals = line.find(L'=');
        if (equals == std::wstring::npos) continue;
        const std::wstring key = line.substr(0, equals), value = line.substr(equals + 1);
        if (key == L"recent" && recent_.size() < kMaxRecent && !value.empty()) recent_.push_back(value);
        else if (key == L"wrap") wrap = value == L"1";
        else if (key == L"whitespace") whitespace = value == L"1";
        else if (key == L"guide") guide = value == L"1";
        else if (key == L"gpu") gpu = value == L"1";
        else if (key == L"history") history = value == L"1";
        else if (key == L"session") session = value == L"1";
        else if (key == L"slash") slash = value == L"1";
        else if (key == L"ai") ai = value == L"1";
        else if (key == L"pictures") pictures = value == L"1";
        else if (key == L"updates") updates = value == L"1";
        else if (key == L"tour") tour = _wtoi(value.c_str());
        else if (key == L"skip") skippedVersion = _wtoi(value.c_str());
        else if (key == L"status") versionStatus = value;
        else if (key == L"tint") tint = std::clamp(_wtoi(value.c_str()), 0, 100);
        else if (key == L"theme") theme = value == L"1" ? 1 : value == L"2" ? 2 : 0;
        else if (key == L"folder") folder = value;
        else if (key == L"spelling") spelling = value == L"1";
        else if (key == L"spellinglanguage") spellingLanguage = value;
        else if (key == L"side") side = value == L"1";
        else if (key == L"sidewidth") sideWidth = std::clamp(_wtoi(value.c_str()), 200, 900);
        else if (key == L"font") writing.font = value;
        else if (key == L"fontsize") writing.points = std::clamp(_wtoi(value.c_str()), 6, 40);
        else if (key == L"tabwidth") writing.indent.width = std::clamp(_wtoi(value.c_str()), 1, 16);
        else if (key == L"spaces") writing.indent.spaces = value == L"1";
        else if (key == L"guessindent") writing.guessIndent = value == L"1";
        else if (key == L"brackets") writing.closeBrackets = value == L"1";
        else if (key == L"lists") writing.lists = value == L"1";
        else if (key == L"key") keys.push_back(value);
        else if (key.starts_with(kLessonKey)) lessons[key.substr(std::size(kLessonKey) - 1)] = std::clamp(_wtoi(value.c_str()), 0, 1000);
        else if (key.starts_with(kFormatKey) && (value == kToMdp || value == kKeep)) toMdp[key.substr(std::size(kFormatKey) - 1)] = value == kToMdp;
        else if (key == L"maximized") maximized_ = value == L"1";
        else if (key == L"window") swscanf_s(value.c_str(), L"%ld %ld %ld %ld", &window_.left, &window_.top, &window_.right, &window_.bottom);
    }
}

void Settings::AddRecentFile(const std::wstring& path) {
    RemoveRecentFile(path);
    recent_.insert(recent_.begin(), path);
    if (recent_.size() > kMaxRecent) recent_.resize(kMaxRecent);
}

void Settings::RemoveRecentFile(const std::wstring& path) {
    std::erase_if(recent_, [&](const std::wstring& other) { return SamePath(path, other); });
}

bool Settings::RestoreWindow(HWND window, int showCommand) const {
    // Ignore a position on a monitor that is no longer there.
    if (IsRectEmpty(&window_) || !MonitorFromRect(&window_, MONITOR_DEFAULTTONULL)) return false;
    WINDOWPLACEMENT placement{sizeof placement};
    placement.rcNormalPosition = window_;
    placement.showCmd = maximized_ && showCommand == SW_SHOWNORMAL ? SW_SHOWMAXIMIZED : showCommand;
    return SetWindowPlacement(window, &placement) != 0;
}

void Settings::SaveWindow(HWND window) {
    WINDOWPLACEMENT placement{sizeof placement};
    if (!GetWindowPlacement(window, &placement)) return;
    window_ = placement.rcNormalPosition;
    maximized_ = placement.showCmd == SW_SHOWMAXIMIZED;
}

void Settings::Save() const {
    std::wstring text = L"wrap=" + std::to_wstring(wrap) + L"\nwhitespace=" + std::to_wstring(whitespace) + L"\nguide=" + std::to_wstring(guide) + L"\ngpu=" + std::to_wstring(gpu) + L"\nhistory=" + std::to_wstring(history) + L"\nsession=" + std::to_wstring(session) + L"\nai=" + std::to_wstring(ai) + L"\ntint=" + std::to_wstring(tint) + L"\ntheme=" + std::to_wstring(theme) + L"\nmaximized=" +
                        std::to_wstring(maximized_) + L"\nwindow=" + std::to_wstring(window_.left) + L" " + std::to_wstring(window_.top) +
                        L" " + std::to_wstring(window_.right) + L" " + std::to_wstring(window_.bottom) + L"\n";
    text += L"pictures=" + std::to_wstring(pictures) + L"\nupdates=" + std::to_wstring(updates) + L"\ntour=" + std::to_wstring(tour) + L"\nskip=" + std::to_wstring(skippedVersion) + L"\nstatus=" + versionStatus + L"\nslash=" + std::to_wstring(slash) + L"\n";
    text += L"font=" + writing.font + L"\nfontsize=" + std::to_wstring(writing.points) + L"\ntabwidth=" + std::to_wstring(writing.indent.width) + L"\nspaces=" + std::to_wstring(writing.indent.spaces) + L"\nguessindent=" + std::to_wstring(writing.guessIndent) + L"\nbrackets=" + std::to_wstring(writing.closeBrackets) + L"\nlists=" + std::to_wstring(writing.lists) + L"\n";
    text += L"spelling=" + std::to_wstring(spelling) + L"\nspellinglanguage=" + spellingLanguage + L"\n";
    text += L"folder=" + folder + L"\nside=" + std::to_wstring(side) + L"\nsidewidth=" + std::to_wstring(sideWidth) + L"\n";
    for (const std::wstring& change : keys) text += L"key=" + change + L"\n";
    for (const auto& [lesson, steps] : lessons) text += kLessonKey + lesson + L"=" + std::to_wstring(steps) + L"\n";
    for (const auto& [format, move] : toMdp) text += kFormatKey + format + L"=" + (move ? kToMdp : kKeep) + L"\n";
    for (const std::wstring& path : recent_) text += L"recent=" + path + L"\n";
    editor::WriteFileAtomically(file_, platform::ToUtf8(text)); // Losing settings is not worth an error box.
}

} // namespace mdpp::ui
