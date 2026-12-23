// Notices when another program changes an open file. Looks once a second on a
// thread of its own, so a slow network drive never holds up the window, and works
// on drives that send no change notices.
#pragma once

#include <windows.h>

#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "text_file.h"

namespace mdpp::editor {

struct WatchedFile {
    std::wstring path;
    FileStamp known, declined; // Versions that are no news.
    bool operator==(const WatchedFile&) const = default;
};

class FileWatcher {
public:
    // Posts the message whenever a file is in a new version that has settled.
    void Start(HWND window, UINT message);
    void Watch(std::vector<WatchedFile> files);
    void Stop() { thread_ = {}; }

private:
    std::mutex lock_;
    std::condition_variable_any wake_;
    std::vector<WatchedFile> files_;
    std::jthread thread_;
};

} // namespace mdpp::editor
