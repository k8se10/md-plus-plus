#include "theme.h"

#include <commctrl.h>
#include <dwmapi.h>
#include <uxtheme.h>

#include <algorithm>
#include <map>

#include "../platform/win32.h"
#include "glass.h"
#include "painter.h"

namespace mdpp::ui {
namespace {

Theme theme;
std::map<COLORREF, platform::UniqueGdi<HBRUSH>> brushes;

constexpr COLORREF Hex(unsigned rgb) { return RGB(rgb >> 16 & 0xFF, rgb >> 8 & 0xFF, rgb & 0xFF); }

bool HighContrast() {
    HIGHCONTRASTW contrast{sizeof contrast};
    return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0) && contrast.dwFlags & HCF_HIGHCONTRASTON;
}

bool SystemIsDark() {
    DWORD light = 1, size = sizeof light;
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", RRF_RT_REG_DWORD,
                 nullptr, &light, &size);
    return light == 0;
}

// The page and syntax colours are GitHub's, so both modes match.
Theme Light() {
    Theme t{false, Hex(0xFFFFFF), Hex(0xF3F6FB), Hex(0xFFFFFF), Hex(0xE3E9F3), Hex(0xCFD8E6), Hex(0x1F2328), Hex(0x525C6B),
            Hex(0x0B63E5), Hex(0xFFFFFF), Hex(0xDCE9FF), {}, {}};
    t.editor = {t.page, t.text, t.muted, t.accent, Hex(0xC2DBFF), Hex(0xF6F8FA), Hex(0xEFF2F5), Hex(0x0550AE), Hex(0x0969DA), Hex(0xCF222E), Hex(0xAFB8C1), Hex(0xE0A800)};
    // As GitHub colours code: plain, comment, keyword, type, string, number, directive, name, variable, tag, added, removed, error.
    const COLORREF looks[] = {t.text, Hex(0x59636E), Hex(0xCF222E), Hex(0x0550AE), Hex(0x0A3069), Hex(0x0550AE), Hex(0xCF222E), Hex(0x6639BA), Hex(0x953800), Hex(0x116329), Hex(0x116329), Hex(0x82071E), Hex(0xCF222E)};
    std::ranges::copy(looks, t.editor.looks);
    const COLORREF tints[] = {Hex(0x0B63E5), Hex(0x0F766E), Hex(0x8250DF), Hex(0xBC4C00), Hex(0x1A7F37), Hex(0x0B63E5)};
    std::ranges::copy(tints, t.tints);
    return t;
}

Theme Dark() {
    Theme t{true, Hex(0x0D1117), Hex(0x141821), Hex(0x232935), Hex(0x303847), Hex(0x3F4858), Hex(0xEEF3FA), Hex(0xA3ADBD),
            Hex(0x64B5FF), Hex(0x05203A), Hex(0x17395C), {}, {}};
    t.editor = {t.page, t.text, t.muted, t.accent, Hex(0x1F4A78), Hex(0x151B23), Hex(0x1C232C), Hex(0x79C0FF), Hex(0x4493F8), Hex(0xFF7B72), Hex(0x4B535D), Hex(0xFFD33D)};
    const COLORREF looks[] = {t.text, Hex(0x9198A1), Hex(0xFF7B72), Hex(0x79C0FF), Hex(0xA5D6FF), Hex(0x79C0FF), Hex(0xFF7B72), Hex(0xD2A8FF), Hex(0xFFA657), Hex(0x7EE787), Hex(0x7EE787), Hex(0xFFA198), Hex(0xFF7B72)};
    std::ranges::copy(looks, t.editor.looks);
    const COLORREF tints[] = {Hex(0x64B5FF), Hex(0x3DDCC8), Hex(0xC79BFF), Hex(0xFFB067), Hex(0x7BD88F), Hex(0x64B5FF)};
    std::ranges::copy(tints, t.tints);
    return t;
}

