#include "history_window.h"

#include <commctrl.h>

#include <algorithm>
#include <vector>

#include "../history/diff.h"
#include "../markdown/gfm.h"
#include "../platform/win32.h"
#include "commands.h"
#include "dialog.h"

namespace mdpp::ui {
namespace {

using history::Kind;

constexpr std::int64_t kPauseMs = 30'000; // Typing without a longer pause is one version,
constexpr std::int64_t kEveryMs = 300'000; // but long stretches get one this often.
constexpr std::size_t kPreviewLimit = 60'000;

struct State {
    const history::Log& log;
    const std::wstring& name;
    const HistoryActions& actions;
    std::vector<std::size_t> versions; // Entry numbers, newest first.
    std::string then;
    std::string now;
    std::vector<history::Difference> parts; // From then to now.
};

std::wstring When(std::int64_t time) {
    ULARGE_INTEGER ticks;
    ticks.QuadPart = static_cast<ULONGLONG>(time) * 10'000 + 116'444'736'000'000'000ull; // Unix ms to FILETIME.
    const FILETIME utc{ticks.LowPart, ticks.HighPart};
    SYSTEMTIME universal, local;
    FileTimeToSystemTime(&utc, &universal);
    SystemTimeToTzSpecificLocalTime(nullptr, &universal, &local);
    wchar_t date[64] = {}, clock[64] = {};
    const auto daysAgo = [&](int days) {
        FILETIME now;
        GetSystemTimeAsFileTime(&now);
        ULARGE_INTEGER then{{now.dwLowDateTime, now.dwHighDateTime}};
        then.QuadPart -= days * 864'000'000'000ull;
        const FILETIME moved{then.LowPart, then.HighPart};
        SYSTEMTIME utcDay, day;
        FileTimeToSystemTime(&moved, &utcDay);
        SystemTimeToTzSpecificLocalTime(nullptr, &utcDay, &day);
        return day.wYear == local.wYear && day.wMonth == local.wMonth && day.wDay == local.wDay;
    };
    if (daysAgo(0)) wcscpy_s(date, L"Today");
    else if (daysAgo(1)) wcscpy_s(date, L"Yesterday");
    else GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &local, nullptr, date, ARRAYSIZE(date), nullptr);
    GetTimeFormatEx(LOCALE_NAME_USER_DEFAULT, 0, &local, nullptr, clock, ARRAYSIZE(clock));
    return std::wstring(date) + L"  " + clock;
}

std::vector<std::size_t> Versions(const history::Log& log) {
    const auto& entries = log.Entries();
    std::vector<std::size_t> shown;
    std::int64_t lastShown = entries.empty() ? 0 : entries.front().time;
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const bool last = i + 1 == entries.size();
        const Kind kind = entries[i].kind;
        if (kind == Kind::Edit && !last && entries[i + 1].kind != Kind::Discarded &&
            (entries[i + 1].kind == Kind::Saved || (entries[i + 1].time - entries[i].time < kPauseMs && entries[i].time - lastShown < kEveryMs))) {
            continue;
        }
        if (kind == Kind::Discarded) continue; // Same text as the edit before it.
        if (kind == Kind::Text && i > 0 && entries[i - 1].kind == Kind::Edit && !last && entries[i + 1].time - entries[i].time < 100) continue; // Checkpoint.
        shown.push_back(i);
        lastShown = entries[i].time;
    }
    std::ranges::reverse(shown);
    return shown;
}

std::wstring Label(const history::Entry& entry) {
    const wchar_t* what = entry.kind == Kind::Saved ? L"saved" : entry.kind == Kind::Text ? L"opened" : L"edited";
    return When(entry.time) + L"  " + what;
}

