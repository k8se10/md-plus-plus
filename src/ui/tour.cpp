#include "tour.h"

#include <objidl.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>

namespace Gdiplus { // GDI+ expects the min and max macros that NOMINMAX removes.
using std::max;
using std::min;
} // namespace Gdiplus
#include <gdiplus.h>

#include "resources.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusTour";
constexpr float kWidth = 400, kEdge = 24, kGlow = 16, kButton = 38, kChoice = 42; // At 96 DPI.
constexpr ULONGLONG kPraise = 1100;
constexpr BYTE kDark = 150; // How much the veil darkens.

bool Animated() {
    BOOL on = TRUE;
    SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &on, 0);
    return on;
}

Gdiplus::Color Paint(COLORREF color, double alpha = 255) { return {static_cast<BYTE>(std::clamp(alpha, 0.0, 255.0)), GetRValue(color), GetGValue(color), GetBValue(color)}; }

void Round(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& box, float radius) {
    const float size = std::min({radius * 2, box.Width, box.Height});
    if (size < 1) return;
    path.AddArc(box.X, box.Y, size, size, 180, 90);
    path.AddArc(box.X + box.Width - size, box.Y, size, size, 270, 90);
    path.AddArc(box.X + box.Width - size, box.Y + box.Height - size, size, size, 0, 90);
    path.AddArc(box.X, box.Y + box.Height - size, size, size, 90, 90);
    path.CloseFigure();
}

void Fill(Gdiplus::Graphics& graphics, const Gdiplus::RectF& box, float radius, const Gdiplus::Brush& brush) {
    Gdiplus::GraphicsPath path;
    Round(path, box, radius);
    graphics.FillPath(&brush, &path);
}

void Line(Gdiplus::Graphics& graphics, const Gdiplus::RectF& box, float radius, const Gdiplus::Color& color, float width) {
    Gdiplus::GraphicsPath path;
    Round(path, box, radius);
    const Gdiplus::Pen pen(color, width);
    graphics.DrawPath(&pen, &path);
}

// A picture with see-through parts, shown as a window.
class Layer {
public:
    Layer(int width, int height) : size_{width, height}, dc_(CreateCompatibleDC(nullptr)) {
        BITMAPINFO info{};
        info.bmiHeader = {sizeof info.bmiHeader, width, -height, 1, 32, BI_RGB};
        void* bits = nullptr;
        bitmap_.reset(CreateDIBSection(dc_.get(), &info, DIB_RGB_COLORS, &bits, nullptr, 0));
        pixels = static_cast<std::uint32_t*>(bits);
    }
    void Show(HWND window, POINT corner, double opacity) {
        const HGDIOBJ before = SelectObject(dc_.get(), bitmap_.get());
        POINT origin{};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, static_cast<BYTE>(std::clamp(opacity, 0.0, 1.0) * 255), AC_SRC_ALPHA};
        UpdateLayeredWindow(window, nullptr, &corner, &size_, dc_.get(), &origin, 0, &blend, ULW_ALPHA);
        SelectObject(dc_.get(), before);
        if (!IsWindowVisible(window)) ShowWindow(window, SW_SHOWNOACTIVATE);
    }
    std::uint32_t* pixels = nullptr;

private:
    SIZE size_;
    platform::UniqueMemoryDc dc_;
    platform::UniqueGdi<HBITMAP> bitmap_;
};

} // namespace

struct Tour::Drawing {
    Gdiplus::PrivateFontCollection medium, bold; // Apart: both cuts have the same family name.
    std::unique_ptr<Gdiplus::Font> title, text, key;
    float scale = 0;

    Drawing() {
        const auto load = [](Gdiplus::PrivateFontCollection& to, int id) {
            const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
            if (const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr) to.AddMemoryFont(LockResource(loaded), static_cast<INT>(SizeofResource(nullptr, found)));
        };
        load(medium, IDR_FONT_MEDIUM);
        load(bold, IDR_FONT_BOLD);
    }
    void Fit(float to) {
        if (scale == to) return;
        scale = to;
        const auto make = [&](const Gdiplus::PrivateFontCollection& from, float pixels, int style) {
            Gdiplus::FontFamily family; // Whatever its name is: each cut may have its own.
            int found = 0;
            if (from.GetFamilies(1, &family, &found); found == 1 && family.IsStyleAvailable(style)) return std::make_unique<Gdiplus::Font>(&family, pixels * to, style, Gdiplus::UnitPixel);
            return std::make_unique<Gdiplus::Font>(L"Segoe UI", pixels * to, style, Gdiplus::UnitPixel);
        };
        title = make(bold, 23, Gdiplus::FontStyleBold);
        text = make(medium, 15, Gdiplus::FontStyleRegular);
        key = make(bold, 15, Gdiplus::FontStyleBold);
    }
};

