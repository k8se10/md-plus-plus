// The private connection between mdpp-mcp.exe and the open app: a named pipe that
// only this Windows user can open, and never from another computer. One line in,
// one line out, then it closes.
#pragma once

#include <windows.h>

#include <deque>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "../platform/win32.h"

namespace mdpp::mcp {

struct Request {
    std::string line;
    std::promise<std::string> answer;
};

class PipeServer {
public:
    ~PipeServer() { Stop(); }
    // Posts message to the window whenever Next has something.
    void Start(HWND window, UINT message);
    void Stop();
    bool Running() const { return thread_.joinable(); }
    std::shared_ptr<Request> Next();

private:
    void Run(HWND window, UINT message);
    std::string Ask(std::string line, HWND window, UINT message);

    std::thread thread_;
    platform::UniqueHandle stop_;
    std::mutex lock_;
    std::deque<std::shared_ptr<Request>> waiting_;
};

// Nothing if the app is not running or not accepting AI connections.
std::optional<std::string> AskApp(const std::string& line);

} // namespace mdpp::mcp
