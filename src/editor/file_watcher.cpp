#include "file_watcher.h"

#include <chrono>
#include <map>
#include <utility>

namespace mdpp::editor {

void FileWatcher::Start(HWND window, UINT message) {
    thread_ = std::jthread([this, window, message](std::stop_token stop) {
        std::map<std::wstring, FileStamp> last;
        while (!stop.stop_requested()) {
            std::vector<WatchedFile> files;
            {
                std::unique_lock hold(lock_);
                wake_.wait_for(hold, stop, std::chrono::seconds(1), [] { return false; });
                files = files_;
            }
            std::map<std::wstring, FileStamp> seen;
            bool changed = false;
            for (const WatchedFile& file : files) {
                if (stop.stop_requested()) return;
                const FileStamp now = StampOf(file.path);
                const auto before = last.find(file.path);
                // The same twice in a row: whoever is writing it has finished.
                if (!(now == file.known) && !(now == file.declined) && before != last.end() && before->second == now) changed = true;
                seen[file.path] = now;
            }
            last = std::move(seen);
            if (changed) PostMessageW(window, message, 0, 0);
        }
    });
}

void FileWatcher::Watch(std::vector<WatchedFile> files) {
    const std::scoped_lock hold(lock_);
    files_ = std::move(files);
}

} // namespace mdpp::editor