Tour::Tour() = default;

Tour::~Tour() {
    for (const HWND window : {veil_, card_}) {
        if (window && IsWindow(window)) DestroyWindow(window);
    }
}

bool Tour::Create(HWND owner, HINSTANCE instance) {
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    owner_ = owner;
    constexpr DWORD kBoth = WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW;
    veil_ = CreateWindowExW(kBoth | WS_EX_TRANSPARENT, kClass, L"", WS_POPUP, 0, 0, 0, 0, owner, nullptr, instance, this);
    card_ = CreateWindowExW(kBoth, kClass, L"", WS_POPUP, 0, 0, 0, 0, veil_, nullptr, instance, this); // Owned by the veil, so always above it.
    return veil_ && card_;
}

void Tour::Start(std::vector<Step> steps, std::function<void()> finished) {
    if (running_ || steps.empty()) return;
    if (!drawing_) drawing_ = std::make_unique<Drawing>();
    steps_ = std::move(steps);
    finished_ = std::move(finished);
    running_ = true;
    leaving_ = false;
    opacity_ = {};
    veiled_ = {};
    last_ = 0;
    const RECT area = Around(); // The light closes in from the edges.
    const LONG sides[] = {area.left, area.top, area.right, area.bottom};
    for (int i = 0; i < 4; ++i) hole_[i] = {static_cast<double>(sides[i]), 0};
    Go(0);
    const POINT place = Place(Target(), size_);
    place_[0] = {static_cast<double>(place.x), 0};
    place_[1] = {static_cast<double>(place.y) + 40, 0};
    SetTimer(card_, 1, 10, nullptr);
}

void Tour::Stop() {
    if (!running_) return;
    running_ = false;
    leaving_ = true; // Fades; the app is free again at once.
    if (const auto finished = std::exchange(finished_, {})) finished();
}

void Tour::Go(std::size_t step) {
    step_ = step;
    beat_ = 0;
    praised_ = false;
    stepAt_ = beatAt_ = GetTickCount64();
    words_ = {};
    size_ = Measure();
    choices_.clear();
    std::wstring all = steps_[step].title + L". " + steps_[step].text; // For screen readers.
    for (std::size_t i = 0; i < steps_[step].choices.size(); ++i) all += L" " + std::to_wstring(i + 1) + L": " + steps_[step].choices[i].text + L".";
    SetWindowTextW(card_, all.c_str());
    NotifyWinEvent(EVENT_SYSTEM_ALERT, card_, OBJID_CLIENT, CHILDID_SELF);
}

void Tour::Next() {
    // What was still to be shown happens now, as later steps build on it.
    while (running_ && beat_ < steps_[step_].beats.size()) {
        const Beat& beat = steps_[step_].beats[beat_++];
        if (!beat.scenery) beat.act();
    }
    if (!running_) return;
    if (step_ + 1 < steps_.size()) Go(step_ + 1);
    else Stop();
}

void Tour::Choose(std::size_t choice) {
    const Choice chosen = steps_[step_].choices[choice]; // A copy: the steps it is in go away.
    if (!chosen.steps) {
        Stop();
        if (chosen.after) chosen.after();
        return;
    }
    std::vector<Step> steps = chosen.steps();
    if (!running_ || steps.empty()) return;
    steps_ = std::move(steps);
    Go(0);
}

bool Tour::Handle(const MSG& message) {
    if (!running_) return false;
    if (message.hwnd == card_ || message.hwnd == veil_ || GetAncestor(message.hwnd, GA_ROOT) != owner_) return false;
    const bool key = message.message >= WM_KEYFIRST && message.message <= WM_KEYLAST, down = message.message == WM_KEYDOWN;
    if (down && message.wParam == VK_ESCAPE) {
        Stop();
        return true;
    }
    if (down && (message.wParam == VK_RETURN || message.wParam == VK_RIGHT || message.wParam == VK_SPACE)) Next();
    if (down && running_ && message.wParam >= '1' && message.wParam < '1' + steps_[step_].choices.size()) Choose(message.wParam - '1');
    if (!running_) return true;
    if (steps_[step_].done && !praised_) return (down && message.wParam != VK_MENU) || message.message == WM_CHAR; // The user's turn: Alt keys and the mouse.
    // Typing or clicking into the demonstration would only garble it. The frame still works.
    return key || (message.message >= WM_LBUTTONDOWN && message.message <= WM_MOUSELAST);
}

