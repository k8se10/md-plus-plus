#include "spell_checker.h"

#include <objbase.h>

#include <algorithm>
#include <memory>
#include <unordered_map>

#include "../platform/spelling.h"
#include "../platform/win32.h"
#include "prose.h"

namespace mdpp::editor {
namespace {

constexpr std::size_t kMostKept = 50'000; // Lines whose mistakes are remembered.
constexpr std::size_t kMostPlaces = 20'000;
constexpr std::size_t kLongLine = 20'000;

} // namespace

void SpellChecker::Start(HWND window, UINT message) {
    thread_ = std::jthread([this, window, message](std::stop_token stop) { Run(stop, window, message); });
}

void SpellChecker::Check(unsigned job, std::string text, Highlight highlight, std::pair<std::size_t, std::size_t> seen) {
    {
        const std::scoped_lock hold(lock_);
        next_ = Work{job, std::move(text), highlight, seen};
    }
    wake_.notify_one();
}

void SpellChecker::SetLanguage(std::wstring language) {
    const std::scoped_lock hold(lock_);
    language_ = std::move(language);
    ++rules_;
}

void SpellChecker::Ignore(const std::wstring& word) {
    const std::scoped_lock hold(lock_);
    ignored_.insert(word);
    ++rules_;
}

void SpellChecker::Forget() {
    const std::scoped_lock hold(lock_);
    ++rules_;
}

void SpellChecker::Run(std::stop_token stop, HWND window, UINT message) {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return;
    std::optional<platform::Speller> speller;
    std::unordered_map<std::string, Places> known; // By line. Most stay the same from one look to the next.
    std::set<std::wstring> ignored;
    unsigned rules = 0;
    while (!stop.stop_requested()) {
        Work work;
        {
            std::unique_lock hold(lock_);
            if (!wake_.wait(hold, stop, [&] { return next_.has_value(); })) break;
            work = std::move(*next_);
            next_.reset();
            if (!speller || rules != rules_) {
                const std::wstring language = language_;
                rules = rules_;
                ignored = ignored_;
                hold.unlock();
                known.clear();
                speller.emplace(language);
            }
        }
        if (!speller->Ready()) continue;
        const std::string prose = OnlyProse(work.text, work.highlight);
        const auto newer = [&] {
            const std::scoped_lock hold(lock_);
            return next_.has_value() || stop.stop_requested();
        };
        const auto check = [&](std::size_t from, std::size_t to) -> std::optional<Places> {
            Places places;
            for (std::size_t begin = from; begin < to && places.size() < kMostPlaces;) {
                if (newer()) return std::nullopt;
                const std::size_t end = std::min(prose.find('\n', begin), prose.size());
                std::string line = prose.substr(begin, std::min(end - begin, kLongLine));
                if (line.find_first_not_of(" \r\t") != std::string::npos) {
                    auto found = known.find(line);
                    if (found == known.end()) {
                        Places wrong;
                        const std::wstring wide = platform::ToWide(line);
                        std::size_t at = 0, bytes = 0; // Goes along, so that a long line is counted once.
                        for (const auto& [start, size] : speller->Wrong(wide)) {
                            if (start < at || ignored.contains(wide.substr(start, size))) continue;
                            bytes += platform::ToUtf8(std::wstring_view(wide).substr(at, start - at)).size();
                            const std::size_t length = platform::ToUtf8(std::wstring_view(wide).substr(start, size)).size();
                            if (bytes + length <= line.size()) wrong.emplace_back(bytes, bytes + length);
                            bytes += length;
                            at = start + size;
                        }
                        if (known.size() >= kMostKept) known.clear();
                        found = known.emplace(std::move(line), std::move(wrong)).first;
                    }
                    for (const auto& [start, stopAt] : found->second) places.emplace_back(begin + start, begin + stopAt);
                }
                begin = end + 1;
            }
            return places;
        };
        const auto send = [&](Places places) {
            auto given = std::make_unique<Places>(std::move(places));
            if (PostMessageW(window, message, work.job, reinterpret_cast<LPARAM>(given.get()))) (void)given.release();
        };
        constexpr std::size_t kAtOnce = 20'000;
        if (prose.size() > kAtOnce) {
            const std::size_t line = work.seen.first == 0 ? 0 : prose.rfind('\n', std::min(work.seen.first, prose.size()) - 1) + 1; // npos + 1 is 0.
            auto places = check(std::min(line, prose.size()), std::min(work.seen.second, prose.size()));
            if (!places) continue;
            send(std::move(*places));
        }
        if (auto places = check(0, prose.size())) send(std::move(*places));
    }
    speller.reset();
    CoUninitialize();
}

} // namespace mdpp::editor