// The closest heading at or above a line, to say where a difference is.
std::wstring HeadingAbove(const std::vector<std::string_view>& lines, std::size_t line, const markdown::CodeMap& code) {
    for (std::size_t i = std::min(line + 1, lines.size()); i-- > 0;) {
        const std::size_t marks = lines[i].find_first_not_of('#');
        if (marks == 0 || marks > 6 || marks == std::string_view::npos || lines[i][marks] != ' ') continue;
        if (code.IsCode(static_cast<std::size_t>(lines[i].data() - lines[0].data()))) continue;
        std::string_view title = lines[i].substr(marks + 1);
        title = title.substr(0, title.find_first_of("\r\n"));
        return platform::ToWide(title.substr(0, 80));
    }
    return L"Line " + std::to_wstring(line + 1);
}

std::wstring Lines(std::size_t count) { return std::to_wstring(count) + (count == 1 ? L" line" : L" lines"); }

std::string Join(const std::vector<std::string_view>& lines, std::size_t begin, std::size_t end) {
    std::string text;
    for (std::size_t i = begin; i < end; ++i) text += lines[i];
    return text;
}

void SetPreview(HWND dialog, int id, std::string text, const wchar_t* empty) {
    if (text.size() > kPreviewLimit) text = text.substr(0, kPreviewLimit) + "\n...";
    std::wstring wide;
    // An edit box only breaks lines at CRLF.
    for (const std::string_view line : history::SplitLines(text)) {
        const std::size_t end = line.find_last_not_of("\r\n");
        wide += platform::ToWide(line.substr(0, end == std::string_view::npos ? 0 : end + 1)) + L"\r\n";
    }
    std::ranges::replace(wide, L'\0', L' ');
    const HWND box = GetDlgItem(dialog, id);
    SetWindowTextW(box, wide.empty() ? empty : wide.c_str());
    // A scroll bar only where there is something to scroll.
    RECT inside;
    SendMessageW(box, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&inside));
    TEXTMETRICW line{};
    const HDC dc = GetDC(box);
    const HGDIOBJ before = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(box, WM_GETFONT, 0, 0)));
    GetTextMetricsW(dc, &line);
    SelectObject(dc, before);
    ReleaseDC(box, dc);
    ShowScrollBar(box, SB_VERT, SendMessageW(box, EM_GETLINECOUNT, 0, 0) * line.tmHeight > inside.bottom - inside.top);
}

void ShowPart(HWND dialog, State& state) {
    const LRESULT chosen = SendDlgItemMessageW(dialog, kHistoryParts, LB_GETCURSEL, 0, 0);
    const bool any = chosen >= 0 && static_cast<std::size_t>(chosen) < state.parts.size();
    EnableWindow(GetDlgItem(dialog, kHistoryRestorePart), any);
    EnableWindow(GetDlgItem(dialog, kHistoryRestoreAll), !state.parts.empty());
    if (!any) {
        SetPreview(dialog, kHistoryThen, {}, L"");
        SetPreview(dialog, kHistoryNow, {}, L"");
        return;
    }
    const auto& part = state.parts[static_cast<std::size_t>(chosen)];
    SetPreview(dialog, kHistoryThen, Join(history::SplitLines(state.then), part.oldBegin, part.oldEnd), L"(nothing here then)");
    SetPreview(dialog, kHistoryNow, Join(history::SplitLines(state.now), part.newBegin, part.newEnd), L"(removed since)");
}

void ShowVersion(HWND dialog, State& state) {
    const LRESULT chosen = SendDlgItemMessageW(dialog, kHistoryVersions, LB_GETCURSEL, 0, 0);
    const HWND list = GetDlgItem(dialog, kHistoryParts);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    state.parts.clear();
    state.now = state.actions.currentText();
    const auto text = chosen < 0 ? std::nullopt : state.log.TextAt(state.versions[static_cast<std::size_t>(chosen)]);
    if (!text) {
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"This version could not be read."));
    } else {
        state.then = *text;
        const auto then = history::SplitLines(state.then), now = history::SplitLines(state.now);
        const auto code = markdown::MapCode(state.then);
        state.parts = history::Compare(then, now);
        for (const auto& part : state.parts) {
            const std::wstring label = (then.empty() ? L"Start" : HeadingAbove(then, std::min(part.oldBegin, then.size() - 1), code)) + L"   (" +
                                       Lines(part.oldEnd - part.oldBegin) + L" then, " + Lines(part.newEnd - part.newBegin) + L" now)";
            SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
        }
        if (state.parts.empty()) SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(L"Same as the document now."));
        else SendMessageW(list, LB_SETCURSEL, 0, 0);
    }
    ShowPart(dialog, state);
}