float Tour::Scale() const { return static_cast<float>(GetDpiForWindow(owner_)) / 96; }

RECT Tour::Around() const {
    RECT area;
    GetClientRect(owner_, &area);
    MapWindowPoints(owner_, nullptr, reinterpret_cast<POINT*>(&area), 2);
    return area;
}

RECT Tour::Target() const {
    const RECT target = steps_[step_].target ? steps_[step_].target() : RECT{};
    if (!IsRectEmpty(&target)) return target;
    const RECT area = Around(); // Closed, in the middle, behind the card.
    const LONG x = (area.left + area.right) / 2, y = (area.top + area.bottom) / 2;
    return {x, y, x, y};
}

SIZE Tour::Measure() {
    const float scale = Scale();
    drawing_->Fit(scale);
    const Step& step = steps_[step_];
    const HDC dc = GetDC(nullptr);
    Gdiplus::RectF box;
    {
        const Gdiplus::Graphics graphics(dc);
        graphics.MeasureString(step.text.c_str(), -1, drawing_->text.get(), Gdiplus::RectF(0, 0, (kWidth - 2 * kEdge) * scale, 2000), nullptr, &box);
    }
    ReleaseDC(nullptr, dc);
    const float height = kEdge + 34 + 8 + box.Height / scale + (step.keys.empty() ? 0 : 54) + kChoice * static_cast<float>(step.choices.size()) + 22 + kButton + kEdge;
    return {static_cast<LONG>(kWidth * scale), static_cast<LONG>(height * scale)};
}

POINT Tour::Place(const RECT& target, SIZE card) const {
    const RECT area = Around();
    const int gap = static_cast<int>(20 * Scale());
    const LONG middle = (target.left + target.right - card.cx) / 2;
    POINT at;
    if (target.right - target.left < 4) at = {(area.left + area.right - card.cx) / 2, (area.top + area.bottom - card.cy) / 2};
    else if (target.bottom + gap + card.cy < area.bottom) at = {middle, target.bottom + gap};
    else if (target.top - gap - card.cy > area.top) at = {middle, target.top - gap - card.cy};
    else at = {target.right - card.cx - gap, target.bottom - card.cy - gap}; // Large: in its quietest corner.
    at.x = std::clamp(at.x, area.left + gap / 2, std::max(area.left + gap / 2, area.right - card.cx - gap / 2));
    at.y = std::clamp(at.y, area.top + gap / 2, std::max(area.top + gap / 2, area.bottom - card.cy - gap / 2));
    return at;
}

bool Tour::Spring::Move(double target, double seconds) {
    if (!Animated()) {
        at = target;
        speed = 0;
        return false;
    }
    constexpr double kStiff = 13, kSlice = 0.002;
    for (double left = seconds; left > 0; left -= kSlice) {
        const double time = std::min(left, kSlice);
        speed += (kStiff * kStiff * (target - at) - 1.8 * kStiff * speed) * time;
        at += speed * time;
    }
    if (std::abs(target - at) > 0.004 || std::abs(speed) > 0.05) return true;
    at = target;
    speed = 0;
    return false;
}

