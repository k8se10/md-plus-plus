// The history of one document: an append-only, checksummed file in local app
// data. Each change is stored as "replace this range", so it stays small. A damaged
// record costs only the versions up to the next whole text; nothing is cut off, and
// a copy of the damaged file is kept beside it.
//
// File: magic line, then a Path record, then records:
//   u32 magic, u8 kind, i64 time (Unix ms), u32 size, payload, u32 CRC-32 of
//   everything from kind to payload. Little endian.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "../platform/win32.h"

namespace mdpp::history {

enum class Kind : std::uint8_t {
    Path = 0,      // Payload: the document's path, empty if never saved.
    Text = 1,      // The whole text, as opened from disk or as a checkpoint.
    Edit = 2,      // u64 offset, u64 removed bytes, inserted bytes.
    Saved = 3,     // The text so far is what is on disk.
    Discarded = 4, // The user chose not to keep the changes before this.
    Mark = 5,      // Payload: the name of the small file that finds this log after a rename.
    // A reader skips kinds it does not know.
};

struct Entry {
    Kind kind;
    std::int64_t time;
    std::uint64_t at;   // Payload position in the file.
    std::uint32_t size; // Payload size.
    std::uint64_t textSize; // Size of the text after this entry.
};

class Log {
public:
    // Opens or creates a log. Fails if another window is using it, or if a newer
    // MD++ wrote it: that one is left exactly as it is.
    static std::optional<Log> Open(const std::wstring& file, const std::wstring& documentPath);

    static bool IsNewer(const std::wstring& file); // Written by a newer MD++.

    const std::vector<Entry>& Entries() const { return entries_; }
    const std::wstring& DocumentPath() const { return path_; }
    std::uint64_t TextSize() const { return entries_.empty() ? 0 : entries_.back().textSize; }
    // True if the log ends in changes that were neither saved nor discarded.
    bool HasUnsaved() const;
    // The text after an entry; nothing if the log cannot be read any more.
    std::optional<std::string> TextAt(std::size_t index) const;

    bool AppendText(std::string_view text);
    // text is the whole new text; [offset, offset + inserted) is what changed.
    bool AppendEdit(std::uint64_t offset, std::uint64_t removed, std::string_view inserted, std::string_view text);
    bool AppendMark(Kind kind);
    void SetPath(const std::wstring& path); // The document was renamed.
    const std::string& FileMark() const { return mark_; }
    void SetFileMark(const std::string& mark);

    // Drops the oldest entries once the file is over this size.
    bool Compact(std::uint64_t limit);

private:
    bool Append(Kind kind, std::string_view payload, std::uint64_t textSize, std::int64_t time);
    bool ReadAt(std::uint64_t at, void* to, std::size_t size) const;
    bool Scan(); // False: written by a newer MD++.
    void Heal(bool unsaved);
    bool AppendNothing(std::uint64_t textSize);

    std::wstring file_;
    std::wstring path_;
    platform::UniqueHandle handle_;
    std::uint64_t end_ = 0;
    std::uint64_t bytesSinceText_ = 0, editsSinceText_ = 0;
    bool known_ = true; // False after a damaged record, until the next whole text.
    std::string mark_;
    std::vector<Entry> entries_;
};

inline constexpr wchar_t kDamaged[] = L".damaged"; // After a log's name: a copy from before the first repair.

// The log file for a document: a hash of its path, so names stay short and
// private in folder listings.
std::wstring LogFileFor(const std::wstring& folder, const std::wstring& documentPath);

} // namespace mdpp::history
