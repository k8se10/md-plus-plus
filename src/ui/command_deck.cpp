#include "command_deck.h"

#include <commctrl.h>
#include <windowsx.h>

#include <algorithm>

#include "command_layers.h"
#include "theme.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kClass[] = L"MDPlusPlusCommandDeck";
constexpr int kMargin = 8, kGap = 4, kRadius = 6;

} // namespace

bool CommandDeck::Create(HWND parent, HINSTANCE instance, Events events) {
    events_ = std::move(events);
    WNDCLASSEXW wc{sizeof wc};
    wc.lpfnWndProc = Procedure;
    wc.hInstance = instance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    RegisterClassExW(&wc);
    window_ = CreateWindowExW(0, kClass, L"Commands", WS_CHILD | WS_CLIPSIBLINGS, 0, 0, 0, 0, parent, nullptr, instance, this);
    if (!window_) return false;
    tip_ = CreateWindowExW(WS_EX_TOPMOST, TOOLTIPS_CLASSW, nullptr, WS_POPUP | TTS_ALWAYSTIP | TTS_NOPREFIX, 0, 0, 0, 0, window_, nullptr, instance, nullptr);
    TTTOOLINFOW tool{sizeof tool, TTF_IDISHWND | TTF_SUBCLASS, window_, reinterpret_cast<UINT_PTR>(window_)};
    tool.lpszText = LPSTR_TEXTCALLBACKW;
    SendMessageW(tip_, TTM_ADDTOOLW, 0, reinterpret_cast<LPARAM>(&tool));
    return true;
}

void CommandDeck::SetFonts(const Fonts* fonts, UINT dpi) {
    fonts_ = fonts;
    dpi_ = dpi;
    ThemeControl(tip_);
    Arrange();
}

void CommandDeck::Show(std::vector<LayerTab> layers, std::vector<Tile> tiles) {
    if (layers == layers_ && tiles == tiles_) return;
    const bool other = layers != layers_;
    layers_ = std::move(layers);
    tiles_ = std::move(tiles);
    if (other) hot_.reset(), pressed_.reset(), capturing_.reset(), cursor_ = 0;
    cursor_ = std::min(cursor_, tiles_.empty() ? 0 : tiles_.size() - 1);
    Arrange();
}

void CommandDeck::SetAltHeld(bool held) {
    if (altHeld_ == held) return;
    altHeld_ = held;
    InvalidateRect(window_, nullptr, FALSE);
}

RECT CommandDeck::OnScreen(RECT box) const {
    RECT client;
    GetClientRect(window_, &client);
    if (!IntersectRect(&box, &box, &client)) return {};
    MapWindowPoints(window_, nullptr, reinterpret_cast<POINT*>(&box), 2);
    return box;
}

RECT CommandDeck::TilesBox() const {
    RECT all{};
    for (const Place& place : places_) {
        if (!place.layer) UnionRect(&all, &all, &place.box);
    }
    return OnScreen(all);
}

RECT CommandDeck::KeyBox(char key) const {
    for (const Place& place : places_) {
        if (!place.layer && tiles_[place.index].key == key && tiles_[place.index].enabled) return OnScreen(place.box);
    }
    return {};
}

RECT CommandDeck::LayerBox(int number) const {
    for (const Place& place : places_) {
        if (place.layer && layers_[place.index].number == number) return OnScreen(place.box);
    }
    return {};
}

COLORREF CommandDeck::Color() const {
    const auto active = std::ranges::find(layers_, true, &LayerTab::active);
    return active == layers_.end() ? CurrentTheme().accent : CurrentTheme().Of(active->tint);
}

void CommandDeck::TakeFocus() {
    SetFocus(window_);
    Announce();
}

void CommandDeck::Announce() const {
    if (cursor_ >= tiles_.size()) return;
    const Tile& tile = tiles_[cursor_];
    SetWindowTextW(window_, (std::wstring(tile.name) + (tile.lit ? L", on" : L"") + (tile.enabled ? L"" : L", not available here")).c_str());
    NotifyWinEvent(EVENT_OBJECT_NAMECHANGE, window_, OBJID_CLIENT, CHILDID_SELF);
}

void CommandDeck::MoveCursor(int steps) {
    if (tiles_.empty()) return;
    const int count = static_cast<int>(tiles_.size());
    cursor_ = static_cast<std::size_t>((static_cast<int>(cursor_) + steps + count) % count);
    Announce();
    InvalidateRect(window_, nullptr, FALSE);
}

