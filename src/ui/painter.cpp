#include "painter.h"

#include <commctrl.h>
#include <objidl.h>

#include <algorithm>
#include <charconv>
#include <string>

// GDI+ expects the min and max macros that NOMINMAX removes.
namespace Gdiplus {
using std::max;
using std::min;
} // namespace Gdiplus
#include <gdiplus.h>

#include "glass.h"
#include "resources.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

void ShapePath(Gdiplus::GraphicsPath& path, const RECT& box, int radius) {
    const int width = box.right - box.left - 1, height = box.bottom - box.top - 1, size = std::min({radius * 2, width, height});
    if (size < 2) {
        path.AddRectangle(Gdiplus::Rect(box.left, box.top, width, height));
        return;
    }
    path.AddArc(box.left, box.top, size, size, 180, 90);
    path.AddArc(box.left + width - size, box.top, size, size, 270, 90);
    path.AddArc(box.left + width - size, box.top + height - size, size, size, 0, 90);
    path.AddArc(box.left, box.top + height - size, size, size, 90, 90);
    path.CloseFigure();
}

Gdiplus::Color Opaque(COLORREF color) { return {GetRValue(color), GetGValue(color), GetBValue(color)}; }

} // namespace

DrawingSession::DrawingSession() {
    const Gdiplus::GdiplusStartupInput input;
    Gdiplus::GdiplusStartup(&token_, &input, nullptr);
    // Only for this process: nothing is installed.
    constexpr int kFonts[] = {IDR_FONT_UI, IDR_FONT_MEDIUM, IDR_FONT_BOLD};
    for (std::size_t i = 0; i < std::size(kFonts); ++i) {
        const HRSRC found = FindResourceW(nullptr, MAKEINTRESOURCEW(kFonts[i]), RT_RCDATA);
        const HGLOBAL loaded = found ? LoadResource(nullptr, found) : nullptr;
        DWORD count = 0;
        if (loaded) fonts_[i] = AddFontMemResourceEx(LockResource(loaded), SizeofResource(nullptr, found), nullptr, &count);
    }
}

DrawingSession::~DrawingSession() {
    for (const HANDLE font : fonts_) {
        if (font) RemoveFontMemResourceEx(font);
    }
    Gdiplus::GdiplusShutdown(token_);
}

Fonts::Fonts(UINT dpi) {
    NONCLIENTMETRICSW metrics{sizeof metrics};
    SystemParametersInfoForDpi(SPI_GETNONCLIENTMETRICS, sizeof metrics, &metrics, 0, dpi);
    const LOGFONTW base = metrics.lfMessageFont;
    // By full name: the installed family may have other cuts of the same weight.
    const auto make = [&](int pixels, int weight) {
        LOGFONTW font = base;
        wcscpy_s(font.lfFaceName, weight == FW_BOLD ? L"Isotherm Sans Bold" : weight == FW_MEDIUM ? L"Isotherm Sans Medium" : kUiFont);
        font.lfQuality = CLEARTYPE_NATURAL_QUALITY;
        if (pixels) font.lfHeight = -MulDiv(pixels, static_cast<int>(dpi), 96);
        font.lfWeight = weight;
        return font;
    };
    const auto create = [](const LOGFONTW& font) { return platform::UniqueGdi<HFONT>(CreateFontIndirectW(&font)); };
    text = create(make(0, FW_MEDIUM));
    strong = create(make(0, FW_BOLD));
    caption = create(make(11, FW_MEDIUM));
    key = create(make(10, FW_BOLD));
    large = create(make(17, FW_NORMAL));
}

Painter::Painter(HDC target, const RECT& area, HWND window)
    : target_(target), area_(area), window_(window ? window : WindowFromDC(target)), dc_(CreateCompatibleDC(target)) {
    BITMAPINFO info{{sizeof(BITMAPINFOHEADER), std::max(1L, area.right - area.left), -std::max(1L, area.bottom - area.top), 1, 32, BI_RGB}, {}};
    void* bits = nullptr;
    bitmap_.reset(CreateDIBSection(dc_, &info, DIB_RGB_COLORS, &bits, nullptr, 0));
    pixels_ = static_cast<std::uint32_t*>(bits);
    before_ = SelectObject(dc_, bitmap_.get());
    SetWindowOrgEx(dc_, area.left, area.top, nullptr);
    SetBkMode(dc_, TRANSPARENT);
}

