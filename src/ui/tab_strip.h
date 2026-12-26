// Draws the tab control in the app's look and adds close buttons, a new-tab
// button, middle-click closing and dragging. It stays a standard tab control
// underneath, so its messages and accessibility keep working.
#pragma once

#include <windows.h>

#include <functional>

#include "painter.h"

namespace mdpp::ui {

class TabStrip {
public:
    struct Events {
        std::function<void(std::size_t tab)> close;
        std::function<void()> add;
        std::function<void(std::size_t from, std::size_t to)> move;
    };

    HWND Create(HWND parent, HINSTANCE instance, int id, Events events);
    void SetFonts(const Fonts* fonts, UINT dpi);
    void SetBeside(int tab); // It is on screen too, beside the selected one. -1: none is.
    int TabUnder(POINT screen) const; // -1 for none.

private:
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR self);
    LRESULT Handle(UINT message, WPARAM w, LPARAM l);
    int Scale(int value) const { return MulDiv(value, static_cast<int>(dpi_), 96); }
    int TabAt(POINT point) const; // -1 for none.
    RECT TabRect(int tab) const;
    RECT CloseRect(int tab) const;
    RECT AddRect() const;
    void Paint(HDC dc);

    HWND window_ = nullptr;
    Events events_;
    const Fonts* fonts_ = nullptr;
    UINT dpi_ = 96;
    POINT mouse_{-1, -1};
    int beside_ = -1;
    int closing_ = -1;  // The tab whose close button is held down.
    int dragging_ = -1;
};

} // namespace mdpp::ui