bool CommandDeck::HandleKey(UINT key) {
    const auto run = [&](std::size_t tile) {
        if (tile >= tiles_.size() || !tiles_[tile].enabled) {
            MessageBeep(MB_OK);
            return;
        }
        const std::size_t action = tiles_[tile].action;
        events_.leave(); // First: the command works on whatever has the focus.
        events_.run(action);
    };
    const auto changeLayer = [&](int steps) {
        const auto active = std::ranges::find(layers_, true, &LayerTab::active);
        if (active == layers_.end()) return;
        const int count = static_cast<int>(layers_.size()), at = static_cast<int>(active - layers_.begin());
        events_.showLayer(layers_[static_cast<std::size_t>((at + steps + count) % count)].number);
        Announce();
    };
    switch (key) {
    case VK_LEFT: MoveCursor(-1); return true;
    case VK_RIGHT: MoveCursor(1); return true;
    case VK_UP: changeLayer(-1); return true;
    case VK_DOWN: changeLayer(1); return true;
    case VK_TAB: changeLayer(GetKeyState(VK_SHIFT) < 0 ? -1 : 1); return true;
    case VK_HOME: MoveCursor(-static_cast<int>(cursor_)); return true;
    case VK_END: MoveCursor(-static_cast<int>(cursor_) - 1); return true;
    case VK_RETURN: run(cursor_); return true;
    case VK_ESCAPE: events_.leave(); return true;
    default: break;
    }
    return false;
}

void CommandDeck::TakeKey(UINT key) {
    const std::size_t action = *capturing_;
    if (key == VK_SHIFT || key == VK_CONTROL || key == VK_MENU) return; // Alt+letter works as well as the letter.
    if (key != VK_ESCAPE && (key > 'Z' || !KeyMap::Usable(static_cast<char>(key)))) {
        MessageBeep(MB_OK); // A menu has this letter; wait for another.
        return;
    }
    capturing_.reset();
    InvalidateRect(window_, nullptr, FALSE);
    if (key != VK_ESCAPE && events_.assignKey) events_.assignKey(action, static_cast<char>(key));
}

void CommandDeck::Arrange() {
    places_.clear();
    if (!fonts_ || !window_) return;
    RECT client;
    GetClientRect(window_, &client);
    const HDC dc = GetDC(window_);
    {
        Painter measure(dc, {0, 0, 1, 1});
        // In a narrow window the layers lose their names first, then spare room
        // goes, and the names of the commands only when nothing else is left.
        struct Fit {
            bool layerNames;
            int narrow; // The width of a command without a name; 0 shows names.
            int least, around;
        };
        for (const auto& [layerNames, narrow, least, around] : {Fit{true, 0, 64, 14}, Fit{false, 0, 64, 14}, Fit{false, 0, 46, 8}, Fit{false, 46, 0, 0}, Fit{false, 40, 0, 0}, Fit{false, 34, 0, 0}}) {
            const bool compact = narrow != 0;
            compact_ = compact;
            layerNames_ = layerNames;
            places_.clear();
            int x = Scale(kMargin);
            const int top = Scale(5), bottom = Height() - Scale(6);
            for (std::size_t i = 0; i < layers_.size(); ++i) {
                const bool named = layerNames || layers_[i].active;
                const int width = Scale(34) + (named ? measure.Width(layers_[i].name, layers_[i].active ? fonts_->strong.get() : fonts_->text.get()) + Scale(8) : 0);
                const int middle = (top + bottom) / 2, half = Scale(18);
                places_.push_back({{x, middle - half, x + width, middle + half}, true, i});
                x += width + Scale(2);
            }
            x += Scale(16);
            for (std::size_t i = 0; i < tiles_.size(); ++i) {
                const int width = compact ? Scale(narrow) : std::max(Scale(least), measure.Width(tiles_[i].name, fonts_->caption.get()) + Scale(around));
                places_.push_back({{x, top, x + width, bottom}, false, i});
                x += width + Scale(least < 64 ? 2 : kGap);
            }
            if (x <= client.right) break;
        }
        measure.Fill({0, 0, 1, 1}, CurrentTheme().bar);
    }
    ReleaseDC(window_, dc);
    InvalidateRect(window_, nullptr, FALSE);
}

