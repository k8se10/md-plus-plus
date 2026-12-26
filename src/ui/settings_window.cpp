#include "settings_window.h"

#include <commctrl.h>

#include <algorithm>
#include <set>
#include <string>
#include <vector>

#include "commands.h"
#include "dialog.h"

namespace mdpp::ui {
namespace {

constexpr wchar_t kUsualFont[] = L"The usual one";
constexpr int kSmallest = 6, kLargest = 40, kWidest = 16;

struct State {
    editor::WritingOptions& options;
    editor::WritingOptions before;
    const std::function<void(const editor::WritingOptions&)>& show;
    bool ready = false;
};

struct Tick {
    int id;
    const wchar_t* text;
    bool editor::WritingOptions::*value;
};
constexpr Tick kTicks[] = {
    {kSettingsGuess, L"Keep the indentation a file already has", &editor::WritingOptions::guessIndent},
    {kSettingsBrackets, L"Close brackets and quotes for me in code", &editor::WritingOptions::closeBrackets},
    {kSettingsLists, L"Go on with a list when I press Enter", &editor::WritingOptions::lists},
};

// Those in which every letter is equally wide, which code and tables need.
std::set<std::wstring> EvenFonts() {
    std::set<std::wstring> names;
    LOGFONTW all{};
    all.lfCharSet = DEFAULT_CHARSET;
    const HDC dc = GetDC(nullptr);
    EnumFontFamiliesExW(dc, &all, [](const LOGFONTW* font, const TEXTMETRICW*, DWORD, LPARAM result) {
        if ((font->lfPitchAndFamily & 3) == FIXED_PITCH && font->lfFaceName[0] != L'@' && font->lfCharSet != SYMBOL_CHARSET) reinterpret_cast<std::set<std::wstring>*>(result)->insert(font->lfFaceName);
        return 1;
    }, reinterpret_cast<LPARAM>(&names), 0);
    ReleaseDC(nullptr, dc);
    return names;
}

void Read(HWND dialog, State& state) {
    if (!state.ready) return;
    const HWND fonts = GetDlgItem(dialog, kSettingsFont);
    const LRESULT chosen = SendMessageW(fonts, LB_GETCURSEL, 0, 0);
    if (chosen > 0) {
        std::wstring name(static_cast<std::size_t>(SendMessageW(fonts, LB_GETTEXTLEN, static_cast<WPARAM>(chosen), 0)) + 1, L'\0');
        name.resize(static_cast<std::size_t>(SendMessageW(fonts, LB_GETTEXT, static_cast<WPARAM>(chosen), reinterpret_cast<LPARAM>(name.data()))));
        state.options.font = name;
    } else if (chosen == 0) {
        state.options.font.clear();
    }
    // While a number is being typed it can be anything.
    if (const int points = static_cast<int>(GetDlgItemInt(dialog, kSettingsSize, nullptr, FALSE)); points >= kSmallest && points <= kLargest) state.options.points = points;
    if (const int width = static_cast<int>(GetDlgItemInt(dialog, kSettingsTab, nullptr, FALSE)); width >= 1 && width <= kWidest) state.options.indent.width = width;
    state.options.indent.spaces = IsDlgButtonChecked(dialog, kSettingsSpaces) == BST_CHECKED;
    for (const Tick& tick : kTicks) state.options.*tick.value = IsDlgButtonChecked(dialog, tick.id) == BST_CHECKED;
    state.show(state.options);
}

INT_PTR CALLBACK Procedure(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        State& state = *reinterpret_cast<State*>(l);
        const editor::WritingOptions& options = state.options;
        AddControl(dialog, WC_STATICW, L"&Font", 0, {10, 8, 130, 10}, -1);
        const HWND fonts = AddControl(dialog, WC_LISTBOXW, L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, {10, 20, 130, 116}, kSettingsFont, WS_EX_CLIENTEDGE);
        SendMessageW(fonts, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(kUsualFont));
        LRESULT chosen = 0;
        for (const std::wstring& name : EvenFonts()) {
            const LRESULT at = SendMessageW(fonts, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(name.c_str()));
            if (name == options.font) chosen = at;
        }
        SendMessageW(fonts, LB_SETCURSEL, static_cast<WPARAM>(chosen), 0);
        const auto number = [&](const wchar_t* label, int id, int value, long top) {
            AddControl(dialog, WC_STATICW, label, 0, {152, top + 2, 98, 10}, -1);
            AddControl(dialog, WC_EDITW, std::to_wstring(value), WS_TABSTOP | ES_NUMBER | ES_AUTOHSCROLL, {252, top, 30, 13}, id, WS_EX_CLIENTEDGE);
        };
        number(L"Si&ze (6 to 40)", kSettingsSize, options.points, 20);
        number(L"&Width of a tab (1 to 16)", kSettingsTab, options.indent.width, 38);
        AddControl(dialog, WC_BUTTONW, L"The Tab key types &spaces", WS_TABSTOP | BS_AUTOCHECKBOX, {152, 58, 160, 13}, kSettingsSpaces);
        CheckDlgButton(dialog, kSettingsSpaces, options.indent.spaces ? BST_CHECKED : BST_UNCHECKED);
        long top = 74;
        for (const Tick& tick : kTicks) {
            AddControl(dialog, WC_BUTTONW, tick.text, WS_TABSTOP | BS_AUTOCHECKBOX, {152, top, 160, 13}, tick.id);
            CheckDlgButton(dialog, tick.id, options.*tick.value ? BST_CHECKED : BST_UNCHECKED);
            top += 16;
        }
        AddControl(dialog, WC_BUTTONW, L"Done", WS_TABSTOP | BS_DEFPUSHBUTTON, {202, 142, 52, 15}, IDOK);
        AddControl(dialog, WC_BUTTONW, L"Cancel", WS_TABSTOP, {260, 142, 52, 15}, IDCANCEL);
        SetFocus(fonts);
        state.ready = true;
        return FALSE;
    }
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message != WM_COMMAND || !state) return FALSE;
    if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) {
        if (LOWORD(w) == IDCANCEL) {
            state->options = state->before;
            state->show(state->options);
        }
        EndDialog(dialog, LOWORD(w));
        return TRUE;
    }
    if (HIWORD(w) == LBN_SELCHANGE || HIWORD(w) == EN_CHANGE || HIWORD(w) == BN_CLICKED) Read(dialog, *state);
    return TRUE;
}

} // namespace

bool ShowSettings(HWND parent, HINSTANCE instance, editor::WritingOptions& options, const std::function<void(const editor::WritingOptions&)>& show) {
    State state{options, options, show};
    return Dialog(L"Writing Settings", 322, 166).Run(instance, parent, Procedure, &state) == IDOK;
}

} // namespace mdpp::ui
