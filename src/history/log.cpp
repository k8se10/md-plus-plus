#include "log.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

#include "../mdp/sha256.h"

namespace mdpp::history {
namespace {

using platform::UniqueHandle;

constexpr std::string_view kMagicLine = "MDPP history 1\n";
constexpr std::uint32_t kRecordMagic = 0x3152484D;
constexpr std::size_t kHeaderSize = 4 + 1 + 8 + 4;
constexpr std::size_t kOverhead = kHeaderSize + 4;
constexpr std::size_t kEditHeader = 16;
constexpr std::uint64_t kCheckpointMinimum = 64 * 1024;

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
    log.Scan();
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

// Reads every record. Anything after the first damaged one is cut off, so that
// later appends are reachable again.
void Log::Scan() {
    LARGE_INTEGER length{};
    std::string magic(kMagicLine.size(), '\0');
    if (!GetFileSizeEx(handle_.get(), &length) || !ReadAt(0, magic.data(), magic.size()) || magic != kMagicLine) return;
    const auto fileSize = static_cast<std::uint64_t>(length.QuadPart);
    std::uint64_t at = kMagicLine.size(), textSize = 0;
    std::string payload;
    while (at + kOverhead <= fileSize) {
        char header[kHeaderSize];
        std::uint32_t crc = 0;
        if (!ReadAt(at, header, sizeof header) || Get<std::uint32_t>(header) != kRecordMagic) break;
        const auto kind = static_cast<Kind>(header[4]);
        const auto size = Get<std::uint32_t>(header + 13);
        if (size > fileSize - at - kOverhead) break;
        payload.resize(size);
        if (!ReadAt(at + kHeaderSize, payload.data(), size) || !ReadAt(at + kHeaderSize + size, &crc, 4)) break;
        if (crc != Crc(payload, Crc({header + 4, kHeaderSize - 4}))) break;
        if (kind == Kind::Path) {
            path_ = platform::ToWide(payload);
        } else if (kind == Kind::Text) {
            textSize = size;
            editsSinceText_ = 0;
        } else if (kind == Kind::Edit) {
            if (size < kEditHeader) break;
            const auto offset = Get<std::uint64_t>(payload.data()), removed = Get<std::uint64_t>(payload.data() + 8);
            if (offset > textSize || removed > textSize - offset) break;
            textSize = textSize - removed + (size - kEditHeader);
            editsSinceText_ += size;
        } else if (kind != Kind::Saved && kind != Kind::Discarded) {
            break;
        }
        if (kind != Kind::Path) entries_.push_back({kind, Get<std::int64_t>(header + 5), at + kHeaderSize, size, textSize});
        at += kOverhead + size;
    }
    end_ = at;
    if (end_ < fileSize) {
        LARGE_INTEGER to;
        to.QuadPart = static_cast<LONGLONG>(end_);
        if (SetFilePointerEx(handle_.get(), to, nullptr, FILE_BEGIN)) SetEndOfFile(handle_.get());
    }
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
    if (kind != Kind::Path) entries_.push_back({kind, time, end_ + kHeaderSize, static_cast<std::uint32_t>(payload.size()), textSize});
    end_ += record.size();
    return true;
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
    editsSinceText_ = 0;
    return Append(Kind::Text, text, text.size(), Now());
}

bool Log::AppendEdit(std::uint64_t offset, std::uint64_t removed, std::string_view inserted, std::string_view text) {
    if (entries_.empty() || offset > TextSize() || removed > TextSize() - offset) return false;
    std::string payload;
    Put(payload, offset);
    Put(payload, removed);
    payload += inserted;
    if (!Append(Kind::Edit, payload, TextSize() - removed + inserted.size(), Now())) return false;
    editsSinceText_ += payload.size();
    if (editsSinceText_ < std::max<std::uint64_t>(kCheckpointMinimum, text.size())) return true;
    // A checkpoint keeps old versions quick to rebuild. The empty edit after it
    // keeps the log's end marked as unsaved.
    std::string nothing;
    Put(nothing, std::uint64_t{0});
    Put(nothing, std::uint64_t{0});
    return AppendText(text) && Append(Kind::Edit, nothing, text.size(), Now());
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