void CommandDeck::Paint(HDC dc) {
    if (!fonts_) return;
    const Theme& theme = CurrentTheme();
    RECT client;
    GetClientRect(window_, &client);
    Painter painter(dc, client);
    painter.Fill(client, theme.bar);
    painter.Fill({0, client.bottom - 1, client.right, client.bottom}, theme.line);
    const auto keyCap = [&](RECT box, wchar_t letter, COLORREF color) {
        painter.Round(box, Scale(4), color, color);
        painter.Text(std::wstring_view(&letter, 1), box, fonts_->key.get(), theme.page);
    };
    const bool focused = Focused(), keysLit = altHeld_ || focused;
    COLORREF tint = theme.accent;
    for (const LayerTab& layer : layers_) {
        if (layer.active) tint = theme.Of(layer.tint);
    }

    // The layers sit in one tray, so they read as a single switch.
    const auto firstTile = std::ranges::find(places_, false, &Place::layer);
    if (firstTile != places_.begin()) {
        const RECT first = places_.front().box, last = std::prev(firstTile)->box;
        painter.Round({first.left - Scale(2), first.top - Scale(2), last.right + Scale(2), last.bottom + Scale(2)}, Scale(kRadius + 2), theme.hover, theme.hover);
    }
    for (std::size_t i = 0; i < places_.size(); ++i) {
        const Place& place = places_[i];
        const RECT& box = place.box;
        const bool hot = hot_ == i;
        if (place.layer) {
            const LayerTab& layer = layers_[place.index];
            const COLORREF own = theme.Of(layer.tint), back = layer.active ? theme.raised : theme.hover;
            if (layer.active) painter.Round(box, Scale(kRadius), theme.raised, own);
            const int size = Scale(20), y = (box.top + box.bottom - size) / 2, x = box.left + Scale(7);
            const RECT symbol{x, y, x + size, y + size};
            if (keysLit) keyCap({x + 1, y + 1, x + size - 1, y + size - 1}, static_cast<wchar_t>(L'0' + layer.number), own);
            else painter.Symbol(layer.icon, symbol, size, own, Mix(own, back, 25), back);
            painter.Text(layerNames_ || layer.active ? layer.name : L"", {x + size + Scale(7), box.top, box.right, box.bottom},
                         layer.active ? fonts_->strong.get() : fonts_->text.get(), layer.active || hot ? theme.text : theme.muted, DT_LEFT);
            continue;
        }
        const Tile& tile = tiles_[place.index];
        if (capturing_ == place.index) {
            painter.Round(box, Scale(kRadius), Mix(tint, theme.bar, 20), tint);
            painter.Text(L"Press a letter", {box.left + 2, box.top, box.right - 2, box.bottom}, fonts_->caption.get(), theme.text);
            continue;
        }
        // Quiet until it matters: only what is on, chosen or under the mouse gets a box.
        const bool chosen = focused && cursor_ == place.index;
        COLORREF back = theme.bar;
        if (tile.lit) back = Mix(tint, theme.bar, 22);
        else if (tile.enabled && pressed_ == i) back = theme.line;
        else if (chosen || (hot && tile.enabled)) back = theme.hover;
        if (back != theme.bar || chosen) painter.Round(box, Scale(kRadius), back, chosen || tile.lit ? tint : back);
        if (chosen) painter.Round({box.left + 1, box.top + 1, box.right - 1, box.bottom - 1}, Scale(kRadius - 1), back, tint);
        const COLORREF ink = tile.enabled ? tint : Mix(theme.muted, theme.bar, 55);
        const RECT symbol{box.left, box.top + Scale(compact_ ? 13 : 4), box.right, compact_ ? box.bottom - Scale(5) : box.bottom - Scale(19)};
        painter.Symbol(tile.icon, symbol, Scale(26), ink, Mix(ink, back, 25), back);
        if (!compact_) painter.Text(tile.name, {box.left, box.bottom - Scale(20), box.right, box.bottom - Scale(4)}, fonts_->caption.get(), tile.enabled ? theme.text : theme.muted);
        const int size = Scale(16);
        const RECT corner{box.left + Scale(3), box.top + Scale(3), box.left + Scale(3) + size, box.top + Scale(3) + size};
        const auto letter = static_cast<wchar_t>(tile.key);
        if (keysLit && tile.enabled) keyCap(corner, letter, tint);
        else painter.Text(std::wstring_view(&letter, 1), corner, fonts_->key.get(), Mix(theme.muted, back, tile.enabled ? 85 : 45));
    }
}

std::optional<std::size_t> CommandDeck::PlaceAt(POINT point) const {
    const auto found = std::ranges::find_if(places_, [&](const Place& place) { return PtInRect(&place.box, point); });
    return found == places_.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - places_.begin()));
}

