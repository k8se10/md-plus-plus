#include "side_bar.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <windowsx.h>

#include <algorithm>
#include <filesystem>
#include <utility>

#include "../platform/win32.h"
#include "background.h"
#include "commands.h"
#include "dialog.h"
#include "field.h"
#include "glass.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusSideBar";
constexpr int kPad = 8, kLine = 28, kRow = 26, kStep = 14, kEdge = 5; // At 96 DPI.
constexpr UINT kFoundMessage = WM_APP + 1, kChangedMessage = WM_APP + 2;
constexpr UINT_PTR kTypedTimer = 1, kChangedTimer = 2;
constexpr UINT kTypedDelayMs = 350, kChangedDelayMs = 400;
constexpr ULONGLONG kBatchMs = 100;
constexpr std::size_t kMostInFolder = 5000;
constexpr int kDeepest = 64;

std::wstring TextOf(HWND window) {
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(window)), L'\0');
    GetWindowTextW(window, text.data(), static_cast<int>(text.size()) + 1);
    return text;
}

std::wstring NameOf(const std::wstring& path) { return std::filesystem::path(path).filename().wstring(); }

std::wstring Counted(std::size_t count, const wchar_t* one, const wchar_t* many) { return std::to_wstring(count) + L" " + (count == 1 ? one : many); }

} // namespace

struct SideBar::Batch {
    std::vector<editor::FileHits> files;
    bool done = false;
    editor::SearchTotals totals;
};

// Tells the bar once when something in the folder came, went or got another name.
class SideBar::Watch {
public:
    Watch(const std::wstring& folder, HWND window) {
        change_ = FindFirstChangeNotificationW(folder.c_str(), TRUE, FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME);
        if (change_ == INVALID_HANDLE_VALUE) return;
        RegisterWaitForSingleObject(&wait_, change_, [](void* to, BOOLEAN) { PostMessageW(static_cast<HWND>(to), kChangedMessage, 0, 0); }, window, INFINITE, WT_EXECUTEONLYONCE);
    }
    ~Watch() {
        if (wait_) UnregisterWaitEx(wait_, INVALID_HANDLE_VALUE);
        if (change_ != INVALID_HANDLE_VALUE) FindCloseChangeNotification(change_);
    }
    Watch(const Watch&) = delete;
    Watch& operator=(const Watch&) = delete;

private:
    HANDLE change_ = INVALID_HANDLE_VALUE, wait_ = nullptr;
};

SideBar::SideBar() = default;
SideBar::~SideBar() = default;

bool SideBar::Create(HWND parent, HINSTANCE instance, Events events) {
    events_ = std::move(events);
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    window_ = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, L"Side bar", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr, instance, this);
    if (!window_) return false;
    const auto add = [&](const wchar_t* type, const wchar_t* text, DWORD style, int id) {
        return CreateWindowExW(0, type, text, WS_CHILD | style, 0, 0, 0, 0, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), instance, nullptr);
    };
    filesTab_ = add(WC_BUTTONW, L"Files", WS_VISIBLE | WS_TABSTOP | BS_CHECKBOX, kSideFilesTab);
    searchTab_ = add(WC_BUTTONW, L"Search", WS_VISIBLE | WS_TABSTOP | BS_CHECKBOX, kSideSearchTab);
    outlineTab_ = add(WC_BUTTONW, L"Outline", WS_VISIBLE | WS_TABSTOP | BS_CHECKBOX, kSideOutlineTab);
    close_ = add(WC_BUTTONW, L"Close", WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON, kSideClose);
    folderButton_ = add(WC_BUTTONW, L"Open a folder...", WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON | BS_NOTIFY, kSideFolder);
    text_ = add(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kSideText);
    constexpr const wchar_t* kOptions[] = {L"Case", L"Word", L"Regex"};
    for (int i = 0; i < 3; ++i) options_[i] = add(WC_BUTTONW, kOptions[i], WS_TABSTOP | BS_AUTOCHECKBOX, kSideCase + i);
    only_ = add(WC_EDITW, L"", WS_TABSTOP | ES_AUTOHSCROLL, kSideOnly);
    status_ = add(WC_STATICW, L"", SS_LEFT | SS_CENTERIMAGE | SS_NOPREFIX, kSideStatus);
    constexpr DWORD kList = WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_OWNERDRAWFIXED | LBS_HASSTRINGS | LBS_NOINTEGRALHEIGHT;
    files_ = add(WC_LISTBOXW, L"Files", WS_VISIBLE | kList, kSideFiles);
    results_ = add(WC_LISTBOXW, L"Places found", kList, kSideResults);
    headingsList_ = add(WC_LISTBOXW, L"Outline", kList, kSideOutline);
    SendMessageW(text_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Find in all files"));
    SendMessageW(only_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(L"Only in, such as *.md"));
    for (const HWND edit : {text_, only_}) KeepSolid(edit), DressField(edit);
    for (const HWND list : {files_, results_, headingsList_}) SetWindowSubclass(list, List, 1, reinterpret_cast<DWORD_PTR>(this));
    DrawLabel(status_);
    return true;
}

