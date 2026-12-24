#include "command_search.h"

#include <windows.h>

#include <algorithm>
#include <string>
#include <utility>

namespace mdpp::ui {
namespace {

std::wstring Lower(std::wstring_view text) {
    std::wstring lower(text);
    CharLowerBuffW(lower.data(), static_cast<DWORD>(lower.size()));
    return lower;
}

bool StartsWord(const std::wstring& text, std::size_t at) { return at == 0 || !IsCharAlphaNumericW(text[at - 1]); }

int Find(const std::wstring& word, const std::wstring& text, int atStart, int inside) {
    int best = -1;
    for (std::size_t at = text.find(word); at != std::wstring::npos; at = text.find(word, at + 1)) best = std::max(best, StartsWord(text, at) ? atStart : inside);
    return best;
}

bool InOrder(const std::wstring& letters, const std::wstring& text) {
    std::size_t at = 0;
    for (std::size_t i = 0; i < text.size() && at < letters.size(); ++i) {
        if (letters[at] == text[i] && (at > 0 || StartsWord(text, i))) ++at; // "one" is not in "Coming from Notepad".
    }
    return at == letters.size();
}

// One slip: a wrong, missing, extra or swapped letter.
bool NearlySame(std::wstring_view a, std::wstring_view b) {
    if (a.size() > b.size()) std::swap(a, b);
    if (b.size() - a.size() > 1) return false;
    const std::size_t at = static_cast<std::size_t>(std::ranges::mismatch(a, b).in1 - a.begin());
    if (a.size() < b.size()) return a.substr(at) == b.substr(at + 1);
    if (at == a.size() || a.substr(at + 1) == b.substr(at + 1)) return true;
    return at + 1 < a.size() && a[at] == b[at + 1] && a[at + 1] == b[at] && a.substr(at + 2) == b.substr(at + 2);
}

bool Misspelt(const std::wstring& word, const std::wstring& text) {
    constexpr std::size_t kShortest = 4; // Shorter words are too alike.
    if (word.size() < kShortest) return false;
    for (std::size_t begin = 0; begin < text.size();) {
        const std::size_t end = std::min(text.find(L' ', begin), text.size());
        if (NearlySame(word, std::wstring_view(text).substr(begin, end - begin))) return true;
        begin = end + 1;
    }
    return false;
}

} // namespace

int MatchScore(std::wstring_view typed, std::wstring_view name, std::wstring_view otherWords) {
    constexpr int kWholeName = 200, kNameStart = 60, kWord = 100, kInWord = 50, kOther = 70, kInOther = 25, kSlip = 15, kLetters = 10;
    const std::wstring query = Lower(typed), title = Lower(name), others = Lower(otherWords);
    int score = 0;
    bool any = false;
    for (std::size_t begin = 0; begin < query.size();) {
        begin = query.find_first_not_of(L' ', begin);
        if (begin == std::wstring::npos) break;
        const std::size_t end = std::min(query.find(L' ', begin), query.size());
        const std::wstring word = query.substr(begin, end - begin);
        begin = end;
        any = true;
        // Letters in order ("hd1") only count with enough of them to mean something.
        const int fit = std::max({Find(word, title, kWord, kInWord), Find(word, others, kOther, kInOther), Misspelt(word, title) || Misspelt(word, others) ? kSlip : -1,
                                  word.size() > 2 && InOrder(word, title) ? kLetters : -1});
        if (fit < 0) return -1;
        score += fit;
    }
    if (!any) return 0;
    if (title == query) score += kWholeName;
    else if (title.starts_with(query)) score += kNameStart;
    return score * 100 - static_cast<int>(std::min<std::size_t>(title.size(), 99)); // Shorter names first.
}

} // namespace mdpp::ui