void CommandDeck::SetHot(std::optional<std::size_t> place) {
    if (hot_ == place) return;
    hot_ = place;
    SendMessageW(tip_, TTM_POP, 0, 0);
    InvalidateRect(window_, nullptr, FALSE);
}

void CommandDeck::OpenTileMenu(std::size_t action, POINT screen) {
    enum { kChange = 1, kReset };
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kChange, (L"&Change the Key for " + std::wstring(tiles_[action].name) + L"...").c_str());
    AppendMenuW(menu, MF_STRING, kReset, L"&Reset All Keys");
    const int chosen = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON, screen.x, screen.y, 0, window_, nullptr);
    DestroyMenu(menu);
    if (chosen == kChange) capturing_ = action;
    if (chosen == kReset && events_.resetKeys) events_.resetKeys();
    InvalidateRect(window_, nullptr, FALSE);
}

LRESULT CALLBACK CommandDeck::Procedure(HWND window, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_NCCREATE) {
        auto* self = static_cast<CommandDeck*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<CommandDeck*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->Handle(message, w, l) : DefWindowProcW(window, message, w, l);
}

LRESULT CommandDeck::Handle(UINT message, WPARAM w, LPARAM l) {
    const POINT point{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
    switch (message) {
    case WM_SIZE: Arrange(); return 0;
    case WM_SETFOCUS:
    case WM_KILLFOCUS: InvalidateRect(window_, nullptr, FALSE); return 0;
    case WM_GETDLGCODE: return DLGC_WANTALLKEYS;
    case WM_KEYDOWN:
        if (HandleKey(static_cast<UINT>(w))) return 0;
        // Typing never runs a command: only Alt and a letter does. Whoever types
        // here tapped Alt by accident, so it goes into the document.
        if ((MapVirtualKeyW(static_cast<UINT>(w), MAPVK_VK_TO_CHAR) || w == VK_DELETE) && GetKeyState(VK_CONTROL) >= 0) {
            events_.leave();
            if (const HWND typed = GetFocus(); typed && typed != window_) PostMessageW(typed, message, w, l);
            return 0;
        }
        break;
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: {
        PAINTSTRUCT paint;
        Paint(BeginPaint(window_, &paint));
        EndPaint(window_, &paint);
        return 0;
    }
    case WM_MOUSEMOVE: {
        SetHot(PlaceAt(point));
        TRACKMOUSEEVENT track{sizeof track, TME_LEAVE, window_, 0};
        TrackMouseEvent(&track);
        return 0;
    }
    case WM_MOUSELEAVE: SetHot({}); return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK:
        capturing_.reset();
        pressed_ = PlaceAt(point);
        SetCapture(window_);
        InvalidateRect(window_, nullptr, FALSE);
        return 0;
    case WM_LBUTTONUP: {
        const auto place = PlaceAt(point);
        const bool click = place && pressed_ == place;
        pressed_.reset();
        ReleaseCapture();
        InvalidateRect(window_, nullptr, FALSE);
        if (!click) return 0;
        const Place chosen = places_[*place]; // The deck may change while this runs.
        if (chosen.layer) events_.showLayer(layers_[chosen.index].number);
        else if (tiles_[chosen.index].enabled) events_.run(tiles_[chosen.index].action);
        return 0;
    }
    case WM_CAPTURECHANGED: pressed_.reset(); return 0;
    case WM_RBUTTONUP:
        if (const auto place = PlaceAt(point); place && !places_[*place].layer) {
            POINT screen = point;
            ClientToScreen(window_, &screen);
            OpenTileMenu(places_[*place].index, screen);
        }
        return 0;
    case WM_NOTIFY: {
        auto& header = *reinterpret_cast<NMHDR*>(l);
        if (header.code != TTN_GETDISPINFOW) break;
        tipText_.clear();
        if (hot_ && !Capturing()) {
            const Place& place = places_[*hot_];
            tipText_ = place.layer ? std::wstring(layers_[place.index].name) + L" commands   Alt+" + std::to_wstring(layers_[place.index].number)
                                   : std::wstring(tiles_[place.index].name) + L"   Alt+" + static_cast<wchar_t>(tiles_[place.index].key) + L"   (right-click to change the key)";
        }
        reinterpret_cast<NMTTDISPINFOW&>(header).lpszText = tipText_.data();
        return 0;
    }
    default: break;
    }
    return DefWindowProcW(window_, message, w, l);
}

} // namespace mdpp::ui