Theme Contrast() {
    const COLORREF window = GetSysColor(COLOR_WINDOW), text = GetSysColor(COLOR_WINDOWTEXT), highlight = GetSysColor(COLOR_HIGHLIGHT),
                   onHighlight = GetSysColor(COLOR_HIGHLIGHTTEXT), link = GetSysColor(COLOR_HOTLIGHT);
    const bool dark = GetRValue(window) + GetGValue(window) + GetBValue(window) < 384;
    Theme t{dark, window, window, window, window, text, text, text, highlight, onHighlight, window, {}, {}};
    t.editor = {window, text, text, text, highlight, window, window, text, link, text, text, highlight};
    std::ranges::fill(t.editor.looks, text);
    std::ranges::fill(t.tints, text);
    return t;
}

// Dark menus have no public API. These entry points are the ones File Explorer
// uses; they are looked up at run time and skipped where they do not exist.
void SetMenuMode(bool dark) {
    constexpr DWORD kFirstBuild = 18362; // Before it, 135 was a different function.
    using GetVersionFn = LONG(WINAPI*)(OSVERSIONINFOW*);
    const auto getVersion = reinterpret_cast<GetVersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    OSVERSIONINFOW version{sizeof version};
    if (!getVersion || getVersion(&version) != 0 || version.dwBuildNumber < kFirstBuild) return;
    const HMODULE uxtheme = GetModuleHandleW(L"uxtheme.dll");
    if (!uxtheme) return;
    enum class AppMode { Default, AllowDark, ForceDark, ForceLight };
    const auto setMode = reinterpret_cast<AppMode(WINAPI*)(AppMode)>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(135)));
    const auto flush = reinterpret_cast<void(WINAPI*)()>(GetProcAddress(uxtheme, MAKEINTRESOURCEA(136)));
    if (setMode) setMode(dark ? AppMode::ForceDark : AppMode::ForceLight);
    if (flush) flush();
}

} // namespace

const Theme& CurrentTheme() { return theme; }
Theme PaperTheme() { return Light(); }

void ChooseTheme(ThemeChoice choice) {
    const bool contrast = HighContrast();
    theme = contrast ? Contrast() : choice == ThemeChoice::Dark || (choice == ThemeChoice::System && SystemIsDark()) ? Dark() : Light();
    brushes.clear();
    SetMenuMode(theme.dark && !contrast);
}

COLORREF Mix(COLORREF over, COLORREF under, int percent) {
    const auto part = [&](int a, int b) { return (a * percent + b * (100 - percent)) / 100; };
    return RGB(part(GetRValue(over), GetRValue(under)), part(GetGValue(over), GetGValue(under)), part(GetBValue(over), GetBValue(under)));
}

HBRUSH ThemeBrush(COLORREF color) {
    auto& brush = brushes[color];
    if (!brush) brush.reset(CreateSolidBrush(color));
    return brush.get();
}

void ThemeFrame(HWND window, bool glass) {
    if (glass) ApplyGlass(window);
    constexpr COLORREF kNoColor = 0xFFFFFFFF; // The glass itself shows.
    const COLORREF caption = HasGlass(window) ? kNoColor : theme.bar;
    constexpr DWORD kDarkFrame = 20, kCaptionColor = 35, kCaptionText = 36; // Ignored by versions without them.
    const BOOL dark = theme.dark;
    DwmSetWindowAttribute(window, kDarkFrame, &dark, sizeof dark);
    DwmSetWindowAttribute(window, kCaptionColor, &caption, sizeof caption);
    DwmSetWindowAttribute(window, kCaptionText, &theme.text, sizeof theme.text);
}

void ThemeControl(HWND control) {
    wchar_t type[32] = {};
    GetClassNameW(control, type, ARRAYSIZE(type));
    const bool edit = _wcsicmp(type, WC_EDITW) == 0 && !(GetWindowLongW(control, GWL_STYLE) & ES_MULTILINE); // Those have scroll bars.
    SetWindowTheme(control, theme.dark ? (edit ? L"DarkMode_CFD" : L"DarkMode_Explorer") : L"Explorer", nullptr);
}

} // namespace mdpp::ui
