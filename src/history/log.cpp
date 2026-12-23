#include "log.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

#include "../mdp/sha256.h"

namespace mdpp::history {
namespace {

using platform::UniqueHandle;

constexpr std::string_view kMagicLine = "MDPP history 1\n", kAnyVersion = "MDPP history ";
constexpr std::uint32_t kRecordMagic = 0x3152484D;
constexpr std::size_t kHeaderSize = 4 + 1 + 8 + 4;
constexpr std::size_t kOverhead = kHeaderSize + 4;
constexpr std::size_t kEditHeader = 16;
constexpr std::uint64_t kCheckpointMinimum = 64 * 1024;
// Short texts get one more often, so that a damaged record costs little.
constexpr std::uint64_t kCheckpointEdits = 100, kShortText = 32 * 1024;

std::uint32_t Crc(std::string_view data, std::uint32_t crc = 0) {
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int bit = 0; bit < 8; ++bit) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (const char c : data) crc = table[(crc ^ static_cast<unsigned char>(c)) & 0xFF] ^ crc >> 8;
    return ~crc;
}

template <typename T>
void Put(std::string& out, T value) {
    out.append(reinterpret_cast<const char*>(&value), sizeof value);
}

template <typename T>
T Get(const char* at) {
    T value;
    std::memcpy(&value, at, sizeof value);
    return value;
}

std::int64_t Now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

bool WriteAll(HANDLE file, std::uint64_t at, std::string_view data) {
    LARGE_INTEGER to;
    to.QuadPart = static_cast<LONGLONG>(at);
    if (!SetFilePointerEx(file, to, nullptr, FILE_BEGIN)) return false;
    while (!data.empty()) {
        DWORD wrote = 0;
        if (!WriteFile(file, data.data(), static_cast<DWORD>(std::min<std::size_t>(data.size(), 1 << 24)), &wrote, nullptr) || !wrote) return false;
        data.remove_prefix(wrote);
    }
    return true;
}

} // namespace

std::optional<Log> Log::Open(const std::wstring& file, const std::wstring& documentPath) {
    Log log;
    log.file_ = file;
    log.path_ = documentPath;
    log.handle_.reset(CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr));
    if (log.handle_.get() == INVALID_HANDLE_VALUE) return std::nullopt;
    if (!log.Scan()) return std::nullopt;
    if (log.end_ == 0) {
        if (!WriteAll(log.handle_.get(), 0, kMagicLine)) return std::nullopt;
        log.end_ = kMagicLine.size();
        if (!log.Append(Kind::Path, platform::ToUtf8(documentPath), 0, Now())) return std::nullopt;
    }
    return log;
}

bool Log::ReadAt(std::uint64_t at, void* to, std::size_t size) const {
    LARGE_INTEGER from;
    from.QuadPart = static_cast<LONGLONG>(at);
    if (!SetFilePointerEx(handle_.get(), from, nullptr, FILE_BEGIN)) return false;
    auto* out = static_cast<char*>(to);
    while (size > 0) {
        DWORD got = 0;
        if (!ReadFile(handle_.get(), out, static_cast<DWORD>(std::min<std::size_t>(size, 1 << 24)), &got, nullptr) || !got) return false;
        out += got;
        size -= got;
    }
    return true;
}

bool Log::IsNewer(const std::wstring& file) {
    const UniqueHandle handle(CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr));
    char start[kAnyVersion.size() + 1] = {};
    DWORD got = 0;
    if (handle.get() == INVALID_HANDLE_VALUE || !ReadFile(handle.get(), start, sizeof start, &got, nullptr) || got != sizeof start) return false;
    const char number = start[kAnyVersion.size()];
    return std::string_view(start, kAnyVersion.size()) == kAnyVersion && number >= '2' && number <= '9';
}