void Tour::Tick() {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    const double passed = last_ ? std::min(0.05, static_cast<double>(now.QuadPart - last_) / static_cast<double>(frequency.QuadPart)) : 0.01;
    last_ = now.QuadPart;

    if (running_) {
        const ULONGLONG time = GetTickCount64();
        // One each time, so what it does is seen. It may end the tour.
        if (beat_ < steps_[step_].beats.size() && time - beatAt_ >= static_cast<ULONGLONG>(steps_[step_].beats[beat_].wait)) {
            beatAt_ = time;
            const auto act = steps_[step_].beats[beat_++].act;
            act();
        }
        if (running_ && steps_[step_].done && beat_ == steps_[step_].beats.size() && !praised_ && steps_[step_].done()) {
            praised_ = true;
            praiseAt_ = time;
        }
        if (running_ && praised_ && time - praiseAt_ > kPraise) Next();
    }
    opacity_.Move(leaving_ ? 0 : 1, passed);
    if (leaving_ && opacity_.at < 0.02) {
        KillTimer(card_, 1);
        ShowWindow(veil_, SW_HIDE);
        ShowWindow(card_, SW_HIDE);
        leaving_ = false;
        steps_.clear();
        return;
    }
    if (running_) {
        words_.Move(1, passed);
        const RECT target = Target();
        const int air = target.right - target.left < 4 ? 0 : static_cast<int>(5 * Scale());
        const LONG sides[] = {target.left - air, target.top - air, target.right + air, target.bottom + air};
        for (int i = 0; i < 4; ++i) hole_[i].Move(sides[i], passed);
        const POINT place = Place(target, size_);
        place_[0].Move(place.x, passed);
        place_[1].Move(place.y, passed);
    }
    DrawVeil(Around());
    DrawCard();
}

void Tour::DrawVeil(const RECT& area) {
    const int width = area.right - area.left, height = area.bottom - area.top;
    if (width <= 0 || height <= 0) return;
    const RECT now{static_cast<LONG>(hole_[0].at), static_cast<LONG>(hole_[1].at), static_cast<LONG>(hole_[2].at), static_cast<LONG>(hole_[3].at)};
    if (EqualRect(&now, &veiled_) && opacity_.at == 1) return; // It covers the whole window, so only when it moves.
    veiled_ = now;
    Layer layer(width, height);
    if (!layer.pixels) return;
    const std::uint32_t dark = static_cast<std::uint32_t>(kDark) << 24;
    std::fill_n(layer.pixels, static_cast<std::size_t>(width) * static_cast<std::size_t>(height), dark);
    if (now.right - now.left > 4 && now.bottom - now.top > 4) {
        const float scale = Scale(), radius = 12 * scale;
        Gdiplus::Bitmap surface(width, height, width * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE*>(layer.pixels));
        Gdiplus::Graphics graphics(&surface);
        graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        const Gdiplus::RectF hole(static_cast<float>(now.left - area.left), static_cast<float>(now.top - area.top), static_cast<float>(now.right - now.left), static_cast<float>(now.bottom - now.top));
        graphics.SetCompositingMode(Gdiplus::CompositingModeSourceCopy);
        const Gdiplus::SolidBrush clear(Gdiplus::Color(0, 0, 0, 0));
        Fill(graphics, hole, radius, clear);
        graphics.SetCompositingMode(Gdiplus::CompositingModeSourceOver);
        for (int ring = 1; ring <= 4; ++ring) {
            Gdiplus::RectF glow = hole;
            glow.Inflate(static_cast<float>(ring) * 1.5f * scale, static_cast<float>(ring) * 1.5f * scale);
            Line(graphics, glow, radius + static_cast<float>(ring) * 1.5f * scale, Paint(CurrentTheme().accent, 90.0 / ring), 2 * scale);
        }
        Line(graphics, hole, radius, Paint(CurrentTheme().accent, 230), 1.5f * scale);
    }
    layer.Show(veil_, {area.left, area.top}, opacity_.at);
}