void SideBar::SetFonts(const Fonts* fonts, UINT dpi) {
    fonts_ = fonts;
    dpi_ = dpi;
    for (HWND child = GetWindow(window_, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT)) {
        SendMessageW(child, WM_SETFONT, reinterpret_cast<WPARAM>((child == status_ ? fonts->caption : fonts->text).get()), TRUE);
        ThemeControl(child);
    }
    for (const HWND list : {files_, results_, headingsList_}) SendMessageW(list, LB_SETITEMHEIGHT, 0, Scale(kRow));
    Arrange();
}

void SideBar::Arrange() {
    RECT client;
    GetClientRect(window_, &client);
    const int left = Scale(kPad), right = client.right - Scale(kPad), gap = Scale(6), line = Scale(kLine), wide = std::max(0, right - left);
    const int last = Scale(56), tab = std::min(Scale(72), std::max(0, (wide - last - 3 * gap) / 3));
    int y = Scale(kPad);
    MoveWindow(filesTab_, left, y, tab, line, TRUE);
    MoveWindow(searchTab_, left + tab + gap, y, tab, line, TRUE);
    MoveWindow(outlineTab_, left + 2 * (tab + gap), y, tab, line, TRUE);
    MoveWindow(close_, right - last, y, last, line, TRUE);
    y += line + gap;
    const int listRight = client.right - Scale(kEdge), listLeft = Scale(2);
    MoveWindow(headingsList_, listLeft, y, std::max(0, listRight - listLeft), std::max(0, static_cast<int>(client.bottom) - y), TRUE);
    MoveWindow(folderButton_, left, y, wide, line, TRUE);
    y += line + gap;
    MoveWindow(files_, listLeft, y, std::max(0, listRight - listLeft), std::max(0, static_cast<int>(client.bottom) - y), TRUE);
    MoveWindow(text_, left, y, wide, line, TRUE);
    y += line + gap;
    const int third = (wide - 2 * gap) / 3;
    for (int i = 0; i < 3; ++i) MoveWindow(options_[i], left + i * (third + gap), y, third, line, TRUE);
    y += line + gap;
    MoveWindow(only_, left, y, wide, line, TRUE);
    y += line + gap;
    MoveWindow(status_, left, y, wide, Scale(20), TRUE);
    y += Scale(24);
    MoveWindow(results_, listLeft, y, std::max(0, listRight - listLeft), std::max(0, static_cast<int>(client.bottom) - y), TRUE);
    InvalidateRect(window_, nullptr, FALSE);
}

void SideBar::Show(Page page, bool focus) {
    page_ = page;
    const auto tab = [&](HWND button, Page of) { Button_SetCheck(button, page == of ? BST_CHECKED : BST_UNCHECKED); };
    const auto show = [&](HWND control, bool shown) { ShowWindow(control, shown ? SW_SHOWNA : SW_HIDE); };
    tab(filesTab_, Page::Files), tab(searchTab_, Page::Search), tab(outlineTab_, Page::Outline);
    show(files_, page == Page::Files);
    show(headingsList_, page == Page::Outline);
    show(folderButton_, page != Page::Outline);
    for (const HWND each : {text_, options_[0], options_[1], options_[2], only_, status_, results_}) show(each, page == Page::Search);
    events_.turned();
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
    if (!focus) return;
    if (page == Page::Files) return (void)SetFocus(folder_.empty() ? folderButton_ : files_);
    if (page == Page::Outline) return (void)SetFocus(headingsList_);
    SetFocus(text_);
    SendMessageW(text_, EM_SETSEL, 0, -1);
}

// --- Files ----------------------------------------------------------------

