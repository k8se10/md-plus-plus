// Checks the spelling of a whole text on a thread of its own, and only again what changed.
#pragma once

#include <windows.h>

#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "markup_colors.h"

namespace mdpp::editor {

class SpellChecker {
public:
    using Places = std::vector<std::pair<std::size_t, std::size_t>>; // From and to, in bytes.
    // Posts the message with the job in wParam and a Places* in lParam, which is then the
    // window's to delete. For a long text first what is on screen, then all of it.
    void Start(HWND window, UINT message);
    void Stop() { thread_ = {}; }
    // Replaces what is still waiting. seen: the part on screen.
    void Check(unsigned job, std::string text, Highlight highlight, std::pair<std::size_t, std::size_t> seen);
    void SetLanguage(std::wstring language); // Empty: the user's own.
    void Ignore(const std::wstring& word);   // Until MD++ is closed.
    void Forget();                           // What was checked before: the dictionary has changed.

private:
    struct Work {
        unsigned job = 0;
        std::string text;
        Highlight highlight = Highlight::None;
        std::pair<std::size_t, std::size_t> seen;
    };
    void Run(std::stop_token stop, HWND window, UINT message);

    std::mutex lock_;
    std::condition_variable_any wake_;
    std::optional<Work> next_;
    std::wstring language_;
    std::set<std::wstring> ignored_;
    unsigned rules_ = 0; // Counts changes to the two above and to the dictionary.
    std::jthread thread_;
};

} // namespace mdpp::editor
