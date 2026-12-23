#include "background.h"

#include <commctrl.h>

#include <atomic>
#include <thread>

#include "dialog.h"

namespace mdpp::ui {
namespace {

std::atomic<int> running = 0;

constexpr DWORD kPatienceMs = 150; // Shorter work gets no box, which would only flicker.
constexpr UINT kLookEveryMs = 30;

} // namespace

void InBackground(std::function<void()> work) {
    ++running;
    try {
        std::thread([work = std::move(work)]() mutable {
            work();
            work = nullptr; // What it owns goes first.
            --running;
        }).detach();
    } catch (...) { // No thread to be had.
        --running;
        throw;
    }
}

bool BackgroundBusy() { return running > 0; }

bool WaitWithWords(HWND parent, HINSTANCE instance, const std::wstring& words, HANDLE done) {
    if (WaitForSingleObject(done, kPatienceMs) == WAIT_OBJECT_0) return true;
    struct State {
        const std::wstring& words;
        HANDLE done;
    } state{words, done};
    const auto procedure = [](HWND dialog, UINT message, WPARAM w, LPARAM l) -> INT_PTR {
        switch (message) {
        case WM_INITDIALOG: {
            const State& given = *reinterpret_cast<const State*>(l);
            SetWindowLongPtrW(dialog, DWLP_USER, l);
            AddControl(dialog, WC_STATICW, given.words, SS_NOPREFIX, {12, 12, 196, 10}, -1);
            const HWND bar = AddControl(dialog, PROGRESS_CLASSW, L"", PBS_MARQUEE, {12, 28, 196, 6}, -1);
            SendMessageW(bar, PBM_SETMARQUEE, TRUE, 0);
            SetFocus(AddControl(dialog, WC_BUTTONW, L"Cancel", WS_TABSTOP | BS_DEFPUSHBUTTON, {154, 44, 54, 16}, IDCANCEL));
            SetTimer(dialog, 1, kLookEveryMs, nullptr);
            return FALSE; // The focus is set.
        }
        case WM_TIMER:
            if (WaitForSingleObject(reinterpret_cast<const State*>(GetWindowLongPtrW(dialog, DWLP_USER))->done, 0) == WAIT_OBJECT_0) EndDialog(dialog, IDOK);
            return TRUE;
        case WM_COMMAND:
            if (LOWORD(w) == IDCANCEL) EndDialog(dialog, IDCANCEL);
            return TRUE;
        default: return FALSE;
        }
    };
    return Dialog(L"MD++", 220, 68).Run(instance, parent, procedure, &state) != IDCANCEL;
}

} // namespace mdpp::ui
