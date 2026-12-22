// The app's own title bar: icon, menus, document name and window buttons in one
// row. Windows still sees a caption, so dragging, double-clicking, snapping and
// the snap layouts of the maximize button work as in any window.
#pragma once

#include <windows.h>

#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "painter.h"

namespace mdpp::ui {

class TitleBar {
public:
    // Each entry of the menu becomes a button. leave: give the focus back to the document.
    bool Create(HWND parent, HINSTANCE instance, HMENU menu, std::function<void()> leave);
    void SetFonts(const Fonts* fonts, UINT dpi);
    bool HasMenu(wchar_t letter) const; // Opened by Alt and this letter.
    void SetDocument(std::wstring name, std::wstring folder);
    int Height() const { return Scale(36); }
    void Layout();
    void Paint(Painter& painter); // The part that is not menu buttons.
    void FocusMenus();            // As F10 does.
    // Offer every message of the window here first. A value: handled.
    std::optional<LRESULT> Handle(UINT message, WPARAM w, LPARAM l);

private:
    static LRESULT CALLBACK Button(HWND button, UINT message, WPARAM w, LPARAM l, UINT_PTR index, DWORD_PTR self);
    static LRESULT CALLBACK InMenu(int code, WPARAM w, LPARAM l);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    RECT CaptionButton(int hit) const; // HTMINBUTTON, HTMAXBUTTON or HTCLOSE.
    LRESULT HitTest(LPARAM l) const;
    void Open(std::size_t index, bool keyboard);
    void DrawMenuButton(const DRAWITEMSTRUCT& item) const;
    void WindowMenu(POINT at); // Move, size, close and so on.
    void Hover(LRESULT hit);
    void Refresh() const;

    HWND window_ = nullptr;
    HMENU menu_ = nullptr;
    std::function<void()> leave_;
    const Fonts* fonts_ = nullptr;
    UINT dpi_ = 96;
    std::vector<HWND> buttons_;
    std::vector<std::wstring> labels_;
    std::wstring name_, folder_;
    LRESULT hot_ = HTNOWHERE, pressed_ = HTNOWHERE;
    HWND hotMenu_ = nullptr;
    bool active_ = true;
    // While a menu is open:
    int open_ = -1, next_ = -1;
    HMENU chosenIn_ = nullptr; // The menu the marked entry is in,
    bool opensMore_ = false;   // and whether it leads to another menu.
};

} // namespace mdpp::ui
