// Two documents side by side, and comparing them. editor_ and web_ are always those of the
// active pane, and Current() is the document in it, so the rest of the app need not know.
#include <windows.h>

#include <Scintilla.h>
#include <commctrl.h>

#include <algorithm>
#include <filesystem>
#include <utility>

#include "command_search.h"
#include "commands.h"
#include "main_window.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr int kPaneBar = 28, kBetween = 7; // At 96 DPI.
constexpr double kLeast = 0.15;            // Of the width, for either.
constexpr std::size_t kMostCompared = 8 * 1024 * 1024;

} // namespace

// Moves editor_, web_ and Current() without the user noticing. Twice is nothing.
void MainWindow::SwitchPane() {
    RecordChanges();
    active_ = 1 - active_;
    editor_ = &panes_[active_].editor;
    web_ = &panes_[active_].web;
    current_ = IndexOf(panes_[active_].tab);
}

void MainWindow::ActivatePane(std::size_t pane) {
    if (!split_ || pane == active_) return;
    if (findVisible_) editor_->ShowFound({}, {});
    SwitchPane();
    PaneShown();
}

void MainWindow::PaneShown() {
    TabCtrl_SetCurSel(tabControl_, static_cast<int>(current_));
    tabStrip_.SetBeside(split_ ? static_cast<int>(IndexOf(Other().tab)) : -1);
    if (findVisible_) {
        if (Current().viewing) ShowFindBar(false);
        else ShowFound();
    }
    ShowAiMarks();
    ShowMixed();
    CheckSpelling();
    UpdateOutline();
    UpdateWords();
    UpdateTitle();
    UpdateStatus();
    UpdateDeck();
    UpdateAiBar();
    ShowPaneBars();
}

bool MainWindow::PreparePane(Pane& pane) {
    if (pane.editor.Window()) return true;
    if (!pane.editor.Create(window_, instance_)) return false;
    RevokeDragDrop(pane.editor.Window()); // As in CreateControls.
    pane.editor.SetWriting(shownWriting_);
    pane.editor.SetShowWhitespace(settings_.whitespace);
    UpdateLook();
    return true;
}

void MainWindow::EachEditor(const std::function<void(editor::EditorView&)>& change) {
    for (Pane& pane : panes_) if (pane.editor.Window()) change(pane.editor);
}

bool MainWindow::Wraps(const Tab& tab) const { return settings_.wrap && !tab.large && !comparing_; }

void MainWindow::StartSplit(unsigned beside) {
    if (split_ || beside == Current().id || IndexOf(beside) >= tabs_.size() || LessonHere() || tour_.Running() || !PreparePane(Other())) return (void)MessageBeep(MB_OK);
    Other().tab = beside;
    left_ = active_;
    split_ = true;
    Layout();
    SwitchPane();
    editor_->Show(Current().buffer);
    editor_->SetWrap(Wraps(Current()));
    ShowActiveView();
    SwitchPane(); // The user stays where they were.
    PaneShown();
    InvalidateRect(window_, nullptr, FALSE);
}