void SideBar::SetFolder(const std::wstring& folder) {
    if (folder == folder_) return Refresh();
    folder_ = folder;
    rows_.clear();
    const std::wstring name = NameOf(folder); // A whole drive has none.
    std::wstring label;
    for (const wchar_t c : folder.empty() ? L"Open a folder..." : name.empty() ? folder : name) label += c == L'&' ? L"&&" : std::wstring(1, c);
    SetWindowTextW(folderButton_, label.c_str());
    if (!folder.empty()) ReadFolder(folder, 0, {});
    FillFiles({});
    watch_ = folder.empty() ? nullptr : std::make_unique<Watch>(folder, window_);
    if (GetWindowTextLengthW(text_) > 0) StartSearch();
}

void SideBar::ReadFolder(const std::wstring& folder, int depth, const std::set<std::wstring>& open) {
    std::vector<Row> folders, files;
    WIN32_FIND_DATAW data;
    const HANDLE find = FindFirstFileExW((folder + (folder.ends_with(L'\\') ? L"*" : L"\\*")).c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
    if (find == INVALID_HANDLE_VALUE) return;
    do {
        Row row{data.cFileName, folder + (folder.ends_with(L'\\') ? L"" : L"\\") + data.cFileName, depth, (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0, false};
        if (row.name == L"." || row.name == L".." || data.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM) || row.name == L".git") continue;
        (row.folder ? folders : files).push_back(std::move(row));
    } while (folders.size() + files.size() < kMostInFolder && FindNextFileW(find, &data));
    FindClose(find);
    for (std::vector<Row>* const part : {&folders, &files}) {
        std::ranges::sort(*part, [](const Row& a, const Row& b) { return StrCmpLogicalW(a.name.c_str(), b.name.c_str()) < 0; });
        for (Row& row : *part) {
            row.open = row.folder && depth < kDeepest && open.contains(editor::LowerPath(row.path));
            const bool more = row.open;
            const std::wstring path = row.path;
            rows_.push_back(std::move(row));
            if (more) ReadFolder(path, depth + 1, open);
        }
    }
}

void SideBar::FillFiles(const std::wstring& select) {
    const LRESULT top = SendMessageW(files_, LB_GETTOPINDEX, 0, 0);
    SendMessageW(files_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(files_, LB_RESETCONTENT, 0, 0);
    LRESULT chosen = -1;
    for (const Row& row : rows_) {
        // For screen readers, which see only this.
        const LRESULT at = SendMessageW(files_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((row.name + (!row.folder ? L"" : row.open ? L", open folder" : L", folder")).c_str()));
        if (!select.empty() && row.path == select) chosen = at;
    }
    SendMessageW(files_, LB_SETTOPINDEX, static_cast<WPARAM>(top), 0);
    SendMessageW(files_, LB_SETCURSEL, static_cast<WPARAM>(chosen), 0);
    SendMessageW(files_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(files_, nullptr, TRUE);
}

void SideBar::Refresh() {
    if (folder_.empty()) return;
    std::set<std::wstring> open;
    for (const Row& row : rows_) if (row.open) open.insert(editor::LowerPath(row.path));
    const auto before = std::exchange(rows_, {});
    ReadFolder(folder_, 0, open);
    if (std::ranges::equal(before, rows_, [](const Row& a, const Row& b) { return a.path == b.path && a.folder == b.folder && a.open == b.open; })) return;
    const LRESULT chosen = SendMessageW(files_, LB_GETCURSEL, 0, 0);
    FillFiles(chosen >= 0 && static_cast<std::size_t>(chosen) < before.size() ? before[static_cast<std::size_t>(chosen)].path : std::wstring());
}

void SideBar::Mark(const std::wstring& path) {
    if (path == marked_) return;
    marked_ = path;
    InvalidateRect(files_, nullptr, FALSE);
}

void SideBar::Toggle(int index) {
    Row& row = rows_[static_cast<std::size_t>(index)];
    const std::wstring path = row.path;
    std::set<std::wstring> open;
    for (const Row& each : rows_) if (each.open) open.insert(editor::LowerPath(each.path));
    if (row.open) open.erase(editor::LowerPath(path));
    else open.insert(editor::LowerPath(path));
    rows_.clear();
    ReadFolder(folder_, 0, open);
    FillFiles(path);
}

void SideBar::Activate(HWND list, int index) {
    if (index < 0) return;
    const auto at = static_cast<std::size_t>(index);
    if (list == files_) {
        if (at >= rows_.size()) return;
        if (rows_[at].folder) return Toggle(index);
        events_.open(std::wstring(rows_[at].path)); // A copy: opening can change the rows.
        return;
    }
    if (list == headingsList_) {
        if (at < headings_.size()) events_.goTo(at);
        return;
    }
    if (at >= places_.size()) return;
    const Place place = places_[at];
    const editor::FileHits& file = found_[place.file];
    events_.openHit(std::wstring(file.path), editor::FileHit(file.hits[place.isFile ? 0 : place.hit]));
}

void SideBar::OpenMenu(HWND list, POINT at, bool fromKeyboard) {
    int index = static_cast<int>(SendMessageW(list, LB_GETCURSEL, 0, 0));
    if (fromKeyboard) {
        RECT box{};
        SendMessageW(list, LB_GETITEMRECT, static_cast<WPARAM>(std::max(0, index)), reinterpret_cast<LPARAM>(&box));
        at = {box.left + Scale(24), box.bottom};
        ClientToScreen(list, &at);
    } else {
        POINT inside = at;
        ScreenToClient(list, &inside);
        const LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, MAKELPARAM(inside.x, inside.y));
        index = HIWORD(hit) ? -1 : LOWORD(hit);
        SendMessageW(list, LB_SETCURSEL, static_cast<WPARAM>(index), 0);
    }
    const auto row = static_cast<std::size_t>(index);
    if (index < 0 || row >= (list == files_ ? rows_.size() : places_.size())) return;
    const std::wstring path = list == files_ ? rows_[row].path : found_[places_[row].file].path;
    constexpr int kOpenIt = 1, kExplorer = 2, kCopyPath = 3;
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kOpenIt, L"&Open");
    AppendMenuW(menu, MF_STRING, kExplorer, L"&Show in File Explorer");
    AppendMenuW(menu, MF_STRING, kCopyPath, L"&Copy Its Path");
    const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (chosen == kOpenIt) return Activate(list, index);
    if (chosen == kCopyPath) return platform::CopyText(window_, path);
    if (chosen == kExplorer) platform::ShowInExplorer(path);
}

// --- Outline --------------------------------------------------------------

void SideBar::SetOutline(std::vector<editor::Heading> headings) {
    const bool same = std::ranges::equal(headings, headings_, [](const auto& a, const auto& b) { return a.level == b.level && a.title == b.title; });
    headings_ = std::move(headings);
    if (same) return;
    const LRESULT top = SendMessageW(headingsList_, LB_GETTOPINDEX, 0, 0), chosen = SendMessageW(headingsList_, LB_GETCURSEL, 0, 0);
    SendMessageW(headingsList_, WM_SETREDRAW, FALSE, 0);
    SendMessageW(headingsList_, LB_RESETCONTENT, 0, 0);
    for (const editor::Heading& each : headings_) SendMessageW(headingsList_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((platform::ToWide(each.title) + L", level " + std::to_wstring(each.level)).c_str()));
    SendMessageW(headingsList_, LB_SETCURSEL, static_cast<WPARAM>(chosen), 0);
    SendMessageW(headingsList_, LB_SETTOPINDEX, static_cast<WPARAM>(top), 0);
    SendMessageW(headingsList_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(headingsList_, nullptr, TRUE);
}

void SideBar::MarkHeading(int index) {
    if (index == heading_) return;
    heading_ = index;
    InvalidateRect(headingsList_, nullptr, FALSE);
}

void SideBar::DrawHeading(const DRAWITEMSTRUCT& item) {
    const Theme& theme = CurrentTheme();
    Painter painter(item.hDC, item.rcItem, headingsList_);
    painter.Fill(item.rcItem, theme.bar);
    if (item.itemID >= headings_.size()) return;
    const editor::Heading& heading = headings_[item.itemID];
    int least = 6; // A document can begin below the first level.
    for (const editor::Heading& each : headings_) least = std::min(least, each.level);
    const bool chosen = item.itemState & ODS_SELECTED && GetFocus() == headingsList_, here = static_cast<int>(item.itemID) == heading_, main = heading.level == least;
    const RECT box{item.rcItem.left + Scale(3), item.rcItem.top + 1, item.rcItem.right - Scale(3), item.rcItem.bottom - 1};
    const COLORREF back = here ? theme.accentSoft : chosen ? theme.hover : theme.bar;
    if (chosen || here) painter.Round(box, Scale(5), back, chosen ? theme.accent : back, true);
    painter.Text(platform::ToWide(heading.title), {box.left + Scale(10 + kStep * (heading.level - least)), box.top, box.right - Scale(4), box.bottom}, main ? fonts_->strong.get() : fonts_->text.get(),
                 here ? theme.accent : main ? theme.text : Mix(theme.text, theme.bar, 80), DT_LEFT | DT_NOPREFIX);
}

// --- Search ---------------------------------------------------------------

void SideBar::SearchFor(const std::wstring& text) {
    SetWindowTextW(text_, text.c_str());
    StartSearch();
}

void SideBar::StopSearch() {
    KillTimer(window_, kTypedTimer);
    if (stop_) *stop_ = true;
    stop_.reset();
    ++job_;
}

void SideBar::Close() {
    StopSearch();
    watch_.reset();
    MSG pending;
    while (PeekMessageW(&pending, window_, kFoundMessage, kFoundMessage, PM_REMOVE)) delete reinterpret_cast<Batch*>(pending.lParam);
}

void SideBar::Say(const std::wstring& text) {
    if (TextOf(status_) != text) SetWindowTextW(status_, text.c_str());
}

void SideBar::StartSearch() {
    StopSearch();
    const auto checked = [&](int i) { return Button_GetCheck(options_[i]) == BST_CHECKED; };
    query_ = {folder_, platform::ToUtf8(TextOf(text_)), checked(0), checked(1), checked(2), TextOf(only_)};
    found_.clear();
    places_.clear();
    SendMessageW(results_, LB_RESETCONTENT, 0, 0);
    if (folder_.empty()) return Say(L"Open a folder to search in it.");
    if (query_.text.empty()) return Say({});
    if (!editor::GoodPattern(query_)) return Say(L"That regex is not valid.");
    Say(L"Searching...");
    stop_ = std::make_shared<std::atomic<bool>>(false);
    InBackground([query = query_, open = events_.unsaved(), stop = stop_, window = window_, job = job_] {
        auto batch = std::make_unique<Batch>();
        ULONGLONG last = GetTickCount64();
        const auto send = [&] {
            if (PostMessageW(window, kFoundMessage, job, reinterpret_cast<LPARAM>(batch.get()))) (void)batch.release();
            batch = std::make_unique<Batch>();
            last = GetTickCount64();
        };
        try {
            const editor::SearchTotals totals = editor::SearchFolder(query, open, [&](editor::FileHits file) {
                batch->files.push_back(std::move(file));
                if (GetTickCount64() - last > kBatchMs) send();
            }, [&] { return stop->load(); });
            batch->totals = totals;
        } catch (const std::exception&) { // No memory left, or a regex too hard for one of the lines: what was found stays.
            batch->totals.more = true;
        }
        batch->done = true;
        send();
    });
}

void SideBar::Take(Batch& batch) {
    SendMessageW(results_, WM_SETREDRAW, FALSE, 0);
    for (editor::FileHits& file : batch.files) {
        const std::size_t number = found_.size();
        places_.push_back({number, 0, true});
        SendMessageW(results_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((NameOf(file.path) + L", " + Counted(file.hits.size(), L"place", L"places")).c_str()));
        for (std::size_t i = 0; i < file.hits.size(); ++i) {
            places_.push_back({number, i, false});
            SendMessageW(results_, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>((std::to_wstring(file.hits[i].line + 1) + L": " + file.hits[i].shown).c_str()));
        }
        found_.push_back(std::move(file));
    }
    SendMessageW(results_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(results_, nullptr, TRUE);
    const std::size_t hits = places_.size() - found_.size();
    std::wstring said = Counted(hits, L"place", L"places") + L" in " + Counted(found_.size(), L"file", L"files");
    if (!batch.done) return Say(said + L"...");
    stop_.reset();
    if (hits == 0) said = L"Nothing found in " + Counted(batch.totals.files, L"file", L"files");
    if (batch.totals.more) said += L". There are more";
    if (batch.totals.tooLarge) said += L". Left out: " + std::to_wstring(batch.totals.tooLarge) + L" over 20 MB";
    if (batch.totals.unreadable) said += L". Not readable: " + std::to_wstring(batch.totals.unreadable);
    Say(said);
}

bool SideBar::Step(bool forward) {
    if (places_.empty()) return false;
    const int count = static_cast<int>(places_.size());
    int at = static_cast<int>(SendMessageW(results_, LB_GETCURSEL, 0, 0));
    if (at < 0 && !forward) at = 0;
    do {
        at = (at + (forward ? 1 : -1) + count) % count;
    } while (places_[static_cast<std::size_t>(at)].isFile);
    SendMessageW(results_, LB_SETCURSEL, static_cast<WPARAM>(at), 0);
    Activate(results_, at);
    return true;
}

// --- Keys, mouse and drawing ----------------------------------------------

bool SideBar::Key(const MSG& message) {
    if (message.message != WM_KEYDOWN || !IsChild(window_, message.hwnd) || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0) return false;
    const bool list = message.hwnd == files_ || message.hwnd == results_ || message.hwnd == headingsList_;
    const int at = list ? static_cast<int>(SendMessageW(message.hwnd, LB_GETCURSEL, 0, 0)) : -1;
    switch (message.wParam) {
    case VK_ESCAPE: events_.leave(); return true;
    case VK_F5: Refresh(); if (page_ == Page::Search) StartSearch(); return true;
    case VK_RETURN:
        if (list) return Activate(message.hwnd, at), true;
        if (message.hwnd != text_ && message.hwnd != only_) return SendMessageW(message.hwnd, BM_CLICK, 0, 0), true;
        if (stop_ || places_.empty() || query_.text != platform::ToUtf8(TextOf(text_)) || query_.only != TextOf(only_)) StartSearch();
        else Step(true);
        return true;
    case VK_DOWN:
        if (message.hwnd != text_ && message.hwnd != only_) return false;
        SetFocus(results_);
        if (!places_.empty() && SendMessageW(results_, LB_GETCURSEL, 0, 0) < 0) SendMessageW(results_, LB_SETCURSEL, 0, 0);
        return true;
    case VK_RIGHT:
    case VK_LEFT: {
        if (message.hwnd != files_ || at < 0) return message.hwnd == files_;
        const Row& row = rows_[static_cast<std::size_t>(at)];
        if (row.folder && row.open != (message.wParam == VK_RIGHT)) return Toggle(at), true;
        if (message.wParam == VK_RIGHT) return true;
        for (int above = at - 1; above >= 0; --above) { // To the folder it is in.
            if (rows_[static_cast<std::size_t>(above)].depth < row.depth) return SendMessageW(files_, LB_SETCURSEL, static_cast<WPARAM>(above), 0), true;
        }
        return true;
    }
    default: return false;
    }
}

void SideBar::DrawRow(const DRAWITEMSTRUCT& item) {
    const Theme& theme = CurrentTheme();
    Painter painter(item.hDC, item.rcItem, files_);
    painter.Fill(item.rcItem, theme.bar);
    if (item.itemID >= rows_.size()) return;
    const Row& row = rows_[item.itemID];
    const bool chosen = item.itemState & ODS_SELECTED, focused = GetFocus() == files_, here = !row.folder && CompareStringOrdinal(row.path.c_str(), -1, marked_.c_str(), -1, TRUE) == CSTR_EQUAL;
    const RECT box{item.rcItem.left + Scale(3), item.rcItem.top + 1, item.rcItem.right - Scale(3), item.rcItem.bottom - 1};
    const COLORREF back = here ? theme.accentSoft : chosen ? theme.hover : theme.bar;
    if (chosen || here) painter.Round(box, Scale(5), back, chosen && focused ? theme.accent : back, true);
    int x = box.left + Scale(4 + kStep * row.depth);
    if (row.folder) painter.Text(row.open ? L"\x25BE" : L"\x25B8", {x, box.top, x + Scale(12), box.bottom}, fonts_->text.get(), theme.muted, DT_CENTER | DT_NOPREFIX);
    x += Scale(14);
    const bool document = !row.folder && PathMatchSpecW(row.name.c_str(), L"*.mdp;*.md;*.markdown");
    const COLORREF ink = row.folder ? theme.Of(Tint::File) : document ? theme.accent : theme.muted;
    painter.Symbol(row.folder ? Icon::File : document ? Icon::Document : Icon::Page, {x, box.top, x + Scale(18), box.bottom}, Scale(16), ink, Mix(ink, back, 25), back);
    x += Scale(23);
    painter.Text(row.name, {x, box.top, box.right - Scale(4), box.bottom}, here ? fonts_->strong.get() : fonts_->text.get(), here ? theme.accent : theme.text, DT_LEFT | DT_NOPREFIX);
}

void SideBar::DrawPlace(const DRAWITEMSTRUCT& item) {
    const Theme& theme = CurrentTheme();
    Painter painter(item.hDC, item.rcItem, results_);
    painter.Fill(item.rcItem, theme.bar);
    if (item.itemID >= places_.size()) return;
    const Place& place = places_[item.itemID];
    const editor::FileHits& file = found_[place.file];
    const bool chosen = item.itemState & ODS_SELECTED, focused = GetFocus() == results_;
    const RECT box{item.rcItem.left + Scale(3), item.rcItem.top + 1, item.rcItem.right - Scale(3), item.rcItem.bottom - 1};
    const COLORREF back = chosen ? theme.accentSoft : theme.bar;
    if (chosen) painter.Round(box, Scale(5), back, focused ? theme.accent : back, true);
    int x = box.left + Scale(6);
    const int right = box.right - Scale(6);
    if (place.isFile) {
        const std::wstring name = NameOf(file.path), count = std::to_wstring(file.hits.size());
        std::wstring folder = std::filesystem::path(file.path).parent_path().wstring();
        folder = folder.size() > folder_.size() ? folder.substr(folder_.size() + (folder_.ends_with(L'\\') ? 0 : 1)) : std::wstring();
        const int counted = painter.Width(count, fonts_->caption.get());
        painter.Text(count, {right - counted - 2, box.top, right, box.bottom}, fonts_->caption.get(), theme.muted, DT_RIGHT | DT_NOPREFIX);
        const int wide = std::min(painter.Width(name, fonts_->strong.get()) + 2, right - counted - Scale(8) - x);
        painter.Text(name, {x, box.top, x + wide, box.bottom}, fonts_->strong.get(), theme.text, DT_LEFT | DT_NOPREFIX);
        x += wide + Scale(8);
        if (right - counted - Scale(8) - x > Scale(20)) painter.Text(folder, {x, box.top, right - counted - Scale(8), box.bottom}, fonts_->caption.get(), theme.muted, DT_LEFT | DT_NOPREFIX | DT_PATH_ELLIPSIS);
        return;
    }
    const editor::FileHit& hit = file.hits[place.hit];
    const std::wstring line = std::to_wstring(hit.line + 1);
    painter.Text(line, {x, box.top, x + Scale(36), box.bottom}, fonts_->caption.get(), theme.muted, DT_RIGHT | DT_NOPREFIX);
    x += Scale(44);
    // The hit must be in sight, whatever stands before it.
    const HFONT font = fonts_->text.get();
    const std::wstring_view shown = hit.shown, words = shown.substr(hit.begin, hit.length);
    std::wstring_view before = shown.substr(0, hit.begin);
    bool cut = false;
    while (before.size() > 1 && painter.Width(before, font) > (right - x) / 3) before.remove_prefix(std::min<std::size_t>(before.size(), 3)), cut = true;
    const auto part = [&](std::wstring_view text, COLORREF ink) {
        const int wide = std::min(painter.Width(text, font), std::max(0, right - x));
        if (wide > 0) painter.Text(text, {x, box.top, x + wide + 1, box.bottom}, font, ink, DT_LEFT | DT_NOPREFIX);
        x += wide;
    };
    part((cut ? L"\x2026" : L"") + std::wstring(before), theme.muted);
    if (const int wide = std::min(painter.Width(words, font), std::max(0, right - x)); wide > 0) painter.Fill({x, box.top + Scale(3), x + wide + 1, box.bottom - Scale(3)}, Mix(theme.editor.question, back, 35));
    part(words, theme.text);
    part(shown.substr(hit.begin + hit.length), theme.muted);
}

void SideBar::Paint(HDC dc) {
    RECT client;
    GetClientRect(window_, &client);
    Painter painter(dc, client);
    painter.Fill(client, CurrentTheme().bar);
    painter.Fill({client.right - 1, 0, client.right, client.bottom}, CurrentTheme().line);
}

LRESULT CALLBACK SideBar::List(HWND list, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR given) {
    auto& self = *reinterpret_cast<SideBar*>(given);
    if (message == WM_NCDESTROY) RemoveWindowSubclass(list, List, id);
    if (message == WM_ERASEBKGND) { // Only below the last row; the rows draw all of theirs.
        RECT area, last{};
        GetClientRect(list, &area);
        if (const LRESULT count = SendMessageW(list, LB_GETCOUNT, 0, 0); count > 0 && SendMessageW(list, LB_GETITEMRECT, static_cast<WPARAM>(count - 1), reinterpret_cast<LPARAM>(&last)) != LB_ERR) area.top = std::max(0L, last.bottom);
        if (area.top < area.bottom) Painter(reinterpret_cast<HDC>(w), area, list).Fill(area, CurrentTheme().bar);
        return 1;
    }
    if (message == WM_LBUTTONUP) {
        const LRESULT result = DefSubclassProc(list, message, w, l);
        const LRESULT hit = SendMessageW(list, LB_ITEMFROMPOINT, 0, l);
        if (!HIWORD(hit) && LOWORD(hit) == SendMessageW(list, LB_GETCURSEL, 0, 0)) self.Activate(list, LOWORD(hit));
        return result;
    }
    if (message == WM_SETFOCUS || message == WM_KILLFOCUS) InvalidateRect(list, nullptr, FALSE);
    return DefSubclassProc(list, message, w, l);
}

LRESULT SideBar::Handle(UINT message, WPARAM w, LPARAM l) {
    if (const auto brush = ColorControls(message, w, l)) return *brush;
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: if (fonts_) Arrange(); return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(BeginPaint(window_, &paint));
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_MEASUREITEM: reinterpret_cast<MEASUREITEMSTRUCT*>(l)->itemHeight = static_cast<UINT>(Scale(kRow)); return TRUE;
    case WM_DRAWITEM: {
        const auto& item = *reinterpret_cast<const DRAWITEMSTRUCT*>(l);
        if (item.CtlType != ODT_LISTBOX) break;
        if (!fonts_) return TRUE;
        if (item.hwndItem == files_) DrawRow(item);
        else if (item.hwndItem == headingsList_) DrawHeading(item);
        else DrawPlace(item);
        return TRUE;
    }
    case WM_NOTIFY:
        if (const auto done = DrawButton(*reinterpret_cast<const NMHDR*>(l))) return *done;
        break;
    case WM_COMMAND:
        switch (LOWORD(w)) {
        case kSideFilesTab: if (HIWORD(w) == BN_CLICKED) Show(Page::Files, true); break;
        case kSideSearchTab: if (HIWORD(w) == BN_CLICKED) Show(Page::Search, true); break;
        case kSideOutlineTab: if (HIWORD(w) == BN_CLICKED) Show(Page::Outline, true); break;
        case kSideClose: if (HIWORD(w) == BN_CLICKED) events_.close(); break;
        case kSideFolder: if (HIWORD(w) == BN_CLICKED) events_.chooseFolder(); break;
        case kSideText: case kSideOnly: if (HIWORD(w) == EN_CHANGE) SetTimer(window_, kTypedTimer, kTypedDelayMs, nullptr); break;
        case kSideCase: case kSideWord: case kSideRegex: if (HIWORD(w) == BN_CLICKED) StartSearch(); break;
        default: break;
        }
        return 0;
    case WM_TIMER:
        KillTimer(window_, w);
        if (w == kTypedTimer) {
            StartSearch();
        } else if (w == kChangedTimer && !folder_.empty()) {
            watch_.reset();
            watch_ = std::make_unique<Watch>(folder_, window_); // First, so that nothing is missed.
            Refresh();
        }
        return 0;
    case kChangedMessage: SetTimer(window_, kChangedTimer, kChangedDelayMs, nullptr); return 0;
    case kFoundMessage: {
        const std::unique_ptr<Batch> batch(reinterpret_cast<Batch*>(l));
        if (w == job_) Take(*batch);
        return 0;
    }
    case WM_CONTEXTMENU:
        if (const HWND from = reinterpret_cast<HWND>(w); from == files_ || from == results_) {
            const POINT at{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
            OpenMenu(from, at, at.x == -1 && at.y == -1);
            return 0;
        }
        break;
    case WM_SETCURSOR:
        if (reinterpret_cast<HWND>(w) == window_ && LOWORD(l) == HTCLIENT) {
            RECT client;
            POINT at;
            GetClientRect(window_, &client);
            GetCursorPos(&at);
            ScreenToClient(window_, &at);
            SetCursor(LoadCursorW(nullptr, at.x >= client.right - Scale(kEdge) ? IDC_SIZEWE : IDC_ARROW));
            return TRUE;
        }
        break;
    case WM_LBUTTONDOWN: {
        RECT client;
        GetClientRect(window_, &client);
        if (GET_X_LPARAM(l) < client.right - Scale(kEdge)) return 0;
        sizing_ = true;
        SetCapture(window_);
        return 0;
    }
    case WM_MOUSEMOVE:
        if (sizing_) events_.resize(MulDiv(GET_X_LPARAM(l), 96, static_cast<int>(dpi_)));
        return 0;
    case WM_LBUTTONUP: if (sizing_) ReleaseCapture(); return 0;
    case WM_CAPTURECHANGED: sizing_ = false; return 0;
    default: break;
    }
    return DefWindowProcW(window_, message, w, l);
}

LRESULT CALLBACK SideBar::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* made = static_cast<SideBar*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        made->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(made));
    }
    auto* self = reinterpret_cast<SideBar*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY) SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    return self ? self->Handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

} // namespace mdpp::ui
