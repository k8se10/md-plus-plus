// Long work beside the window, so that it never stops answering.
#pragma once

#include <windows.h>

#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "../platform/win32.h"

namespace mdpp::ui {

// Runs work on a thread of its own. It is never waited for, not even at the end, so it
// must own everything it uses, and catch what it throws.
void InBackground(std::function<void()> work);
bool BackgroundBusy(); // Something still runs. Then leave with ExitProcess, which stops it.

// Waits, with the window answering, until done is set. After a moment a small box says
// what is going on. False if the user pressed Cancel there.
bool WaitWithWords(HWND parent, HINSTANCE instance, const std::wstring& words, HANDLE done);

// The result of work(), done on another thread. Nothing if the user cancelled; the work
// then goes on unseen, and its result is dropped. The window takes no input meanwhile, but
// another program can still open a file in it, so check that the shown tab is the same.
template <typename Work>
auto Meanwhile(HWND parent, HINSTANCE instance, const std::wstring& words, Work work) -> std::optional<decltype(work())> {
    struct Shared {
        std::optional<decltype(work())> result;
        std::exception_ptr error;
        platform::UniqueHandle done{CreateEventW(nullptr, TRUE, FALSE, nullptr)};
    };
    const auto shared = std::make_shared<Shared>();
    if (!shared->done) return work();
    InBackground([shared, work = std::move(work)] {
        try {
            shared->result = work();
        } catch (...) {
            shared->error = std::current_exception();
        }
        SetEvent(shared->done.get());
    });
    if (!WaitWithWords(parent, instance, words, shared->done.get())) return std::nullopt;
    if (shared->error) std::rethrow_exception(shared->error);
    return std::move(shared->result);
}

} // namespace mdpp::ui
