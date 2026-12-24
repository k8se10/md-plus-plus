#include "lesson_panel.h"

#include <commctrl.h>

#include <algorithm>
#include <cmath>
#include <utility>

#include "commands.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusLesson";
constexpr int kEdge = 18, kTop = 14, kCaption = 18, kTitle = 34, kButton = 30, kAir = 8; // At 96 DPI.
constexpr double kSlide = 260; // Milliseconds.

bool Animated() {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on;
}

} // namespace

bool LessonPanel::Create(HWND parent, HINSTANCE instance) {
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    window_ = CreateWindowExW(WS_EX_CONTROLPARENT, kClass, L"", WS_CHILD | WS_CLIPCHILDREN | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr, instance, this);
    if (!window_) return false;
    constexpr int kIds[] = {kLessonLeave, kLessonBack, kLessonHelp, kLessonNext};
    for (int i = 0; i < 4; ++i) {
        buttons_[i] = CreateWindowExW(0, WC_BUTTONW, i == 0 ? L"Leave" : L"", WS_CHILD | WS_TABSTOP | (i == 0 ? WS_VISIBLE : 0) | (i == 3 ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), 0, 0, 0, 0, window_,
                                      reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIds[i])), instance, nullptr);
    }
    return true;
}

void LessonPanel::SetFonts(const Fonts* fonts, UINT dpi) {
    fonts_ = fonts;
    dpi_ = dpi;
    LOGFONTW font{};
    GetObjectW(fonts->strong.get(), sizeof font, &font);
    font.lfHeight = -Scale(20);
    title_.reset(CreateFontIndirectW(&font));
    GetObjectW(fonts->text.get(), sizeof font, &font);
    font.lfHeight = -Scale(15);
    words_.reset(CreateFontIndirectW(&font));
    font.lfHeight = -Scale(14);
    font.lfWeight = FW_NORMAL;
    wcscpy_s(font.lfFaceName, L"Consolas");
    code_.reset(CreateFontIndirectW(&font));
    for (const HWND button : buttons_) SendMessageW(button, WM_SETFONT, reinterpret_cast<WPARAM>(fonts->text.get()), TRUE);
    Arrange();
}

void LessonPanel::Begin(std::wstring name, std::vector<Page> pages) {
    name_ = std::move(name);
    pages_ = std::move(pages);
    page_ = pages_.size(); // So that the first one slides in too.
    bar_ = 0;
}

void LessonPanel::Turn(std::size_t page, const State& state) {
    const bool other = page != page_, said = state.note != state_.note;
    page_ = page;
    state_ = state;
    if (other) since_ = GetTickCount64();
    const std::wstring* const texts[] = {nullptr, &state_.back, &state_.help, &state_.next};
    for (int i = 1; i < 4; ++i) {
        SetWindowTextW(buttons_[i], texts[i]->c_str());
        ShowWindow(buttons_[i], texts[i]->empty() ? SW_HIDE : SW_SHOWNA);
    }
    SendMessageW(buttons_[3], BM_SETSTYLE, state_.main ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON, TRUE);
    // For screen readers: the panel's name is all that is on it.
    const Page& now = pages_[page_];
    SetWindowTextW(window_, (now.title + L". " + now.say + (now.show.empty() ? L"" : L" For example: " + now.show) + (state_.note.empty() ? L"" : L" " + state_.note)).c_str());
    if (other || (said && !state_.note.empty())) NotifyWinEvent(EVENT_SYSTEM_ALERT, window_, OBJID_CLIENT, CHILDID_SELF);
    Arrange();
    SetTimer(window_, 1, 10, nullptr);
    InvalidateRect(window_, nullptr, FALSE);
}

int LessonPanel::WordsWidth(int width, bool example) const {
    const int inner = width - 2 * Scale(kEdge);
    return std::max(Scale(80), example ? inner * 52 / 100 - Scale(kEdge) : inner);
}

int LessonPanel::Height(int width) const {
    int tallest = 0;
    for (const Page& page : pages_) {
        const int words = ParagraphHeight(page.say, words_.get(), WordsWidth(width, !page.show.empty()));
        const int inner = width - 2 * Scale(kEdge);
        const int example = page.show.empty() ? 0 : ParagraphHeight(page.show, code_.get(), std::max(Scale(80), inner - inner * 52 / 100 - Scale(24))) + Scale(16);
        tallest = std::max({tallest, words, example - Scale(kTitle)}); // The example begins beside the title.
    }
    return Scale(kTop + kCaption + kTitle + 10 + kButton + 12) + tallest;
}