void MainWindow::EndSplit(std::size_t keep) {
    if (!split_) return;
    EndCompare();
    if (keep != active_) SwitchPane();
    Pane& other = Other();
    other.editor.Release();
    other.web.Hide();
    other.viewPending = false;
    ShowWindow(other.editor.Window(), SW_HIDE);
    split_ = together_ = false;
    Layout();
    PaneShown();
    RedrawWindow(window_, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
}

// Another document, open or not. Asks which.
std::optional<unsigned> MainWindow::PickDocument(const wchar_t* question) {
    const unsigned here = Current().id;
    std::optional<unsigned> picked;
    const auto open = [this, here, &picked](const std::wstring& path) {
        if (path.empty()) OpenDialog();
        else OpenFiles({path}, true);
        const unsigned opened = Current().id;
        if (opened == here) return; // Nothing was.
        if (const std::size_t back = IndexOf(here); back < tabs_.size()) ShowTab(back), picked = opened;
    };
    struct Offer {
        FinderItem item;
        int rank;
    };
    const Theme& theme = CurrentTheme();
    std::vector<Offer> offers;
    for (const auto& tab : tabs_) {
        if (tab->id != here) offers.push_back({{tab->name, L"Open tab", L"", IsMarkdown(*tab) ? Icon::Document : Icon::Page, theme.accent, [&picked, id = tab->id] { picked = id; }}, tab->id == lastTab_ ? 4 : 3});
    }
    for (const std::wstring& path : settings_.RecentFiles()) {
        if (std::ranges::any_of(tabs_, [&](const auto& tab) { return CompareStringOrdinal(tab->path.c_str(), -1, path.c_str(), -1, TRUE) == CSTR_EQUAL; })) continue;
        const std::filesystem::path file(path);
        offers.push_back({{file.filename().wstring(), file.parent_path().wstring(), L"", Icon::Page, theme.Of(Tint::File), [open, path] { open(path); }}, 1});
    }
    offers.push_back({{L"Another file...", L"Choose it on this PC", L"", Icon::Open, theme.Of(Tint::File), [open] { open({}); }}, 2});
    const auto search = [&](const std::wstring& typed) {
        std::vector<std::pair<int, FinderItem>> fits;
        for (const Offer& each : offers) {
            if (const int score = MatchScore(typed, each.item.name, L"open file"); score >= 0) fits.emplace_back(score * 8 + each.rank, each.item);
        }
        std::ranges::stable_sort(fits, std::greater{}, [](const auto& each) { return each.first; });
        std::vector<FinderItem> items;
        for (auto& [score, item] : fits) items.push_back(std::move(item));
        return items;
    };
    RECT client;
    GetClientRect(window_, &client);
    POINT top{client.right / 2, MulDiv(60, static_cast<int>(dpi_), 96)};
    ClientToScreen(window_, &top);
    const FinderAnswer answer = ShowFinder(window_, instance_, {top, false, question, search, {}});
    FocusActiveView();
    if (answer.run) answer.run();
    return picked;
}

void MainWindow::Beside() {
    if (split_) {
        EndSplit(active_);
    } else if (const std::size_t last = IndexOf(lastTab_); last < tabs_.size() && lastTab_ != Current().id) {
        StartSplit(lastTab_);
    } else if (const auto picked = PickDocument(L"Which document goes beside this one?")) {
        StartSplit(*picked);
    }
    FocusActiveView();
}

// --- Comparing ------------------------------------------------------------

void MainWindow::Compare(unsigned with) {
    if (with == Current().id || IndexOf(with) >= tabs_.size() || LessonHere() || tour_.Running()) return (void)MessageBeep(MB_OK);
    if (split_ && Other().tab != with) EndSplit(active_);
    EndCompare();
    if (!split_) StartSplit(with);
    if (!split_) return;
    comparing_.emplace();
    together_ = true;
    for (int i = 0; i < 2; ++i) { // Both as text, unfolded and unwrapped, or lines would not be level.
        Current().editFirst = Current().loading;
        if (std::exchange(Current().viewing, false)) ShowActiveView();
        editor_->SetWrap(false);
        editor_->FoldAll(false);
        SwitchPane();
    }
    UpdateCompare();
    PaneShown();
    FocusActiveView();
}

void MainWindow::UpdateCompare() {
    if (!comparing_ || !split_) return;
    const std::size_t here = IndexOf(panes_[left_].tab), there = IndexOf(panes_[1 - left_].tab);
    if (here >= tabs_.size() || there >= tabs_.size() || tabs_[here]->loading || tabs_[there]->loading) return; // Once both are there.
    editor::EditorView &left = panes_[left_].editor, &right = panes_[1 - left_].editor;
    if (left.OpenText().size() > kMostCompared || right.OpenText().size() > kMostCompared) {
        EndCompare();
        ShowPaneBars();
        return (void)Ask(L"These documents are too large to compare.", MB_OK | MB_ICONINFORMATION);
    }
    comparing_->result = editor::CompareTexts(left.OpenText(), right.OpenText());
    left.ShowCompared(comparing_->result.sides[0]);
    right.ShowCompared(comparing_->result.sides[1]);
    if (std::exchange(comparing_->fresh, false) && !comparing_->result.differences.empty()) {
        editor_->MoveCaret(0);
        GoToDifference(true, true);
    }
    ShowPaneBars();
}

void MainWindow::EndCompare() {
    if (!comparing_) return;
    comparing_.reset();
    together_ = false;
    for (int i = 0; i < 2 && split_; ++i) {
        editor_->EndCompared();
        if (current_ < tabs_.size()) editor_->SetWrap(Wraps(Current()));
        SwitchPane();
    }
    ShowPaneBars();
}

// The one the caret is in, or else the next or previous one. here: also the one it is in.
std::optional<std::size_t> MainWindow::DifferenceFrom(bool forward, bool here) const {
    const auto& all = comparing_->result.differences;
    const bool old = active_ == left_;
    const auto line = static_cast<std::size_t>(editor_->Caret().line - 1);
    const auto begin = [&](std::size_t i) { return old ? all[i].oldBegin : all[i].newBegin; };
    const auto end = [&](std::size_t i) { return std::max(begin(i) + 1, old ? all[i].oldEnd : all[i].newEnd); };
    if (all.empty()) return std::nullopt;
    if (forward) {
        for (std::size_t i = 0; i < all.size(); ++i) if (begin(i) > line || (here && line < end(i))) return i;
        return here ? std::nullopt : std::optional<std::size_t>(0);
    }
    for (std::size_t i = all.size(); i-- > 0;) if (end(i) <= line) return i;
    return all.size() - 1;
}

void MainWindow::GoToDifference(bool forward, bool here) {
    const auto found = comparing_ ? DifferenceFrom(forward, here) : std::nullopt;
    if (!found) return (void)MessageBeep(MB_OK);
    const history::Difference& each = comparing_->result.differences[*found];
    editor_->GoToLine(static_cast<long long>(active_ == left_ ? each.oldBegin : each.newBegin) + 1);
    comparing_->at = *found;
    ShowPaneBars();
}

void MainWindow::TakeDifference() {
    const auto found = comparing_ ? DifferenceFrom(true, true) : std::nullopt;
    if (!found || editor_->ReadOnly()) return (void)MessageBeep(MB_OK);
    if (!MayEdit() || !comparing_) return;
    const history::Difference each = comparing_->result.differences[*found];
    const bool old = active_ == left_;
    const auto lines = history::SplitLines(Other().editor.OpenText());
    const std::size_t from = old ? each.newBegin : each.oldBegin, to = std::min(old ? each.newEnd : each.oldEnd, lines.size());
    std::string text;
    for (std::size_t i = from; i < to; ++i) text += std::string(lines[i].substr(0, lines[i].find_last_not_of("\r\n") + 1)) + "\n";
    editor_->PutLines(old ? each.oldBegin : each.newBegin, old ? each.oldEnd : each.newEnd, text);
    UpdateCompare();
}

// --- What is on the screen ------------------------------------------------

RECT MainWindow::PaneRect(std::size_t pane) const {
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
    if (!split_) return paneArea_;
    const LONG width = paneArea_.right - paneArea_.left, gap = scale(kBetween), left = static_cast<LONG>((width - gap) * splitAt_);
    RECT box = paneArea_;
    box.top += scale(kPaneBar);
    if (pane == left_) box.right = box.left + left;
    else box.left += left + gap;
    return box;
}

RECT MainWindow::BetweenPanes() const {
    if (!split_ || LessonHere()) return {};
    return {PaneRect(left_).right, paneArea_.top, PaneRect(1 - left_).left, paneArea_.bottom};
}

void MainWindow::LayoutPanes(const RECT& area) {
    paneArea_ = area;
    for (std::size_t i = 0; i < 2; ++i) {
        if (!split_ && i != active_) continue;
        const RECT box = PaneRect(i);
        MoveWindow(panes_[i].editor.Window(), box.left, box.top, std::max(0L, box.right - box.left), std::max(0L, box.bottom - box.top), TRUE);
        panes_[i].web.SetBounds(box);
    }
    ShowPaneBars();
}

void MainWindow::ShowPaneBars() {
    for (std::size_t i = 0; i < 2; ++i) {
        const HWND bar = paneBars_[i];
        const std::size_t tab = split_ ? IndexOf(panes_[i].tab) : tabs_.size();
        const bool shown = tab < tabs_.size() && !LessonHere();
        if (shown) {
            const RECT box = PaneRect(i);
            MoveWindow(bar, box.left, paneArea_.top, box.right - box.left, box.top - paneArea_.top, TRUE);
            SetWindowTextW(bar, tabs_[tab]->name.c_str());
            InvalidateRect(bar, nullptr, FALSE);
        }
        if (((GetWindowLongW(bar, GWL_STYLE) & WS_VISIBLE) != 0) != shown) ShowWindow(bar, shown ? SW_SHOWNA : SW_HIDE);
    }
}

std::wstring MainWindow::CompareNote() const {
    if (!comparing_) return {};
    const auto& result = comparing_->result;
    const std::size_t count = result.differences.size();
    if (count == 0) return result.endings ? L"Only the line endings differ" : L"No differences";
    return (comparing_->at < count ? std::to_wstring(comparing_->at + 1) + L" of " : L"") + std::to_wstring(count) + (count == 1 ? L" difference" : L" differences") + L"   F8";
}

void MainWindow::DrawPaneBar(const DRAWITEMSTRUCT& item) const {
    const Theme& theme = CurrentTheme();
    const auto scale = [&](int value) { return MulDiv(value, static_cast<int>(dpi_), 96); };
    const std::size_t pane = item.hwndItem == paneBars_[0] ? 0 : 1, index = IndexOf(panes_[pane].tab);
    const RECT box = item.rcItem;
    Painter painter(item.hDC, box);
    painter.Fill(box, theme.bar);
    if (index >= tabs_.size()) return;
    const Tab& tab = *tabs_[index];
    const bool active = pane == active_;
    painter.Fill({box.left, box.bottom - (active ? scale(2) : 1), box.right, box.bottom}, active ? theme.accent : theme.line);
    const RECT close{box.right - scale(28), box.top, box.right - scale(6), box.bottom};
    painter.Symbol(Icon::Close, close, scale(11), theme.muted, theme.bar, theme.bar);
    int right = close.left - scale(6);
    if (const std::wstring note = active ? CompareNote() : L""; !note.empty()) {
        const int wide = std::min(painter.Width(note, fonts_->caption.get()) + 2, (right - static_cast<int>(box.left)) / 2);
        painter.Text(note, {right - wide, box.top, right, box.bottom}, fonts_->caption.get(), theme.muted, DT_RIGHT | DT_NOPREFIX);
        right -= wide + scale(10);
    }
    painter.Text((tab.Dirty() ? L"\x25CF  " : L"") + tab.name, {box.left + scale(12), box.top, right, box.bottom}, active ? fonts_->strong.get() : fonts_->text.get(), active ? theme.text : theme.muted, DT_LEFT | DT_NOPREFIX);
}

void MainWindow::ClickPaneBar(std::size_t pane) {
    RECT box;
    GetWindowRect(paneBars_[pane], &box);
    const DWORD at = GetMessagePos();
    const bool byMouse = PtInRect(&box, {static_cast<short>(LOWORD(at)), static_cast<short>(HIWORD(at))});
    if (byMouse && static_cast<short>(LOWORD(at)) >= box.right - MulDiv(32, static_cast<int>(dpi_), 96)) EndSplit(1 - pane);
    else ActivatePane(pane);
    FocusActiveView();
}

std::optional<LRESULT> MainWindow::DragBetweenPanes(UINT message, LPARAM l) {
    const RECT between = BetweenPanes();
    if (message == WM_CAPTURECHANGED) return resizing_ = false, std::nullopt;
    if (IsRectEmpty(&between)) return std::nullopt;
    if (message == WM_SETCURSOR) {
        POINT at;
        GetCursorPos(&at);
        ScreenToClient(window_, &at);
        if (LOWORD(l) != HTCLIENT || !PtInRect(&between, at)) return std::nullopt;
        SetCursor(LoadCursorW(nullptr, IDC_SIZEWE));
        return TRUE;
    }
    const POINT at{static_cast<short>(LOWORD(l)), static_cast<short>(HIWORD(l))};
    if (message == WM_LBUTTONDOWN && PtInRect(&between, at)) {
        resizing_ = true;
        SetCapture(window_);
        return 0;
    }
    if (message == WM_LBUTTONUP && resizing_) return ReleaseCapture(), 0;
    if (message != WM_MOUSEMOVE || !resizing_) return std::nullopt;
    splitAt_ = std::clamp(static_cast<double>(at.x - paneArea_.left) / std::max(1L, paneArea_.right - paneArea_.left), kLeast, 1 - kLeast);
    Layout();
    InvalidateRect(window_, nullptr, FALSE);
    UpdateWindow(window_);
    return 0;
}

// One was scrolled: the other goes along. What it then reports must not move the first one back.
void MainWindow::ScrollAlong(std::size_t from) {
    if (!split_ || !together_ || !panes_[0].editor.Window() || !panes_[1].editor.Window()) return;
    const long long row = panes_[from].editor.FirstLine();
    if (row == panes_[from].row) return;
    panes_[from].row = row;
    long long to = row + apart_ * (from == left_ ? 1 : -1);
    if (comparing_) {
        const auto& sides = comparing_->result.sides;
        const auto above = [&](std::size_t pane) { return static_cast<long long>(sides[pane == left_ ? 0 : 1].above); };
        to = row + above(from) - above(1 - from);
    }
    panes_[1 - from].editor.ScrollToLine(to);
    panes_[1 - from].row = panes_[1 - from].editor.FirstLine();
}

LRESULT MainWindow::OnOtherEditor(std::size_t pane, const SCNotification& note) {
    editor::EditorView& view = panes_[pane].editor;
    switch (note.nmhdr.code) {
    case SCN_FOCUSIN: ActivatePane(pane); break;
    case SCN_STYLENEEDED: view.StyleTo(static_cast<std::size_t>(note.position)); break;
    case SCN_UPDATEUI:
        view.KeepCaretVisible();
        view.ShowTints();
        ScrollAlong(pane);
        break;
    case SCN_NEEDSHOWN: view.ShowLinesFor(note); break;
    case SCN_MARGINCLICK: view.ClickMargin(note); break;
    default: break;
    }
    return 0;
}

void MainWindow::PaneCommand(int id) {
    switch (id) {
    case kBeside: Beside(); break;
    case kOtherPane:
        ActivatePane(1 - active_);
        FocusActiveView();
        break;
    case kCompare:
        if (comparing_) {
            EndCompare();
        } else if (split_) {
            Compare(Other().tab);
        } else if (const auto picked = PickDocument(L"Compare this document with which one?")) {
            Compare(*picked);
        }
        break;
    case kNextDifference:
    case kPreviousDifference: GoToDifference(id == kNextDifference, false); break;
    case kTakeDifference: TakeDifference(); break;
    case kScrollTogether:
        if (split_ && !comparing_) {
            together_ = !together_;
            apart_ = panes_[1 - left_].editor.FirstLine() - panes_[left_].editor.FirstLine();
            for (Pane& pane : panes_) pane.row = pane.editor.FirstLine();
        }
        break;
    default: break;
    }
}

void MainWindow::OpenTabMenu(POINT at) {
    int index = tabStrip_.TabUnder(at);
    if (at.x == -1 && at.y == -1) { // From the keyboard.
        RECT box{};
        index = static_cast<int>(current_);
        TabCtrl_GetItemRect(tabControl_, index, &box);
        at = {box.left, box.bottom};
        ClientToScreen(tabControl_, &at);
    }
    if (index < 0 || static_cast<std::size_t>(index) >= tabs_.size()) return;
    constexpr int kCloseIt = 1, kBesideIt = 2, kCompareIt = 3, kExplorer = 4;
    const unsigned id = tabs_[static_cast<std::size_t>(index)]->id;
    const std::wstring path = tabs_[static_cast<std::size_t>(index)]->path;
    const UINT other = id == Current().id ? MF_GRAYED : MF_ENABLED;
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kCloseIt, L"&Close Tab");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | other, kBesideIt, L"Show &Beside This Document");
    AppendMenuW(menu, MF_STRING | other, kCompareIt, L"Co&mpare with This Document");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING | (path.empty() ? MF_GRAYED : MF_ENABLED), kExplorer, L"&Show in File Explorer");
    const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, at.x, at.y, 0, window_, nullptr);
    DestroyMenu(menu);
    const std::size_t now = IndexOf(id);
    if (now >= tabs_.size()) return;
    if (chosen == kCloseIt) CloseTab(now);
    if (chosen == kCompareIt) Compare(id);
    if (chosen == kExplorer) platform::ShowInExplorer(path);
    if (chosen == kBesideIt) {
        if (split_) EndSplit(active_);
        StartSplit(id);
    }
}

} // namespace mdpp::ui