Painter::~Painter() {
    const LONG width = area_.right - area_.left, height = area_.bottom - area_.top;
    if (pixels_ && width > 0 && height > 0 && HasGlass(window_) && !IsSolid(window_)) {
        GdiFlush();
        TintPixels(pixels_, static_cast<std::size_t>(width) * static_cast<std::size_t>(height), CurrentTheme().bar, GlassTint());
    }
    BitBlt(target_, area_.left, area_.top, width, height, dc_, area_.left, area_.top, SRCCOPY);
    SelectObject(dc_, before_);
    DeleteDC(dc_);
}

void Painter::Fill(const RECT& box, COLORREF color) { FillRect(dc_, &box, ThemeBrush(color)); }

void Painter::Round(const RECT& box, int radius, COLORREF fill, COLORREF border, bool flat) {
    Gdiplus::Graphics graphics(dc_);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    Gdiplus::GraphicsPath path;
    ShapePath(path, box, radius * 8 / 5);
    const Theme& theme = CurrentTheme();
    // Light from above, as on a drop of glass. Not on plain frames or in contrast themes.
    const bool sheen = !flat && radius > 0 && theme.raised != theme.bar && box.bottom - box.top > 6;
    const COLORREF white = RGB(255, 255, 255), top = sheen ? Mix(white, fill, theme.dark ? 9 : 40) : fill, rim = sheen ? Mix(white, border, theme.dark ? 30 : 45) : border;
    const Gdiplus::Point from(0, box.top - 1), to(0, box.bottom + 1);
    const Gdiplus::LinearGradientBrush brush(from, to, Opaque(top), Opaque(fill)), edge(from, to, Opaque(rim), Opaque(border));
    const Gdiplus::Pen pen(&edge);
    graphics.FillPath(&brush, &path);
    graphics.DrawPath(&pen, &path);
}

