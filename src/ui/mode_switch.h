// The View / Edit switch beside the tabs. Does the same as Ctrl+E.
#pragma once

#include <windows.h>

#include <functional>

#include "painter.h"

namespace mdpp::ui {

class ModeSwitch {
public:
    bool Create(HWND parent, HINSTANCE instance, std::function<void()> toggle);
    HWND Window() const { return window_; }
    int Width() const { return MulDiv(188, static_cast<int>(dpi_), 96); }
    void SetFonts(const Fonts* fonts, UINT dpi);
    void Show(bool viewing, bool canView);

private:
    static LRESULT CALLBACK Procedure(HWND window, UINT message, WPARAM w, LPARAM l);
    void Paint(HDC dc);

    HWND window_ = nullptr;
    std::function<void()> toggle_;
    const Fonts* fonts_ = nullptr;
    UINT dpi_ = 96;
    bool viewing_ = false;
    bool canView_ = true;
    bool hot_ = false;
};

} // namespace mdpp::ui
