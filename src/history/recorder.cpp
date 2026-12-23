#include "recorder.h"

#include <objbase.h>

#include <filesystem>

#include "../editor/text_file.h"

namespace mdpp::history {
namespace {

constexpr wchar_t kMarker[] = L".unsaved";
constexpr wchar_t kFileMark[] = L".file"; // Holds the name of the log.
constexpr wchar_t kOlder[] = L"-older.log"; // Instead of a log that a newer MD++ wrote.
constexpr std::uint64_t kLogLimit = 64ull * 1024 * 1024;

void DeleteLog(const std::wstring& file) {
    DeleteFileW(file.c_str());
    DeleteFileW((file + kDamaged).c_str());
}

// The same for a file under any name, as long as it stays on its drive. Empty if the
// drive does not keep such numbers.
std::string MarkOf(const std::wstring& path) {
    const platform::UniqueHandle file(CreateFileW(path.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr));
    DWORD serial = 0, features = 0;
    FILE_ID_INFO id{};
    if (file.get() == INVALID_HANDLE_VALUE || !GetVolumeInformationByHandleW(file.get(), nullptr, 0, &serial, nullptr, &features, nullptr, 0) ||
        !(features & FILE_SUPPORTS_OPEN_BY_FILE_ID) || !GetFileInformationByHandleEx(file.get(), FileIdInfo, &id, sizeof id)) {
        return {};
    }
    std::string name;
    const auto hex = [&](const unsigned char* bytes, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) name += "0123456789abcdef"[bytes[i] >> 4], name += "0123456789abcdef"[bytes[i] & 15];
    };
    hex(reinterpret_cast<const unsigned char*>(&id.VolumeSerialNumber), sizeof id.VolumeSerialNumber);
    hex(id.FileId.Identifier, sizeof id.FileId.Identifier);
    return name;
}

std::wstring MarkPath(const std::string& mark) { return Recorder::Folder() + L"\\" + platform::ToWide(mark) + kFileMark; }

} // namespace

std::wstring Recorder::Folder() {
    const std::wstring folder = platform::LocalFolder() + L"\\History";
    CreateDirectoryW(folder.c_str(), nullptr);
    return folder;
}

std::vector<LeftBehind> Recorder::FindLeftBehind() {
    std::vector<LeftBehind> found;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(Folder(), error)) {
        if (entry.path().extension() != kMarker) continue;
        const std::wstring log = std::filesystem::path(entry.path()).replace_extension().wstring();
        const platform::UniqueHandle free(CreateFileW(log.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr));
        if (free.get() == INVALID_HANDLE_VALUE) {
            if (GetLastError() == ERROR_FILE_NOT_FOUND) DeleteFileW(entry.path().c_str());
            continue; // Otherwise another window has it open.
        }
        found.push_back({log, platform::ToWide(editor::ReadWholeFile(entry.path().wstring()).bytes)});
    }
    return found;
}

void Recorder::SetMarker(bool unsaved) {
    if (file_.empty() || marked_ == unsaved) return;
    const std::wstring marker = file_ + kMarker;
    if (unsaved) editor::WriteFileAtomically(marker, log_ ? platform::ToUtf8(log_->DocumentPath()) : std::string{});
    else DeleteFileW(marker.c_str());
    marked_ = unsaved;
}

void Recorder::OpenLog(const std::wstring& path) {
    file_ = LogFileFor(Folder(), path);
    if (Log::IsNewer(file_)) file_.replace(file_.size() - 4, 4, kOlder);
    if (GetFileAttributesW(file_.c_str()) == INVALID_FILE_ATTRIBUTES) {
        const std::string mark = MarkOf(path);
        const std::wstring name = mark.empty() ? L"" : platform::ToWide(editor::ReadWholeFile(MarkPath(mark)).bytes);
        const std::wstring old = Folder() + L"\\" + name;
        if (!name.empty() && name.find_first_of(L"\\/:") == std::wstring::npos && GetFileAttributesW(old.c_str()) != INVALID_FILE_ATTRIBUTES) {
            log_ = Log::Open(old, path);
            // If something has the old name, the log may be about that.
            const bool renamed = log_ && log_->FileMark() == mark && GetFileAttributesW(log_->DocumentPath().c_str()) == INVALID_FILE_ATTRIBUTES;
            log_.reset();
            if (renamed && MoveFileExW(old.c_str(), file_.c_str(), 0)) {
                MoveFileExW((old + kMarker).c_str(), (file_ + kMarker).c_str(), 0);
                MoveFileExW((old + kDamaged).c_str(), (file_ + kDamaged).c_str(), 0);
                if ((log_ = Log::Open(file_, path))) log_->SetPath(path);
            }
        }
    }
    if (!log_) log_ = Log::Open(file_, path);
    if (!log_) file_.clear();
}