void Painter::Text(std::wstring_view text, RECT box, HFONT font, COLORREF color, UINT format) {
    const HGDIOBJ before = SelectObject(dc_, font);
    SetTextColor(dc_, color);
    DrawTextW(dc_, text.data(), static_cast<int>(text.size()), &box, format | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(dc_, before);
}

void Painter::Paragraph(std::wstring_view text, RECT box, HFONT font, COLORREF color) {
    const HGDIOBJ before = SelectObject(dc_, font);
    SetTextColor(dc_, color);
    DrawTextW(dc_, text.data(), static_cast<int>(text.size()), &box, DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS);
    SelectObject(dc_, before);
}

int ParagraphHeight(std::wstring_view text, HFONT font, int width) {
    if (text.empty()) return 0;
    const HDC dc = GetDC(nullptr);
    const HGDIOBJ before = SelectObject(dc, font);
    RECT box{0, 0, width, 0};
    DrawTextW(dc, text.data(), static_cast<int>(text.size()), &box, DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS | DT_CALCRECT);
    SelectObject(dc, before);
    ReleaseDC(nullptr, dc);
    return box.bottom;
}

void Painter::Picture(HICON icon, const RECT& box, int size) {
    if (icon) DrawIconEx(dc_, (box.left + box.right - size) / 2, (box.top + box.bottom - size) / 2, icon, size, size, 0, nullptr, DI_NORMAL);
}

void Painter::Symbol(Icon icon, const RECT& box, int size, COLORREF ink, COLORREF soft, COLORREF behind) {
    constexpr float kGrid = 24, kThin = 1.6f, kWide = 2.2f;
    Gdiplus::Graphics graphics(dc_);
    graphics.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    graphics.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHalf);
    const float scale = static_cast<float>(size) / kGrid;
    // Relative to this Painter's area, as GDI+ also follows the window origin.
    graphics.TranslateTransform(static_cast<float>((box.left + box.right - size) / 2), static_cast<float>((box.top + box.bottom - size) / 2));
    graphics.ScaleTransform(scale, scale);
    std::string_view shapes = IconShapes(icon);
    while (!shapes.empty()) {
        const std::size_t end = std::min(shapes.find('|'), shapes.size());
        std::string_view shape = shapes.substr(0, end);
        shapes.remove_prefix(std::min(end + 1, shapes.size()));
        const char how = shape[0];
        shape.remove_prefix(1);
        const auto number = [&] {
            const std::size_t start = shape.find_first_of("0123456789.-");
            float value = 0;
            if (start == std::string_view::npos) return shape = {}, value;
            const auto read = std::from_chars(shape.data() + start, shape.data() + shape.size(), value);
            shape.remove_prefix(static_cast<std::size_t>(read.ptr - shape.data()));
            return value;
        };
        const auto point = [&] {
            const float x = number();
            return Gdiplus::PointF(x, number());
        };
        Gdiplus::GraphicsPath path;
        Gdiplus::PointF at;
        while (!shape.empty()) {
            const char command = shape[0];
            shape.remove_prefix(1);
            const auto line = [&](Gdiplus::PointF to) {
                path.AddLine(at, to);
                at = to;
            };
            switch (command) {
            case 'M': path.StartFigure(); at = point(); break;
            case 'L': line(point()); break;
            case 'H': line({number(), at.Y}); break;
            case 'V': line({at.X, number()}); break;
            case 'C': {
                const Gdiplus::PointF first = point(), second = point(), to = point();
                path.AddBezier(at, first, second, to);
                at = to;
                break;
            }
            case 'Z': path.CloseFigure(); break;
            case 'O': {
                const Gdiplus::PointF middle = point();
                const float radius = number();
                path.AddEllipse(middle.X - radius, middle.Y - radius, 2 * radius, 2 * radius);
                break;
            }
            case 'R': {
                const Gdiplus::PointF corner = point(), extent = point();
                const float size2 = 2 * number(), right = corner.X + extent.X - size2, bottom = corner.Y + extent.Y - size2;
                path.AddArc(corner.X, corner.Y, size2, size2, 180, 90);
                path.AddArc(right, corner.Y, size2, size2, 270, 90);
                path.AddArc(right, bottom, size2, size2, 0, 90);
                path.AddArc(corner.X, bottom, size2, size2, 90, 90);
                path.CloseFigure();
                break;
            }
            default: break; // Spaces.
            }
        }
        if (how == 'f' || how == 'd') {
            const Gdiplus::SolidBrush brush(Opaque(how == 'f' ? soft : ink));
            graphics.FillPath(&brush, &path);
        } else {
            Gdiplus::Pen pen(Opaque(how == 'p' ? behind : ink), how == 's' ? kThin : kWide);
            pen.SetLineCap(Gdiplus::LineCapRound, Gdiplus::LineCapRound, Gdiplus::DashCapRound);
            pen.SetLineJoin(Gdiplus::LineJoinRound);
            graphics.DrawPath(&pen, &path);
        }
    }
}

int Painter::Width(std::wstring_view text, HFONT font) const {
    const HGDIOBJ before = SelectObject(dc_, font);
    SIZE size{};
    GetTextExtentPoint32W(dc_, text.data(), static_cast<int>(text.size()), &size);
    SelectObject(dc_, before);
    return size.cx;
}

