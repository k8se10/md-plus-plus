#include "attachments_window.h"

#include <commctrl.h>

#include "../platform/win32.h"
#include "commands.h"
#include "dialog.h"

namespace mdpp::ui {
namespace {

struct State {
    const AttachmentActions& actions;
    std::vector<mdp::Attachment> files;
};

void Refresh(HWND dialog, State& state) {
    state.files = state.actions.list();
    const HWND list = GetDlgItem(dialog, kAttachmentList);
    SendMessageW(list, LB_RESETCONTENT, 0, 0);
    for (const mdp::Attachment& file : state.files) {
        const std::wstring label = platform::ToWide(file.path) + L"   (" + std::to_wstring((file.bytes.size() + 1023) / 1024) + L" KB)";
        SendMessageW(list, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(label.c_str()));
    }
    SendMessageW(list, LB_SETCURSEL, 0, 0);
    for (const int id : {kAttachmentSave, kAttachmentRemove}) EnableWindow(GetDlgItem(dialog, id), !state.files.empty());
}

INT_PTR CALLBACK Procedure(HWND dialog, UINT message, WPARAM w, LPARAM l) {
    if (message == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, l);
        AddControl(dialog, WC_LISTBOXW, L"", WS_TABSTOP | WS_VSCROLL | LBS_NOTIFY | LBS_NOINTEGRALHEIGHT, {7, 7, 200, 130}, kAttachmentList, WS_EX_CLIENTEDGE);
        AddControl(dialog, WC_BUTTONW, L"&Add...", WS_TABSTOP, {213, 7, 70, 15}, kAttachmentAdd);
        AddControl(dialog, WC_BUTTONW, L"&Save a Copy...", WS_TABSTOP, {213, 26, 70, 15}, kAttachmentSave);
        AddControl(dialog, WC_BUTTONW, L"&Remove", WS_TABSTOP, {213, 45, 70, 15}, kAttachmentRemove);
        AddControl(dialog, WC_STATICW, L"Pictures and other files saved inside this document.", SS_NOPREFIX, {214, 68, 70, 40}, -1);
        AddControl(dialog, WC_BUTTONW, L"Close", WS_TABSTOP | BS_DEFPUSHBUTTON, {213, 122, 70, 15}, IDCANCEL);
        Refresh(dialog, *reinterpret_cast<State*>(l));
        return TRUE;
    }
    auto* state = reinterpret_cast<State*>(GetWindowLongPtrW(dialog, DWLP_USER));
    if (message != WM_COMMAND || !state) return FALSE;
    const auto chosen = static_cast<std::size_t>(SendDlgItemMessageW(dialog, kAttachmentList, LB_GETCURSEL, 0, 0));
    switch (LOWORD(w)) {
    case kAttachmentAdd:
        state->actions.add();
        Refresh(dialog, *state);
        return TRUE;
    case kAttachmentSave:
        if (chosen < state->files.size()) state->actions.save(state->files[chosen]);
        return TRUE;
    case kAttachmentRemove:
        if (chosen < state->files.size()) state->actions.remove(state->files[chosen].path);
        Refresh(dialog, *state);
        return TRUE;
    case IDCANCEL:
        EndDialog(dialog, IDCANCEL);
        return TRUE;
    default: return FALSE;
    }
}

} // namespace

void ShowAttachments(HWND parent, HINSTANCE instance, const AttachmentActions& actions) {
    State state{actions, {}};
    Dialog(L"Packed Files", 290, 144).Run(instance, parent, Procedure, &state);
}

} // namespace mdpp::ui