// Saving makes a new file, so this is done after every save.
void Recorder::MarkFile() {
    if (!log_ || untitled_) return;
    const std::string mark = MarkOf(log_->DocumentPath()), before = log_->FileMark();
    if (mark.empty()) return;
    const std::string name = platform::ToUtf8(std::filesystem::path(file_).filename().wstring());
    if (mark == before && editor::ReadWholeFile(MarkPath(mark)).bytes == name) return;
    if (!before.empty() && mark != before) DeleteFileW(MarkPath(before).c_str());
    editor::WriteFileAtomically(MarkPath(mark), name);
    log_->SetFileMark(mark);
}

std::optional<std::string> Recorder::Start(const std::wstring& path, std::string_view text) {
    Stop();
    OpenLog(path);
    if (!log_) return std::nullopt;
    MarkFile();
    marked_ = GetFileAttributesW((file_ + kMarker).c_str()) != INVALID_FILE_ATTRIBUTES;
    log_->Compact(kLogLimit);
    std::optional<std::string> last;
    if (!log_->Entries().empty()) last = log_->TextAt(log_->Entries().size() - 1);
    const bool unsaved = log_->HasUnsaved();
    if (!last || *last != text) {
        log_->AppendText(text);
        if (unsaved && last) {
            marked_ = false;
            SetMarker(true); // Still there if this run ends before the answer.
            return last;
        }
    } else if (unsaved) {
        log_->AppendMark(Kind::Saved);
    }
    SetMarker(false);
    return std::nullopt;
}

void Recorder::StartUntitled() {
    Stop();
    untitled_ = true;
}

std::optional<std::string> Recorder::Resume(const std::wstring& logFile) {
    Stop();
    log_ = Log::Open(logFile, L"");
    if (!log_ || log_->Entries().empty()) {
        log_.reset();
        return std::nullopt;
    }
    file_ = logFile;
    marked_ = true;
    untitled_ = log_->DocumentPath().empty();
    return log_->TextAt(log_->Entries().size() - 1);
}

void Recorder::Stop() {
    log_.reset();
    file_.clear();
    untitled_ = marked_ = false;
}

void Recorder::Edit(std::uint64_t offset, std::uint64_t removed, std::string_view inserted, std::string_view text) {
    if (!log_) {
        if (!untitled_) return;
        GUID id;
        wchar_t name[40];
        if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, name, ARRAYSIZE(name))) return;
        file_ = Folder() + L"\\new-" + std::wstring(name).substr(1, 36) + L".log";
        log_ = Log::Open(file_, L"");
        if (!log_) return;
        log_->AppendText({});
        offset = removed = 0;
        inserted = text;
    }
    if (!log_->AppendEdit(offset, removed, inserted, text)) {
        // The log and the document disagree: start again from what is certain.
        log_->AppendText({});
        log_->AppendEdit(0, 0, text, text);
    }
    SetMarker(true);
}

void Recorder::Saved(const std::wstring& path, std::string_view text) {
    if (log_ && !untitled_ && log_->DocumentPath() == path) {
        log_->AppendMark(Kind::Saved);
        SetMarker(false);
        MarkFile();
        return;
    }
    // First save, or saved under a new name: the new file gets its own log.
    const std::wstring old = file_;
    const bool drop = untitled_ && log_;
    if (log_ && !untitled_) log_->AppendMark(Kind::Discarded);
    SetMarker(false);
    Start(path, text);
    DropLeftBehind();
    if (drop) DeleteLog(old);
}

void Recorder::Discard() {
    if (!log_) return;
    SetMarker(false);
    if (untitled_) {
        const std::wstring old = file_;
        Stop();
        DeleteLog(old);
    } else {
        log_->AppendMark(Kind::Discarded);
    }
}

void Recorder::Clear(std::string_view text) {
    if (!log_) return;
    const std::wstring file = file_, path = log_->DocumentPath();
    const bool untitled = untitled_, unsaved = marked_;
    SetMarker(false);
    if (!log_->FileMark().empty()) DeleteFileW(MarkPath(log_->FileMark()).c_str());
    Stop();
    DeleteLog(file);
    file_ = file;
    untitled_ = untitled;
    log_ = Log::Open(file, path);
    if (!log_) return;
    MarkFile();
    if (unsaved) Edit(1, 0, {}, text); // Does not fit an empty log, so it records the whole text as unsaved.
    else log_->AppendText(text);
}

} // namespace mdpp::history