namespace {

LRESULT CALLBACK Label(HWND label, UINT message, WPARAM w, LPARAM l, UINT_PTR id, DWORD_PTR) {
    if (message == WM_NCDESTROY) RemoveWindowSubclass(label, Label, id);
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_SETTEXT) { // The control would draw the new text itself, at once.
        const LRESULT result = DefWindowProcW(label, message, w, l);
        InvalidateRect(label, nullptr, FALSE);
        NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, label, OBJID_WINDOW, CHILDID_SELF); // For screen readers.
        return result;
    }
    if (message != WM_PAINT) return DefSubclassProc(label, message, w, l);
    RECT box;
    GetClientRect(label, &box);
    std::wstring text(static_cast<std::size_t>(GetWindowTextLengthW(label)), L'\0');
    GetWindowTextW(label, text.data(), static_cast<int>(text.size()) + 1);
    PAINTSTRUCT paint;
    {
        Painter painter(BeginPaint(label, &paint), box, label);
        painter.Fill(box, CurrentTheme().bar);
        painter.Text(text, box, reinterpret_cast<HFONT>(SendMessageW(label, WM_GETFONT, 0, 0)), CurrentTheme().text, DT_LEFT | DT_NOPREFIX);
    }
    EndPaint(label, &paint);
    return 0;
}

} // namespace

void DrawLabel(HWND label) { SetWindowSubclass(label, Label, 1, 0); }

std::optional<LRESULT> DrawButton(const NMHDR& header) {
    if (header.code != NM_CUSTOMDRAW) return {};
    wchar_t type[16] = {};
    GetClassNameW(header.hwndFrom, type, ARRAYSIZE(type));
    if (_wcsicmp(type, WC_BUTTONW) != 0) return {};
    const auto& draw = reinterpret_cast<const NMCUSTOMDRAW&>(header);
    if (draw.dwDrawStage != CDDS_PREPAINT && draw.dwDrawStage != CDDS_PREERASE) return CDRF_DODEFAULT;

    const Theme& theme = CurrentTheme();
    const HWND button = header.hwndFrom;
    const LONG kind = GetWindowLongW(button, GWL_STYLE) & BS_TYPEMASK;
    const bool focus = draw.uItemState & CDIS_FOCUS;
    const bool main = kind == BS_DEFPUSHBUTTON || (kind == BS_PUSHBUTTON && focus), on = SendMessageW(button, BM_GETCHECK, 0, 0) == BST_CHECKED;
    const bool disabled = !IsWindowEnabled(button), hot = draw.uItemState & (CDIS_HOT | CDIS_SELECTED);
    const int dpi = static_cast<int>(GetDpiForWindow(button));
    wchar_t text[64] = {};
    GetWindowTextW(button, text, ARRAYSIZE(text));
    RECT box;
    GetClientRect(button, &box);
    Painter painter(draw.hdc, box, button);
    painter.Fill(box, theme.bar);
    const COLORREF fill = disabled ? theme.bar : main ? theme.accent : on ? theme.accentSoft : hot ? theme.hover : theme.raised;
    const COLORREF ink = disabled ? theme.muted : main ? theme.onAccent : on ? theme.accent : theme.text;
    painter.Round(box, MulDiv(5, dpi, 96), fill, disabled ? theme.line : focus ? theme.text : main || on ? theme.accent : theme.line);
    UINT across = DT_CENTER;
    if (const int side = MulDiv(14, dpi, 96); kind == BS_AUTOCHECKBOX && box.right >= MulDiv(130, dpi, 96)) { // Room for a real check mark.
        const RECT mark{side * 5 / 7, (box.bottom - side) / 2, side * 5 / 7 + side, (box.bottom - side) / 2 + side};
        painter.Round(mark, side / 4, on ? theme.accent : theme.bar, on ? theme.accent : theme.muted);
        if (on) painter.Text(L"\x2713", mark, reinterpret_cast<HFONT>(SendMessageW(button, WM_GETFONT, 0, 0)), theme.onAccent, DT_CENTER | DT_NOPREFIX | DT_NOCLIP);
        box.left = mark.right + side / 2;
        across = DT_LEFT;
    }
    const bool hideKeys = SendMessageW(button, WM_QUERYUISTATE, 0, 0) & UISF_HIDEACCEL;
    painter.Text(text, box, reinterpret_cast<HFONT>(SendMessageW(button, WM_GETFONT, 0, 0)), ink, across | (hideKeys ? DT_HIDEPREFIX : 0));
    return CDRF_SKIPDEFAULT;
}

} // namespace mdpp::ui