// Reads every record, and past a damaged one goes on at the next good one. Edits
// after a lost record cannot be trusted until the next whole text.
bool Log::Scan() {
    LARGE_INTEGER length{};
    if (!GetFileSizeEx(handle_.get(), &length)) return false;
    const auto fileSize = static_cast<std::uint64_t>(length.QuadPart);
    if (fileSize == 0) return true;
    std::string magic(kMagicLine.size(), '\0');
    const bool headed = fileSize >= magic.size() && ReadAt(0, magic.data(), magic.size()) && magic == kMagicLine;
    if (!headed && IsNewer(file_)) return false;

    std::uint64_t at = headed ? kMagicLine.size() : 0, textSize = 0, end = kMagicLine.size();
    std::string payload, rest;       // rest: everything from restAt, read once something is damaged.
    std::uint64_t restAt = 0;
    bool damaged = !headed, lost = !headed, unsaved = false, pathKnown = false;
    // The record at an offset; false if there is no good one.
    char header[kHeaderSize];
    const auto read = [&](std::uint64_t from) {
        std::uint32_t crc = 0;
        if (from + kOverhead > fileSize || !ReadAt(from, header, sizeof header) || Get<std::uint32_t>(header) != kRecordMagic) return false;
        const auto size = Get<std::uint32_t>(header + 13);
        if (size > fileSize - from - kOverhead) return false;
        payload.resize(size);
        return ReadAt(from + kHeaderSize, payload.data(), size) && ReadAt(from + kHeaderSize + size, &crc, 4) && crc == Crc(payload, Crc({header + 4, kHeaderSize - 4}));
    };
    while (at < fileSize) {
        if (lost || !read(at)) {
            if (rest.empty()) {
                restAt = at;
                rest.resize(static_cast<std::size_t>(fileSize - at));
                if (!ReadAt(at, rest.data(), rest.size())) break;
            }
            std::string sign;
            Put(sign, kRecordMagic);
            std::size_t next = static_cast<std::size_t>(at - restAt) + (lost ? 0 : 1);
            lost = false;
            while ((next = rest.find(sign, next)) != std::string::npos && !read(restAt + next)) ++next;
            if (next == std::string::npos) break; // Half written, or nothing good is left.
            at = restAt + next;
            damaged = true;
            known_ = false;
        }
        const auto kind = static_cast<Kind>(header[4]);
        const auto size = static_cast<std::uint32_t>(payload.size());
        if (kind == Kind::Path) {
            path_ = platform::ToWide(payload);
            pathKnown = true;
        } else if (kind == Kind::Mark) {
            mark_ = payload;
        } else if (kind == Kind::Text) {
            textSize = size;
            bytesSinceText_ = editsSinceText_ = 0;
            known_ = true;
        } else if (kind == Kind::Edit && known_) {
            const bool whole = size >= kEditHeader;
            const auto offset = whole ? Get<std::uint64_t>(payload.data()) : 0, removed = whole ? Get<std::uint64_t>(payload.data() + 8) : 0;
            if (!whole || offset > textSize || removed > textSize - offset) {
                known_ = false;
            } else {
                textSize = textSize - removed + (size - kEditHeader);
                bytesSinceText_ += size;
                ++editsSinceText_;
            }
        }
        if (kind == Kind::Text || kind == Kind::Edit || kind == Kind::Saved || kind == Kind::Discarded) {
            unsaved = kind == Kind::Edit;
            if (known_) entries_.push_back({kind, Get<std::int64_t>(header + 5), at + kHeaderSize, size, textSize});
        }
        at += kOverhead + size;
        end = at;
    }
    // A record that was cut short by a crash is no damage worth a copy; the next
    // one is written over it. Anything else is kept.
    if (end < fileSize && fileSize - end >= kOverhead && ReadAt(end, header, sizeof header)) {
        damaged |= Get<std::uint32_t>(header) != kRecordMagic || Get<std::uint32_t>(header + 13) <= fileSize - end - kOverhead;
    }
    if (damaged) CopyFileW(file_.c_str(), (file_ + kDamaged).c_str(), TRUE);
    end_ = end;
    if (end < fileSize) {
        LARGE_INTEGER to;
        to.QuadPart = static_cast<LONGLONG>(end);
        if (SetFilePointerEx(handle_.get(), to, nullptr, FILE_BEGIN)) SetEndOfFile(handle_.get());
    }
    if (!headed) {
        // Nothing good may start inside the first line, which is written again.
        std::erase_if(entries_, [](const Entry& each) { return each.at < kMagicLine.size() + kHeaderSize; });
        if (!WriteAll(handle_.get(), 0, kMagicLine)) return false;
    }
    if (damaged || end == kMagicLine.size()) {
        if (!pathKnown && !Append(Kind::Path, platform::ToUtf8(path_), 0, Now())) return false;
        Heal(unsaved);
    }
    return true;
}

// Later edits need a whole text to stand on.
void Log::Heal(bool unsaved) {
    if (known_ || entries_.empty()) return;
    const auto text = TextAt(entries_.size() - 1);
    if (!text) return;
    AppendText(*text);
    if (unsaved) AppendNothing(text->size());
}

bool Log::Append(Kind kind, std::string_view payload, std::uint64_t textSize, std::int64_t time) {
    std::string record;
    record.reserve(kOverhead + payload.size());
    Put(record, kRecordMagic);
    Put(record, static_cast<std::uint8_t>(kind));
    Put(record, time);
    Put(record, static_cast<std::uint32_t>(payload.size()));
    record += payload;
    Put(record, Crc(std::string_view(record).substr(4)));
    if (!WriteAll(handle_.get(), end_, record)) return false;
    if (kind != Kind::Path && kind != Kind::Mark) entries_.push_back({kind, time, end_ + kHeaderSize, static_cast<std::uint32_t>(payload.size()), textSize});
    end_ += record.size();
    return true;
}

