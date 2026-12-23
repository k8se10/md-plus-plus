#include "glass.h"

#include <dwmapi.h>

#include <algorithm>
#include <cstdlib>

namespace mdpp::ui {
namespace {

constexpr wchar_t kGlass[] = L"MDPlusPlusGlass"; // Window property.
constexpr DWORD kBackdrop = 38;                  // DWMWA_SYSTEMBACKDROP_TYPE, Windows 11 22H2 and later.
constexpr int kNoBackdrop = 1, kAcrylic = 3;
int chosen = 55;

bool Allowed() {
    HIGHCONTRASTW contrast{sizeof contrast};
    if (SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) && contrast.dwFlags & HCF_HIGHCONTRASTON) return false;
    DWORD on = 1, size = sizeof on;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &on, &size);
    return on != 0;
}

} // namespace

void SetGlassTint(int percent) { chosen = std::clamp(percent, 0, kSolid); }

int GlassTint() { return chosen < kSolid && Allowed() ? chosen : kSolid; }

int PageTint() {
    const int tint = GlassTint();
    return tint + (kSolid - tint) * 35 / 100;
}

void ApplyGlass(HWND window) {
    const bool glass = GlassTint() < kSolid;
    const int kind = glass ? kAcrylic : kNoBackdrop;
    const bool shown = SUCCEEDED(DwmSetWindowAttribute(window, kBackdrop, &kind, sizeof kind)) && glass;
    const MARGINS all{-1, -1, -1, -1}, none{};
    DwmExtendFrameIntoClientArea(window, shown ? &all : &none);
    if (shown) SetPropW(window, kGlass, window);
    else RemovePropW(window, kGlass);
}

void WakeGlass(HWND window) {
    if (HasGlass(window)) SendMessageW(window, WM_NCACTIVATE, TRUE, 0);
}

bool HasGlass(HWND window) { return window && GetPropW(GetAncestor(window, GA_ROOT), kGlass); }

void KeepSolid(HWND control) {
    SetWindowLongPtrW(control, GWL_EXSTYLE, GetWindowLongPtrW(control, GWL_EXSTYLE) | WS_EX_LAYERED);
    SetLayeredWindowAttributes(control, 0, 255, LWA_ALPHA);
}

bool IsSolid(HWND control) { return GetWindowLongPtrW(control, GWL_STYLE) & WS_CHILD && GetWindowLongPtrW(control, GWL_EXSTYLE) & WS_EX_LAYERED; }

void TintPixels(std::uint32_t* pixels, std::size_t count, COLORREF drawnOn, int tint) {
    // How far a pixel is from the background says how solid it is: faint surfaces
    // stay glass, text and icons do not. Much more than this gives letters a halo.
    constexpr int kFirmness = 8, kPart = 5;
    const int red = GetRValue(drawnOn), green = GetGValue(drawnOn), blue = GetBValue(drawnOn), least = tint * 255 / kSolid;
    std::uint32_t last = 0, made = 0;
    bool known = false;
    for (std::uint32_t* at = pixels; at != pixels + count; ++at) {
        const std::uint32_t pixel = *at & 0xFFFFFF;
        if (!known || pixel != last) { // Most neighbours are alike.
            const int r = static_cast<int>(pixel >> 16), g = static_cast<int>(pixel >> 8 & 0xFF), b = static_cast<int>(pixel & 0xFF);
            const int distance = std::max({std::abs(r - red), std::abs(g - green), std::abs(b - blue)});
            const int alpha = least + (255 - least) * std::min(255, distance * kFirmness / kPart) / 255, clear = 255 - alpha;
            const auto part = [&](int value, int under) { return static_cast<std::uint32_t>(std::clamp(value - under * clear / 255, 0, alpha)); };
            made = static_cast<std::uint32_t>(alpha) << 24 | part(r, red) << 16 | part(g, green) << 8 | part(b, blue);
            last = pixel;
            known = true;
        }
        *at = made;
    }
}

} // namespace mdpp::ui