void Tour::DrawCard() {
    if (steps_.empty()) return;
    using namespace Gdiplus;
    const Step& step = steps_[step_];
    const Theme& theme = CurrentTheme();
    const float scale = Scale(), glow = kGlow * scale;
    drawing_->Fit(scale);
    const int width = size_.cx + static_cast<int>(2 * glow), height = size_.cy + static_cast<int>(2 * glow);
    Layer layer(width, height);
    if (!layer.pixels) return;
    {
        Bitmap surface(width, height, width * 4, PixelFormat32bppPARGB, reinterpret_cast<BYTE*>(layer.pixels));
        Graphics graphics(&surface);
        graphics.SetSmoothingMode(SmoothingModeAntiAlias);
        graphics.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const RectF box(glow, glow, static_cast<float>(size_.cx), static_cast<float>(size_.cy));
        const float radius = 18 * scale;
        for (int ring = 6; ring >= 1; --ring) { // A soft shadow.
            RectF around = box;
            around.Inflate(static_cast<float>(ring) * 2 * scale, static_cast<float>(ring) * 2 * scale);
            const SolidBrush shade(Color(static_cast<BYTE>(theme.dark ? 22 : 12), 0, 0, 0));
            Fill(graphics, around, radius + static_cast<float>(ring) * 2 * scale, shade);
        }
        const SolidBrush body(Paint(theme.raised, 246));
        Fill(graphics, box, radius, body);
        RectF whole = box;
        whole.Inflate(1, 1);
        const LinearGradientBrush shine(whole, Color(theme.dark ? 34 : 120, 255, 255, 255), Color(0, 255, 255, 255), LinearGradientModeVertical);
        Fill(graphics, box, radius, shine);
        Line(graphics, box, radius, Paint(Mix(theme.accent, theme.line, 45)), scale);

        const double seen = std::clamp(words_.at, 0.0, 1.0);
        const float left = box.X + kEdge * scale, inner = box.Width - 2 * kEdge * scale, rise = static_cast<float>(1 - seen) * 14 * scale;
        float y = box.Y + kEdge * scale;
        const SolidBrush ink(Paint(theme.text, seen * 255)), quiet(Paint(theme.muted, seen * 255)), accent(Paint(theme.accent, seen * 255));
        const std::wstring& title = praised_ ? L"That's it!" : step.title;
        graphics.DrawString(title.c_str(), -1, drawing_->title.get(), PointF(left - 3 * scale, y + rise), praised_ ? &accent : &ink);
        y += 42 * scale;
        RectF words;
        graphics.MeasureString(step.text.c_str(), -1, drawing_->text.get(), RectF(0, 0, inner, 2000), nullptr, &words);
        graphics.DrawString(step.text.c_str(), -1, drawing_->text.get(), RectF(left, y + rise, inner, words.Height + 4), nullptr, &ink);
        y += words.Height + 14 * scale;

        if (!step.keys.empty()) {
            float x = left;
            // They dip in turn, as if pressed.
            const double turn = std::fmod(static_cast<double>(GetTickCount64() - stepAt_) / 1900, 1.0);
            for (std::size_t i = 0; i < step.keys.size(); ++i) {
                RectF name;
                graphics.MeasureString(step.keys[i].c_str(), -1, drawing_->key.get(), PointF(0, 0), &name);
                const double from = 0.25 + 0.14 * static_cast<double>(i);
                const bool pressed = Animated() && turn > from && turn < 0.78;
                const float dip = pressed ? 3 * scale : 0, keyWidth = std::max(name.Width + 18 * scale, 36 * scale);
                const RectF base(x, y + rise + 3 * scale, keyWidth, 34 * scale), cap(x, y + rise + dip, keyWidth, 34 * scale);
                const SolidBrush under(Paint(theme.line, seen * 255)), top(Paint(pressed ? theme.accent : theme.hover, seen * 255)), letter(Paint(pressed ? theme.onAccent : theme.text, seen * 255));
                Fill(graphics, base, 8 * scale, under);
                Fill(graphics, cap, 8 * scale, top);
                StringFormat center;
                center.SetAlignment(StringAlignmentCenter);
                center.SetLineAlignment(StringAlignmentCenter);
                graphics.DrawString(step.keys[i].c_str(), -1, drawing_->key.get(), cap, &center, &letter);
                x += keyWidth + 8 * scale;
                if (i + 1 < step.keys.size()) {
                    graphics.DrawString(L"+", -1, drawing_->key.get(), RectF(x, y + rise, 14 * scale, 34 * scale), &center, &quiet);
                    x += 22 * scale;
                }
            }
        }

        choices_.clear();
        for (std::size_t i = 0; i < step.choices.size(); ++i) {
            const RectF row(left, y + rise, inner, (kChoice - 8) * scale);
            const bool hot = hot_ == static_cast<Hit>(static_cast<int>(Hit::First) + static_cast<int>(i));
            const SolidBrush back(Paint(hot ? theme.accentSoft : theme.hover, seen * 255));
            Fill(graphics, row, 10 * scale, back);
            Line(graphics, row, 10 * scale, Paint(hot ? theme.accent : theme.line, seen * 255), scale);
            StringFormat middle;
            middle.SetLineAlignment(StringAlignmentCenter);
            graphics.DrawString(std::to_wstring(i + 1).c_str(), -1, drawing_->key.get(), RectF(row.X + 12 * scale, row.Y, 20 * scale, row.Height), &middle, &accent);
            graphics.DrawString(step.choices[i].text.c_str(), -1, drawing_->text.get(), RectF(row.X + 34 * scale, row.Y, row.Width - 40 * scale, row.Height), &middle, &ink);
            choices_.push_back({static_cast<LONG>(row.X), static_cast<LONG>(row.Y), static_cast<LONG>(row.X + row.Width), static_cast<LONG>(row.Y + row.Height)});
            y += kChoice * scale;
        }

        const float bottom = box.Y + box.Height - kEdge * scale, top = bottom - kButton * scale;
        StringFormat center;
        center.SetAlignment(StringAlignmentCenter);
        center.SetLineAlignment(StringAlignmentCenter);
        const RectF go(box.X + box.Width - (kEdge + 124) * scale, top, 124 * scale, kButton * scale), skip(go.X - 76 * scale, top, 70 * scale, kButton * scale);
        const SolidBrush button(Paint(hot_ == Hit::Next ? Mix(RGB(255, 255, 255), theme.accent, 18) : theme.accent)), onButton(Paint(theme.onAccent));
        const bool turn = step.done && !praised_, last = step_ + 1 == steps_.size();
        if (turn) {
            Line(graphics, go, 11 * scale, Paint(theme.line), scale);
            graphics.DrawString(L"Show me", -1, drawing_->key.get(), go, &center, &ink);
        } else {
            Fill(graphics, go, 11 * scale, button);
            graphics.DrawString(step.next.c_str(), -1, drawing_->key.get(), go, &center, &onButton);
        }
        if (!last) {
            const SolidBrush skipInk(Paint(hot_ == Hit::Skip ? theme.text : theme.muted));
            graphics.DrawString(L"Skip", -1, drawing_->text.get(), skip, &center, &skipInk);
        }
        const auto whole32 = [](const RectF& r) { return RECT{static_cast<LONG>(r.X), static_cast<LONG>(r.Y), static_cast<LONG>(r.X + r.Width), static_cast<LONG>(r.Y + r.Height)}; };
        next_ = whole32(go);
        skip_ = last ? RECT{} : whole32(skip);

        float x = left; // How far along.
        for (std::size_t i = 0; steps_.size() > 1 && i < steps_.size(); ++i) {
            const bool here = i == step_;
            const float dot = (here ? 6 + 10 * static_cast<float>(seen) : 6) * scale;
            const SolidBrush fill(Paint(i <= step_ ? theme.accent : theme.line));
            Fill(graphics, RectF(x, top + (kButton / 2 - 3) * scale, dot, 6 * scale), 3 * scale, fill);
            x += dot + 5 * scale;
        }
    }
    layer.Show(card_, {static_cast<LONG>(place_[0].at - glow), static_cast<LONG>(place_[1].at - glow)}, opacity_.at);
}

