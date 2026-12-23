#include "file_types_window.h"

#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <string>
#include <vector>

#include "../setup/edit_menu.h"
#include "../setup/file_types.h"
#include "commands.h"
#include "dialog.h"

namespace mdpp::ui {
namespace {

using setup::FileKind;

struct State {
    HINSTANCE instance;
    setup::Places places;
};

// Tests give a registry key of their own, so that they never change this PC's file types.
setup::Places OurPlaces() {
    setup::Places places = setup::UsualPlaces();
    wchar_t key[256] = {};
    if (const DWORD length = GetEnvironmentVariableW(L"MDPP_REGISTRY", key, ARRAYSIZE(key)); length > 0 && length < ARRAYSIZE(key)) places.software = key;
    return places;
}

std::wstring OwnPath() {
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
    return path;
}

std::wstring Label(const FileKind& kind) {
    constexpr std::size_t kShown = 3;
    std::wstring label = std::wstring(kind.name) + L"  (";
    for (std::size_t i = 0; i < std::min(kind.extensions.size(), kShown); ++i) label += (i ? L" " : L"") + std::wstring(kind.extensions[i]);
    return label + (kind.extensions.size() > kShown ? L" ...)" : L")");
}

bool Listed(const std::wstring& extension) {
    return std::ranges::any_of(setup::FileKinds(), [&](const FileKind& kind) { return std::ranges::any_of(kind.extensions, [&](const wchar_t* each) { return extension == each; }); });
}

std::vector<std::wstring> Others(const setup::Places& places) {
    std::vector<std::wstring> others = setup::Taken(places);
    std::erase_if(others, Listed);
    return others;
}

// False: something there is no file type for MD++, so the window stays.
bool Apply(HWND dialog, const State& state) {
    std::wstring typed(static_cast<std::size_t>(GetWindowTextLengthW(GetDlgItem(dialog, kFileTypesOther))) + 1, L'\0');
    typed.resize(static_cast<std::size_t>(GetDlgItemTextW(dialog, kFileTypesOther, typed.data(), static_cast<int>(typed.size()))));
    std::vector<std::wstring> wanted = setup::ReadExtensions(typed), given = Others(state.places);
    if (wanted.empty() && typed.find_first_not_of(L" ,;.*") != std::wstring::npos) {
        ShowMessage(dialog, state.instance, L"These can't be opened with MD++: " + typed + L"\n\nWrite the endings of file names, such as .log .nfo. Programs, such as .exe, are left to Windows.", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    const auto kinds = setup::FileKinds();
    for (std::size_t i = 0; i < kinds.size(); ++i) {
        const bool on = IsDlgButtonChecked(dialog, kFileTypesFirst + static_cast<int>(i)) == BST_CHECKED;
        auto& list = on ? wanted : given;
        list.insert(list.end(), kinds[i].extensions.begin(), kinds[i].extensions.end());
    }
    // Those that open elsewhere already are left alone, so MD++ stays among their "Open with".
    const std::vector<std::wstring> taken = setup::Taken(state.places);
    std::erase_if(given, [&](const std::wstring& each) {
        return std::ranges::find(wanted, each) != wanted.end() || (std::ranges::find(taken, each) == taken.end() && !setup::OpensHere(each, state.places));
    });

    if (!wanted.empty()) setup::Register(OwnPath(), state.places);
    for (const std::wstring& each : given) setup::GiveBack(each, state.places);
    for (const std::wstring& each : wanted) setup::Take(each, state.places);
    if (wanted.empty() && setup::InstalledFolder(state.places).empty()) setup::Unregister(state.places); // A copy that was never installed leaves nothing.
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSH, nullptr, nullptr);

    const std::wstring app = OwnPath();
    const bool menu = IsDlgButtonChecked(dialog, kFileTypesMenu) == BST_CHECKED;
    if (menu != setup::HasEditMenu(app, state.places)) {
        const HCURSOR before = SetCursor(LoadCursorW(nullptr, IDC_WAIT));
        if (!menu) setup::DropEditMenu(state.places);
        else if (setup::AddEditMenu(app, state.places) == setup::MenuPlace::Second && state.places.software == setup::UsualPlaces().software && setup::HasFirstMenu()) {
            ShowMessage(dialog, state.instance, L"\"Edit with MD++\" is under \"Show more options\" when you right-click a file.\n\nWindows 11 only lets apps with a paid signature into its first menu, or any app if developer mode is on.", MB_OK | MB_ICONINFORMATION);
        }
        SetCursor(before);
    }

    std::wstring kept;
    const auto differs = [&](const std::vector<std::wstring>& all, bool here) {
        for (const std::wstring& each : all) {
            if (setup::OpensHere(each, state.places) != here) kept += L" " + each;
        }
    };
    differs(wanted, true);
    differs(given, false);
    if (!kept.empty() && ShowMessage(dialog, state.instance, L"You chose an app for these before, and Windows lets only you change that:\n" + kept +
                                     L"\n\nOpen Windows' settings for MD++ now? Click each type there and choose the app.", MB_YESNO | MB_ICONQUESTION) == IDYES) {
        ShellExecuteW(dialog, L"open", L"ms-settings:defaultapps?registeredAppUser=MD%2B%2B", nullptr, nullptr, SW_SHOWNORMAL);
    }
    return true;
}

INT_PTR CALLBACK Procedure(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        const State& state = *reinterpret_cast<const State*>(l);
        const auto kinds = setup::FileKinds();
        const bool fresh = setup::Taken(state.places).empty();
        AddControl(dialog, WC_STATICW, L"Which files should open with MD++ when you double-click them?", SS_NOPREFIX, {10, 8, 290, 10}, -1);
        const std::size_t rows = (kinds.size() + 1) / 2;
        for (std::size_t i = 0; i < kinds.size(); ++i) {
            const long left = i < rows ? 10 : 156, top = 24 + static_cast<long>(i % rows) * 15, id = kFileTypesFirst + static_cast<long>(i);
            AddControl(dialog, WC_BUTTONW, Label(kinds[i]), WS_TABSTOP | BS_AUTOCHECKBOX | (i == 0 ? WS_GROUP : 0), {left, top, 142, 13}, id);
            const bool here = std::ranges::all_of(kinds[i].extensions, [&](const wchar_t* each) { return setup::OpensHere(each, state.places); });
            CheckDlgButton(dialog, id, here || (i == 0 && fresh) ? BST_CHECKED : BST_UNCHECKED); // MDP is ours unless the user says no.
        }
        std::wstring others;
        for (const std::wstring& each : Others(state.places)) others += (others.empty() ? L"" : L" ") + each;
        AddControl(dialog, WC_STATICW, L"Others, such as .nfo .srt:", SS_NOPREFIX, {10, 137, 90, 10}, -1);
        AddControl(dialog, WC_EDITW, others, WS_TABSTOP | ES_AUTOHSCROLL, {102, 135, 196, 13}, kFileTypesOther, WS_EX_CLIENTEDGE);
        AddControl(dialog, WC_BUTTONW, L"Show \"Edit with MD++\" when I right-click a file", WS_TABSTOP | BS_AUTOCHECKBOX, {10, 154, 288, 13}, kFileTypesMenu);
        CheckDlgButton(dialog, kFileTypesMenu, fresh || setup::HasEditMenu(OwnPath(), state.places) ? BST_CHECKED : BST_UNCHECKED);
        AddControl(dialog, WC_BUTTONW, L"Done", WS_TABSTOP | BS_DEFPUSHBUTTON, {180, 177, 56, 15}, IDOK);
        AddControl(dialog, WC_BUTTONW, L"Cancel", WS_TABSTOP, {242, 177, 56, 15}, IDCANCEL);
        SetFocus(GetDlgItem(dialog, kFileTypesFirst));
        return FALSE;
    }
    const auto* state = reinterpret_cast<const State*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message != WM_COMMAND || !state) return FALSE;
    if (LOWORD(w) == IDOK && !Apply(dialog, *state)) return TRUE;
    if (LOWORD(w) == IDOK || LOWORD(w) == IDCANCEL) EndDialog(dialog, LOWORD(w));
    return TRUE;
}

} // namespace

void ShowFileTypes(HWND parent, HINSTANCE instance) {
    State state{instance, OurPlaces()};
    Dialog(L"Files That Open with MD++", 308, 201).Run(instance, parent, Procedure, &state);
}

} // namespace mdpp::ui