// Says that the text is not in the document's file.
bool Log::AppendNothing(std::uint64_t textSize) {
    std::string nothing;
    Put(nothing, std::uint64_t{0});
    Put(nothing, std::uint64_t{0});
    return Append(Kind::Edit, nothing, textSize, Now());
}

void Log::SetPath(const std::wstring& path) {
    if (Append(Kind::Path, platform::ToUtf8(path), 0, Now())) path_ = path;
}

void Log::SetFileMark(const std::string& mark) {
    if (mark != mark_ && Append(Kind::Mark, mark, 0, Now())) mark_ = mark;
}

bool Log::HasUnsaved() const { return !entries_.empty() && entries_.back().kind == Kind::Edit; }

std::optional<std::string> Log::TextAt(std::size_t index) const {
    if (index >= entries_.size()) return std::nullopt;
    std::size_t start = index;
    while (entries_[start].kind != Kind::Text) {
        if (start-- == 0) return std::nullopt;
    }
    std::string text(entries_[start].size, '\0');
    if (!ReadAt(entries_[start].at, text.data(), text.size())) return std::nullopt;
    std::string payload;
    for (std::size_t i = start + 1; i <= index; ++i) {
        if (entries_[i].kind != Kind::Edit) continue;
        payload.resize(entries_[i].size);
        if (!ReadAt(entries_[i].at, payload.data(), payload.size())) return std::nullopt;
        const auto offset = Get<std::uint64_t>(payload.data()), removed = Get<std::uint64_t>(payload.data() + 8);
        if (offset > text.size() || removed > text.size() - offset) return std::nullopt;
        text.replace(static_cast<std::size_t>(offset), static_cast<std::size_t>(removed), payload, kEditHeader, std::string::npos);
    }
    return text;
}

bool Log::AppendText(std::string_view text) {
    if (!Append(Kind::Text, text, text.size(), Now())) return false;
    bytesSinceText_ = editsSinceText_ = 0;
    known_ = true;
    return true;
}

bool Log::AppendEdit(std::uint64_t offset, std::uint64_t removed, std::string_view inserted, std::string_view text) {
    if (entries_.empty() || offset > TextSize() || removed > TextSize() - offset) return false;
    std::string payload;
    Put(payload, offset);
    Put(payload, removed);
    payload += inserted;
    if (!Append(Kind::Edit, payload, TextSize() - removed + inserted.size(), Now())) return false;
    bytesSinceText_ += payload.size();
    ++editsSinceText_;
    const bool often = editsSinceText_ >= kCheckpointEdits && text.size() <= kShortText;
    if (!often && bytesSinceText_ < std::max<std::uint64_t>(kCheckpointMinimum, text.size())) return true;
    // A checkpoint keeps old versions quick to rebuild. The empty edit after it
    // keeps the log's end marked as unsaved.
    return AppendText(text) && AppendNothing(text.size());
}

bool Log::AppendMark(Kind kind) { return Append(kind, {}, TextSize(), Now()); }

bool Log::Compact(std::uint64_t limit) {
    if (end_ <= limit || entries_.size() < 2) return true;
    // Keep the newest entries that fit in half the limit.
    std::size_t keep = entries_.size() - 1;
    for (std::uint64_t size = 0; keep > 1; --keep) {
        size += entries_[keep].size + kOverhead;
        if (size > limit / 2) break;
    }
    const auto first = TextAt(keep);
    if (!first) return false;
    const std::wstring temporary = file_ + L".tmp";
    DeleteFileW(temporary.c_str());
    auto next = Open(temporary, path_);
    if (!next || !next->Append(Kind::Text, *first, first->size(), entries_[keep].time)) return false;
    if (entries_[keep].kind != Kind::Text && entries_[keep].kind != Kind::Edit) next->AppendMark(entries_[keep].kind);
    std::string payload;
    for (std::size_t i = keep + 1; i < entries_.size(); ++i) {
        payload.resize(entries_[i].size);
        if (!ReadAt(entries_[i].at, payload.data(), payload.size()) || !next->Append(entries_[i].kind, payload, entries_[i].textSize, entries_[i].time)) {
            return false;
        }
    }
    if (!mark_.empty()) next->SetFileMark(mark_);
    next->handle_.reset();
    handle_.reset();
    MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    auto reopened = Open(file_, path_);
    if (!reopened) return false;
    *this = std::move(*reopened);
    return true;
}

std::wstring LogFileFor(const std::wstring& folder, const std::wstring& documentPath) {
    std::wstring key = documentPath;
    CharLowerBuffW(key.data(), static_cast<DWORD>(key.size()));
    return folder + L"\\" + platform::ToWide(mdp::Sha256Hex(platform::ToUtf8(key))).substr(0, 32) + L".log";
}

} // namespace mdpp::history
