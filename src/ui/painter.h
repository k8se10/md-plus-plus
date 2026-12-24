// Flicker-free drawing for the app's own controls: smooth shapes and Windows'
// own text rendering.
#pragma once

#include <windows.h>

#include <memory>
#include <cstdint>
#include <optional>
#include <string_view>

#include "../platform/win32.h"
#include "icons.h"

namespace mdpp::ui {

// Keep one alive for as long as anything is drawn.
inline constexpr wchar_t kUiFont[] = L"Isotherm Sans UI"; // Built into the app; there while a DrawingSession is.

class DrawingSession {
public:
    DrawingSession();
    ~DrawingSession();
    DrawingSession(const DrawingSession&) = delete;
    DrawingSession& operator=(const DrawingSession&) = delete;

private:
    ULONG_PTR token_ = 0;
    HANDLE fonts_[3] = {};
};

struct Fonts {
    explicit Fonts(UINT dpi);
    platform::UniqueGdi<HFONT> text, strong, caption, key; // Interface text.
    platform::UniqueGdi<HFONT> large;                     // Typed into the finder.
};

// Draws to memory and copies to the target when destroyed.
class Painter {
public:
    // window: only needed if the target is not a window's own DC.
    Painter(HDC target, const RECT& area, HWND window = nullptr);
    ~Painter();
    Painter(const Painter&) = delete;
    Painter& operator=(const Painter&) = delete;

    void Fill(const RECT& box, COLORREF color);
    void Round(const RECT& box, int radius, COLORREF fill, COLORREF border, bool flat = false); // Flat: no light on it.
    void Text(std::wstring_view text, RECT box, HFONT font, COLORREF color, UINT format = DT_CENTER | DT_NOPREFIX);
    void Paragraph(std::wstring_view text, RECT box, HFONT font, COLORREF color); // As many lines as it takes.
    // Fills a square in the middle of the box. behind: what it is drawn on.
    void Symbol(Icon icon, const RECT& box, int size, COLORREF ink, COLORREF soft, COLORREF behind);
    void Picture(HICON icon, const RECT& box, int size); // Also in the middle.
    int Width(std::wstring_view text, HFONT font) const;

private:
    HDC target_;
    RECT area_;
    HWND window_;
    HDC dc_;
    std::uint32_t* pixels_ = nullptr;
    platform::UniqueGdi<HBITMAP> bitmap_;
    HGDIOBJ before_;
};

int ParagraphHeight(std::wstring_view text, HFONT font, int width); // Of Painter::Paragraph.

// Draws a one-line label through Painter from now on, so it can lie on glass.
void DrawLabel(HWND label);

// Draws a standard push button or check box in the app's look. For NM_CUSTOMDRAW;
// empty if the notification is about something else.
std::optional<LRESULT> DrawButton(const NMHDR& header);

} // namespace mdpp::ui
