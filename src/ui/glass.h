// Real transparency: Windows blurs what is behind a window, and the app's own
// surfaces are laid over that as tinted glass. Everything is still drawn as if on a
// solid colour; the last step turns that colour see-through and keeps what was
// drawn on it. The tint is how much of the colour stays: dark in dark mode, white
// in light mode.
#pragma once

#include <windows.h>

#include <cstddef>
#include <cstdint>

namespace mdpp::ui {

inline constexpr int kSolid = 100;

void SetGlassTint(int percent); // 0 is the clearest; kSolid turns glass off.
// kSolid too if Windows' transparency effects are off or a contrast theme is on.
int GlassTint();
int PageTint(); // Behind long text: a little more.

void ApplyGlass(HWND window); // A top-level window. Again after the tint changes.
bool HasGlass(HWND window);   // Whether the window it is in shows glass.
void WakeGlass(HWND window);  // Windows shows glass only in windows it thinks are active; say so once shown.
// A standard control draws without transparency; this shows it solid on the glass.
void KeepSolid(HWND control);
bool IsSolid(HWND control); // KeepSolid was called for it.

// Pixels drawn on a solid colour, to be shown on glass instead.
void TintPixels(std::uint32_t* pixels, std::size_t count, COLORREF drawnOn, int tint);

} // namespace mdpp::ui
