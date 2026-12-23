// Keeps the history of one open document, and finds work left behind by a
// crash. While a document has unsaved changes a small ".unsaved" file sits
// beside its log, so starting up never has to read every log. Another small file,
// named after what Windows calls the document's file whatever its name is, leads to
// the log after the document was renamed or moved outside MD++.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "log.h"

namespace mdpp::history {

struct LeftBehind {
    std::wstring logFile;
    std::wstring documentPath; // Empty if it was never saved.
};

class Recorder {
public:
    static std::wstring Folder();
    // Unsaved work not being edited by another window.
    static std::vector<LeftBehind> FindLeftBehind();

    // Begins with the text on disk. Returns unsaved text from an earlier run if
    // it differs; KeepLeftBehind or DropLeftBehind says what became of it.
    std::optional<std::string> Start(const std::wstring& path, std::string_view text);
    void DropLeftBehind() { SetMarker(false); }
    void StartUntitled(); // Creates nothing until the first change.
    std::optional<std::string> Resume(const std::wstring& logFile); // Continues a log; returns its text.
    void Stop();

    void Edit(std::uint64_t offset, std::uint64_t removed, std::string_view inserted, std::string_view text);
    void Saved(const std::wstring& path, std::string_view text);
    void Discard();
    void Clear(std::string_view text); // Deletes everything older than now.

    bool Unsaved() const { return marked_; } // There is text in the log that no file has.
    const std::wstring& File() const { return file_; }
    const Log* History() const { return log_ ? &*log_ : nullptr; }

private:
    void SetMarker(bool unsaved);
    void OpenLog(const std::wstring& path); // Finds it again if the document was renamed.
    void MarkFile();
    std::wstring file_;
    std::optional<Log> log_;
    bool untitled_ = false;
    bool marked_ = false;
};

} // namespace mdpp::history