INT_PTR CALLBACK Procedure(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        auto& state = *reinterpret_cast<State*>(l);
        SetWindowTextW(dialog, (L"History of " + state.name).c_str());
        const DWORD list = WS_TABSTOP | WS_VSCROLL | WS_HSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT;
        const DWORD text = WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY;
        AddControl(dialog, WC_STATICW, L"&Versions", 0, {7, 7, 150, 10}, -1);
        const HWND versions = AddControl(dialog, WC_LISTBOXW, L"", list, {7, 18, 150, 252}, kHistoryVersions, WS_EX_CLIENTEDGE);
        AddControl(dialog, WC_STATICW, L"&Parts that differ from the document now", 0, {164, 7, 280, 10}, -1);
        AddControl(dialog, WC_LISTBOXW, L"", list, {164, 18, 309, 70}, kHistoryParts, WS_EX_CLIENTEDGE);
        AddControl(dialog, WC_STATICW, L"&Then", 0, {164, 93, 150, 10}, -1);
        AddControl(dialog, WC_EDITW, L"", text, {164, 104, 151, 166}, kHistoryThen, WS_EX_CLIENTEDGE);
        AddControl(dialog, WC_STATICW, L"&Now", 0, {322, 93, 150, 10}, -1);
        AddControl(dialog, WC_EDITW, L"", text, {322, 104, 151, 166}, kHistoryNow, WS_EX_CLIENTEDGE);
        AddControl(dialog, WC_BUTTONW, L"&Restore This Part", WS_TABSTOP | BS_DEFPUSHBUTTON, {222, 277, 84, 15}, kHistoryRestorePart);
        AddControl(dialog, WC_BUTTONW, L"Restore &Everything", WS_TABSTOP, {312, 277, 84, 15}, kHistoryRestoreAll);
        AddControl(dialog, WC_BUTTONW, L"Close", WS_TABSTOP, {402, 277, 71, 15}, IDCANCEL);
        for (const std::size_t i : state.versions) {
            SendMessageW(versions, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(Label(state.log.Entries()[i]).c_str()));
        }
        SendMessageW(versions, LB_SETCURSEL, 0, 0);
        ShowVersion(dialog, state);
        SetFocus(versions);
        return FALSE;
    }
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message != WM_COMMAND || !state) return FALSE;
    switch (LOWORD(w)) {
    case kHistoryVersions:
        if (HIWORD(w) == LBN_SELCHANGE) ShowVersion(dialog, *state);
        return TRUE;
    case kHistoryParts:
        if (HIWORD(w) == LBN_SELCHANGE) ShowPart(dialog, *state);
        return TRUE;
    case kHistoryRestorePart: {
        const auto chosen = static_cast<std::size_t>(SendDlgItemMessageW(dialog, kHistoryParts, LB_GETCURSEL, 0, 0));
        if (chosen >= state->parts.size()) return TRUE;
        const auto part = state->parts[chosen];
        state->actions.replaceLines(part.newBegin, part.newEnd, Join(history::SplitLines(state->then), part.oldBegin, part.oldEnd));
        ShowVersion(dialog, *state);
        return TRUE;
    }
    case kHistoryRestoreAll:
        state->actions.replaceLines(0, history::SplitLines(state->now).size(), state->then);
        ShowVersion(dialog, *state);
        return TRUE;
    case IDCANCEL:
        EndDialog(dialog, 0);
        return TRUE;
    default: return FALSE;
    }
}

} // namespace

void ShowHistory(HWND parent, HINSTANCE instance, const history::Log& log, const std::wstring& name, const HistoryActions& actions) {
    State state{log, name, actions, Versions(log), {}, {}, {}};
    Dialog(L"History", 480, 299).Run(instance, parent, Procedure, &state);
}

} // namespace mdpp::ui