Tour::Hit Tour::HitAt(POINT point) const {
    for (std::size_t i = 0; i < choices_.size(); ++i) {
        if (PtInRect(&choices_[i], point)) return static_cast<Hit>(static_cast<int>(Hit::First) + static_cast<int>(i));
    }
    return PtInRect(&next_, point) ? Hit::Next : PtInRect(&skip_, point) ? Hit::Skip : Hit::None;
}

LRESULT Tour::Handle(UINT message, WPARAM w, LPARAM l) {
    switch (message) {
    case WM_TIMER: Tick(); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE; // The document keeps the keyboard.
    case WM_MOUSEMOVE: {
        hot_ = HitAt({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, card_, 0};
        TrackMouseEvent(&track);
        return 0;
    }
    case WM_MOUSELEAVE: hot_ = Hit::None; return 0;
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(nullptr, hot_ == Hit::None ? IDC_ARROW : IDC_HAND));
        return TRUE;
    case WM_LBUTTONUP: {
        if (!running_) return 0;
        const Hit hit = HitAt({GET_X_LPARAM(l), GET_Y_LPARAM(l)});
        if (hit == Hit::Next) Next();
        if (hit == Hit::Skip) Stop();
        if (const std::size_t choice = static_cast<std::size_t>(hit) - static_cast<std::size_t>(Hit::First); hit >= Hit::First && choice < steps_[step_].choices.size()) Choose(choice);
        return 0;
    }
    default: break;
    }
    return DefWindowProcW(card_, message, w, l);
}

LRESULT CALLBACK Tour::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams));
    auto* self = reinterpret_cast<Tour*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY && self) (window == self->card_ ? self->card_ : self->veil_) = nullptr;
    return self && window == self->card_ ? self->Handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

} // namespace mdpp::ui