void LessonPanel::Arrange() {
    RECT client;
    GetClientRect(window_, &client);
    const int wide = Scale(112), high = Scale(kButton), top = client.bottom - Scale(12) - high;
    MoveWindow(buttons_[0], client.right - Scale(kEdge + 70), Scale(10), Scale(70), Scale(24), TRUE);
    int right = client.right - Scale(kEdge);
    for (int i = 3; i > 0; --i) {
        if (!(GetWindowLongW(buttons_[i], GWL_STYLE) & WS_VISIBLE)) continue;
        MoveWindow(buttons_[i], right - wide, top, wide, high, TRUE);
        right -= wide + Scale(kAir);
    }
}

void LessonPanel::Paint(HDC dc) {
    RECT client;
    GetClientRect(window_, &client);
    const Theme& theme = CurrentTheme();
    Painter painter(dc, client);
    painter.Fill(client, theme.bar);
    if (page_ >= pages_.size()) return;
    const Page& page = pages_[page_];
    const double passed = Animated() ? std::min(1.0, static_cast<double>(GetTickCount64() - since_) / kSlide) : 1, eased = 1 - std::pow(1 - passed, 3);
    const int slide = static_cast<int>((1 - eased) * Scale(26)), seen = static_cast<int>(eased * 100);

    painter.Fill({0, 0, client.right, Scale(3)}, theme.line);
    painter.Fill({0, 0, static_cast<LONG>(client.right * bar_), Scale(3)}, theme.accent);
    const int left = Scale(kEdge), inner = client.right - 2 * left, words = WordsWidth(client.right, !page.show.empty());
    int y = Scale(kTop);
    const bool last = page_ + 1 == pages_.size();
    painter.Text(name_ + (last ? L"" : L"   " + std::to_wstring(page_ + 1) + L" of " + std::to_wstring(pages_.size() - 1)), {left, y, left + inner, y + Scale(kCaption)}, fonts_->caption.get(), theme.muted, DT_LEFT | DT_NOPREFIX);
    y += Scale(kCaption);
    painter.Text(page.title, {left + slide, y, left + words, y + Scale(28)}, title_.get(), Mix(theme.text, theme.bar, seen), DT_LEFT | DT_NOPREFIX);
    if (!page.show.empty()) {
        const RECT box{left + inner * 52 / 100 + slide, y + Scale(4), client.right - left, client.bottom - Scale(12 + kButton + 8)};
        painter.Round(box, Scale(8), theme.page, theme.line, true);
        painter.Paragraph(page.show, {box.left + Scale(12), box.top + Scale(8), box.right - Scale(12), box.bottom}, code_.get(), Mix(theme.accent, theme.page, seen));
    }
    y += Scale(kTitle);
    painter.Paragraph(page.say, {left + slide, y, left + slide + words, client.bottom}, words_.get(), Mix(theme.text, theme.bar, seen));

    int right = client.right - left; // Beside the buttons.
    for (int i = 1; i < 4; ++i) {
        if (GetWindowLongW(buttons_[i], GWL_STYLE) & WS_VISIBLE) right -= Scale(112 + kAir);
    }
    const RECT note{left, client.bottom - Scale(12 + kButton), right, client.bottom - Scale(12)};
    painter.Text(state_.note, note, state_.good ? fonts_->strong.get() : fonts_->text.get(), state_.good ? theme.accent : theme.muted, DT_LEFT | DT_NOPREFIX);
}

LRESULT LessonPanel::Handle(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_ERASEBKGND: return 1;
    case WM_SIZE: Arrange(); InvalidateRect(window_, nullptr, FALSE); return 0;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(BeginPaint(window_, &paint));
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_TIMER: {
        const double goal = pages_.empty() ? 0 : static_cast<double>(page_ + (state_.good ? 1 : 0)) / static_cast<double>(std::max<std::size_t>(1, pages_.size() - 1));
        const double want = std::min(1.0, goal);
        bar_ = Animated() && std::abs(want - bar_) > 0.002 ? bar_ + (want - bar_) * 0.14 : want;
        if (bar_ == want && static_cast<double>(GetTickCount64() - since_) > kSlide) KillTimer(window_, 1);
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    }
    case WM_NOTIFY:
        if (const auto done = DrawButton(*reinterpret_cast<const NMHDR*>(l))) return *done;
        break;
    case WM_COMMAND: SendMessageW(GetParent(window_), WM_COMMAND, LOWORD(w), 0); return 0;
    default: break;
    }
    return DefWindowProcW(window_, message, w, l);
}

LRESULT CALLBACK LessonPanel::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* made = static_cast<LessonPanel*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        made->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(made));
    }
    auto* self = reinterpret_cast<LessonPanel*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY) SetWindowLongPtrW(window, GWLP_USERDATA, 0);
    return self && self->fonts_ ? self->Handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

} // namespace mdpp::ui
