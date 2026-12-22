#include "recorder.h"

#include <objbase.h>

#include <filesystem>

#include "../editor/text_file.h"

namespace mdpp::history {
namespace {

constexpr wchar_t kMarker[] = L".unsaved";
constexpr std::uint64_t kLogLimit = 64ull * 1024 * 1024;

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

std::optional<std::string> Recorder::Start(const std::wstring& path, std::string_view text) {
    Stop();
    file_ = LogFileFor(Folder(), path);
    log_ = Log::Open(file_, path);
    if (!log_) {
        file_.clear();
        return std::nullopt;
    }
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
        return;
    }
    // First save, or saved under a new name: the new file gets its own log.
    const std::wstring old = file_;
    const bool drop = untitled_ && log_;
    if (log_ && !untitled_) log_->AppendMark(Kind::Discarded);
    SetMarker(false);
    Start(path, text);
    DropLeftBehind();
    if (drop) DeleteFileW(old.c_str());
}

void Recorder::Discard() {
    if (!log_) return;
    SetMarker(false);
    if (untitled_) {
        const std::wstring old = file_;
        Stop();
        DeleteFileW(old.c_str());
    } else {
        log_->AppendMark(Kind::Discarded);
    }
}

void Recorder::Clear(std::string_view text) {
    if (!log_) return;
    const std::wstring file = file_, path = log_->DocumentPath();
    const bool untitled = untitled_, unsaved = marked_;
    SetMarker(false);
    Stop();
    DeleteFileW(file.c_str());
    file_ = file;
    untitled_ = untitled;
    log_ = Log::Open(file, path);
    if (!log_) return;
    if (unsaved) Edit(1, 0, {}, text); // Does not fit an empty log, so it records the whole text as unsaved.
    else log_->AppendText(text);
}

} // namespace mdpp::history
