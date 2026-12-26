#include "file_search.h"

#include <windows.h>

#include <shlwapi.h>

#include <algorithm>
#include <optional>
#include <regex>

#include "../platform/win32.h"
#include "text_file.h"

namespace mdpp::editor {
namespace {

constexpr std::size_t kMostHits = 20'000, kMostInFile = 2'000;
constexpr unsigned long long kLargest = 20 * 1024 * 1024;
constexpr std::size_t kLongLine = 20'000; // The rest of a longer one is not searched: a regex could take for ever.
constexpr std::size_t kShownBefore = 40, kShown = 240;
constexpr std::size_t kHead = 8 * 1024; // Enough to tell a program or a picture from a text.
constexpr int kDeepest = 64;

char Lower(char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c; }

// As Scintilla sees it, so that both searches agree.
bool InWord(char c) { return (c >= '0' && c <= '9') || (Lower(c) >= 'a' && Lower(c) <= 'z') || c == '_' || static_cast<unsigned char>(c) >= 0x80; }

bool WholeWord(std::string_view line, std::size_t at, std::size_t size) {
    return (at == 0 || !InWord(line[at - 1]) || !InWord(line[at])) && (at + size >= line.size() || !InWord(line[at + size]) || !InWord(line[at + size - 1]));
}

std::wstring Folded(std::wstring text) { // One character stays one character.
    if (!text.empty()) CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

std::size_t Bytes(std::wstring_view text) { return platform::ToUtf8(text).size(); }

class Matcher {
public:
    explicit Matcher(const FileQuery& query) : query_(query), wide_(platform::ToWide(query.text)) {
        plain_ = !query.regex && (query.matchCase || std::ranges::all_of(query.text, [](char c) { return static_cast<unsigned char>(c) < 0x80; }));
        if (plain_ && !query.matchCase) std::ranges::transform(query.text, std::back_inserter(low_), Lower);
        else low_ = query.text;
        if (!query.regex && !plain_) wide_ = Folded(wide_);
        if (query.regex) pattern_.emplace(wide_, std::regex_constants::ECMAScript | (query.matchCase ? std::regex_constants::ECMAScript : std::regex_constants::icase));
    }

    // The next one in the line from there on: where, and how long.
    std::optional<std::pair<std::size_t, std::size_t>> Next(std::string_view line, std::size_t from) const {
        if (plain_) {
            for (; from + low_.size() <= line.size(); ++from) {
                std::size_t i = 0;
                if (query_.matchCase) {
                    from = line.find(low_, from);
                    if (from == std::string_view::npos) return std::nullopt;
                    i = low_.size();
                } else {
                    while (i < low_.size() && Lower(line[from + i]) == low_[i]) ++i;
                }
                if (i == low_.size() && (!query_.wholeWord || WholeWord(line, from, low_.size()))) return std::pair(from, low_.size());
            }
            return std::nullopt;
        }
        const std::wstring whole = platform::ToWide(line);
        std::size_t start = platform::ToWide(line.substr(0, from)).size();
        if (!query_.regex) {
            const std::wstring folded = Folded(whole);
            for (; (start = folded.find(wide_, start)) != std::wstring::npos; ++start) {
                const std::size_t at = Bytes(std::wstring_view(whole).substr(0, start)), size = Bytes(std::wstring_view(whole).substr(start, wide_.size()));
                if (!query_.wholeWord || WholeWord(line, at, size)) return std::pair(at, size);
            }
            return std::nullopt;
        }
        std::wsmatch match;
        for (auto begin = whole.begin() + static_cast<std::ptrdiff_t>(start); std::regex_search(begin, whole.end(), match, *pattern_, start ? std::regex_constants::match_prev_avail : std::regex_constants::match_default);) {
            const auto at = static_cast<std::size_t>(match[0].first - whole.begin()), size = static_cast<std::size_t>(match[0].length());
            if (size > 0) return std::pair(Bytes(std::wstring_view(whole).substr(0, at)), Bytes(std::wstring_view(whole).substr(at, size)));
            if (match[0].second == whole.end()) break; // Nothing at all is no hit.
            begin = match[0].second + 1;
            start = 1;
        }
        return std::nullopt;
    }

private:
    const FileQuery& query_;
    std::wstring wide_;
    std::string low_;
    bool plain_ = false;
    std::optional<std::wregex> pattern_;
};

std::vector<FileHit> Hits(std::string_view text, const Matcher& matcher, std::size_t most) {
    std::vector<FileHit> hits;
    std::size_t number = 0; // Of the line.
    for (std::size_t begin = 0; begin <= text.size() && hits.size() < most; ++number) {
        const std::size_t end = std::min(text.find_first_of("\r\n", begin), text.size());
        std::size_t size = std::min(end - begin, kLongLine);
        while (size == kLongLine && size > 0 && begin + size < text.size() && (text[begin + size] & 0xC0) == 0x80) --size; // Not within a letter.
        const std::string_view line = text.substr(begin, size);
        begin = end + (text.substr(end, 2) == "\r\n" ? 2 : 1);
        for (std::size_t from = 0; from < line.size() && hits.size() < most;) {
            const auto found = matcher.Next(line, from);
            if (!found || found->first >= line.size()) break; // Letters that are not valid can count for more than they are.
            FileHit hit{number, found->first, std::min(found->second, line.size() - found->first), {}, 0, 0};
            const std::wstring before = platform::ToWide(line.substr(0, hit.column)), words = platform::ToWide(line.substr(hit.column, hit.size));
            const std::size_t first = std::min(before.find_first_not_of(L" \t"), before.size()), cut = before.size() - first > kShownBefore ? before.size() - kShownBefore : first;
            hit.shown = (cut > first ? L"\x2026" : L"") + before.substr(cut);
            hit.begin = hit.shown.size();
            hit.length = std::min(words.size(), kShown);
            hit.shown += words.substr(0, kShown) + platform::ToWide(line.substr(hit.column + hit.size, kShown));
            std::ranges::replace(hit.shown, L'\t', L' ');
            hits.push_back(std::move(hit));
            from = found->first + std::max<std::size_t>(1, found->second);
        }
    }
    return hits;
}

struct Walk {
    const FileQuery& query;
    const std::map<std::wstring, std::string>& open;
    const std::function<void(FileHits)>& found;
    const std::function<bool()>& stop;
    const Matcher& matcher;
    std::wstring only;
    SearchTotals totals;

    void File(const std::wstring& path, unsigned long long size) {
        FileHits result{path, {}};
        const std::size_t most = std::min(kMostInFile, kMostHits - totals.hits);
        if (const auto mine = open.find(LowerPath(path)); mine != open.end()) {
            result.hits = Hits(mine->second, matcher, most);
        } else if (size > kLargest) {
            ++totals.tooLarge;
            return;
        } else {
            const ReadResult file = ReadWholeFile(path);
            if (!file.error.empty()) return (void)++totals.unreadable;
            const DecodedText text = Decode(file.bytes);
            const bool wide = text.format.encoding == Encoding::Utf16Le || text.format.encoding == Encoding::Utf16Be;
            if (!wide && std::string_view(file.bytes).substr(0, kHead).find('\0') != std::string_view::npos) return; // No text.
            result.hits = Hits(text.utf8, matcher, most);
        }
        ++totals.files;
        totals.hits += result.hits.size();
        totals.more = totals.more || totals.hits >= kMostHits || result.hits.size() >= kMostInFile;
        if (!result.hits.empty()) found(std::move(result));
    }

    void Folder(const std::wstring& folder, int depth) {
        std::vector<std::wstring> folders;
        std::vector<std::pair<std::wstring, unsigned long long>> files;
        WIN32_FIND_DATAW data;
        const HANDLE find = FindFirstFileExW((folder + L"\\*").c_str(), FindExInfoBasic, &data, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH);
        if (find == INVALID_HANDLE_VALUE) return;
        do {
            const std::wstring name = data.cFileName;
            if (name == L"." || name == L"..") continue;
            if (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                if (!SkippedFolder(name, data.dwFileAttributes)) folders.push_back(name);
            } else if (only.empty() || PathMatchSpecW(name.c_str(), only.c_str())) {
                files.emplace_back(name, static_cast<unsigned long long>(data.nFileSizeHigh) << 32 | data.nFileSizeLow);
            }
        } while (FindNextFileW(find, &data) && !stop());
        FindClose(find);
        const auto sooner = [](const std::wstring& a, const std::wstring& b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; };
        std::ranges::sort(folders, sooner);
        std::ranges::sort(files, sooner, [](const auto& file) { return file.first; });
        for (const std::wstring& each : folders) {
            if (stop() || totals.hits >= kMostHits || depth >= kDeepest) return;
            Folder(folder + L"\\" + each, depth + 1);
        }
        for (const auto& [name, size] : files) {
            if (stop() || totals.hits >= kMostHits) return;
            File(folder + L"\\" + name, size);
        }
    }
};

} // namespace

std::wstring LowerPath(std::wstring path) { return Folded(std::move(path)); }

bool SkippedFolder(const std::wstring& name, unsigned long attributes) {
    if (attributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM | FILE_ATTRIBUTE_REPARSE_POINT)) return true;
    for (const wchar_t* const skipped : {L".git", L".svn", L".hg", L".vs", L"node_modules", L"__pycache__"}) {
        if (_wcsicmp(name.c_str(), skipped) == 0) return true;
    }
    return false;
}

bool GoodPattern(const FileQuery& query) {
    try {
        (void)Matcher(query);
        return true;
    } catch (const std::regex_error&) {
        return false;
    }
}

std::vector<FileHit> HitsIn(std::string_view utf8, const FileQuery& query, std::size_t most) {
    if (query.text.empty()) return {};
    try {
        return Hits(utf8, Matcher(query), most);
    } catch (const std::regex_error&) { // Wrong, or too much work for one line.
        return {};
    }
}

SearchTotals SearchFolder(const FileQuery& query, const std::map<std::wstring, std::string>& open, const std::function<void(FileHits)>& found, const std::function<bool()>& stop) {
    if (query.text.empty() || !GoodPattern(query)) return {};
    const Matcher matcher(query);
    Walk walk{query, open, found, stop, matcher, {}, {}};
    for (const wchar_t c : query.only) walk.only += c == L',' ? L';' : c; // "*.md, *.txt" too.
    std::erase(walk.only, L' ');
    std::wstring folder = query.folder;
    while (folder.ends_with(L'\\')) folder.pop_back();
    walk.Folder(folder, 0);
    return walk.totals;
}

} // namespace mdpp::editor
