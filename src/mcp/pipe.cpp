#include "pipe.h"

#include <aclapi.h>
#include <sddl.h>

#include <algorithm>
#include <chrono>
#include <functional>
#include <vector>

namespace mdpp::mcp {
namespace {

using platform::UniqueHandle;

constexpr std::size_t kLongestLine = 8 * 1024 * 1024;
constexpr DWORD kBuffer = 64 * 1024, kConnectionMs = 5'000, kRetryMs = 1'000, kClientWaitMs = 3'000;
constexpr auto kAnswerTime = std::chrono::seconds(10);
constexpr char kBusy[] = R"({"text":"MD++ is waiting for the user to answer a question. Try again.","error":true,"retry":true})";

// Separate settings folders, as tests use, get separate pipes.
std::wstring PipeName() {
    return L"\\\\.\\pipe\\MDPlusPlus-" + std::to_wstring(std::hash<std::wstring>{}(platform::RoamingFolder()));
}

struct LocalDeleter {
    void operator()(void* memory) const { LocalFree(memory); }
};

std::vector<BYTE> CurrentUser() {
    HANDLE raw = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &raw)) return {};
    const UniqueHandle token(raw);
    DWORD size = 0;
    GetTokenInformation(token.get(), TokenUser, nullptr, 0, &size);
    std::vector<BYTE> user(size);
    if (size == 0 || !GetTokenInformation(token.get(), TokenUser, user.data(), size, &size)) return {};
    return user;
}

PSID SidIn(const std::vector<BYTE>& user) { return reinterpret_cast<const TOKEN_USER*>(user.data())->User.Sid; }

// Starts one transfer and waits for it, the stop event or the time limit.
bool Transfer(HANDLE pipe, HANDLE stop, DWORD limit, DWORD& moved, const std::function<BOOL(OVERLAPPED*)>& start) {
    const UniqueHandle done(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (!done) return false;
    OVERLAPPED overlapped{};
    overlapped.hEvent = done.get();
    if (!start(&overlapped)) {
        const DWORD error = GetLastError();
        if (error == ERROR_PIPE_CONNECTED) return true;
        if (error != ERROR_IO_PENDING) return false;
        const HANDLE either[] = {done.get(), stop};
        if (WaitForMultipleObjects(stop ? 2 : 1, either, FALSE, limit) != WAIT_OBJECT_0) CancelIoEx(pipe, &overlapped);
    }
    // Waits even after cancelling: Windows still owns the memory until then.
    return GetOverlappedResult(pipe, &overlapped, &moved, TRUE) != 0;
}

bool ReadLine(HANDLE pipe, HANDLE stop, DWORD limit, std::string& line) {
    std::vector<char> buffer(kBuffer);
    while (line.size() <= kLongestLine) {
        DWORD moved = 0;
        if (!Transfer(pipe, stop, limit, moved, [&](OVERLAPPED* o) { return ReadFile(pipe, buffer.data(), kBuffer, nullptr, o); }) || moved == 0) return false;
        line.append(buffer.data(), moved);
        if (line.ends_with('\n')) {
            line.pop_back();
            return true;
        }
    }
    return false;
}

bool WriteLine(HANDLE pipe, HANDLE stop, DWORD limit, std::string line) {
    line += '\n';
    for (std::size_t at = 0; at < line.size();) {
        DWORD moved = 0;
        const DWORD size = static_cast<DWORD>(std::min<std::size_t>(line.size() - at, kBuffer));
        if (!Transfer(pipe, stop, limit, moved, [&](OVERLAPPED* o) { return WriteFile(pipe, line.data() + at, size, nullptr, o); }) || moved == 0) return false;
        at += moved;
    }
    return true;
}

} // namespace

void PipeServer::Start(HWND window, UINT message) {
    if (Running()) return;
    stop_.reset(CreateEventW(nullptr, TRUE, FALSE, nullptr));
    if (stop_) thread_ = std::thread([this, window, message] { Run(window, message); });
}

void PipeServer::Stop() {
    if (!Running()) return;
    SetEvent(stop_.get());
    {
        const std::lock_guard guard(lock_);
        for (const auto& request : waiting_) request->answer.set_value(kBusy);
        waiting_.clear();
    }
    thread_.join();
}

std::shared_ptr<Request> PipeServer::Next() {
    const std::lock_guard guard(lock_);
    if (waiting_.empty()) return nullptr;
    const auto request = waiting_.front();
    waiting_.pop_front();
    return request;
}

std::string PipeServer::Ask(std::string line, HWND window, UINT message) {
    const auto request = std::make_shared<Request>();
    request->line = std::move(line);
    auto answer = request->answer.get_future();
    {
        const std::lock_guard guard(lock_);
        waiting_.push_back(request);
    }
    PostMessageW(window, message, 0, 0);
    const HANDLE stop = stop_.get();
    const auto limit = std::chrono::steady_clock::now() + kAnswerTime;
    while (answer.wait_for(std::chrono::milliseconds(20)) != std::future_status::ready) {
        const bool stopping = WaitForSingleObject(stop, 0) == WAIT_OBJECT_0;
        if (!stopping && std::chrono::steady_clock::now() < limit) continue;
        const std::lock_guard guard(lock_);
        const auto place = std::ranges::find(waiting_, request);
        // Withdrawn, so that it cannot run later. If it has begun, its answer comes.
        if (place != waiting_.end()) {
            waiting_.erase(place);
            return kBusy;
        }
        if (stopping) return kBusy;
    }
    return answer.get();
}

void PipeServer::Run(HWND window, UINT message) {
    const std::vector<BYTE> user = CurrentUser();
    LPWSTR sid = nullptr;
    if (user.empty() || !ConvertSidToStringSidW(SidIn(user), &sid)) return;
    const std::unique_ptr<wchar_t, LocalDeleter> sidOwner(sid);
    const std::wstring access = L"O:" + std::wstring(sid) + L"D:P(A;;GA;;;" + sid + L")"; // This user and nobody else.
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(access.c_str(), SDDL_REVISION_1, &descriptor, nullptr)) return;
    const std::unique_ptr<void, LocalDeleter> descriptorOwner(descriptor);
    SECURITY_ATTRIBUTES security{sizeof security, descriptor, FALSE};
    const std::wstring name = PipeName();
    const HANDLE stop = stop_.get();

    UniqueHandle pipe;
    while (WaitForSingleObject(stop, 0) != WAIT_OBJECT_0) {
        if (!pipe) {
            pipe.reset(CreateNamedPipeW(name.c_str(), PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED | FILE_FLAG_FIRST_PIPE_INSTANCE,
                                        PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT | PIPE_REJECT_REMOTE_CLIENTS, 1, kBuffer, kBuffer, 0, &security));
            if (pipe.get() == INVALID_HANDLE_VALUE) {
                pipe.release();
                // Another MD++ window has it; take over once that closes.
                if (WaitForSingleObject(stop, kRetryMs) == WAIT_OBJECT_0) return;
                continue;
            }
        }
        DWORD moved = 0;
        if (Transfer(pipe.get(), stop, INFINITE, moved, [&](OVERLAPPED* o) { return ConnectNamedPipe(pipe.get(), o); })) {
            std::string line;
            if (ReadLine(pipe.get(), stop, kConnectionMs, line) && WriteLine(pipe.get(), stop, kConnectionMs, Ask(std::move(line), window, message))) {
                std::string rest;
                ReadLine(pipe.get(), stop, kConnectionMs, rest); // Ends when the other side has read the answer and closed.
            }
        }
        DisconnectNamedPipe(pipe.get());
    }
}

std::optional<std::string> AskApp(const std::string& line) {
    const std::wstring name = PipeName();
    UniqueHandle pipe;
    const ULONGLONG limit = GetTickCount64() + kClientWaitMs;
    for (;;) {
        // The app may learn who is calling, but not act as them.
        pipe.reset(CreateFileW(name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED | SECURITY_SQOS_PRESENT | SECURITY_IDENTIFICATION, nullptr));
        if (pipe.get() != INVALID_HANDLE_VALUE) break;
        pipe.release();
        if (GetLastError() == ERROR_FILE_NOT_FOUND || GetTickCount64() > limit) return {};
        if (!WaitNamedPipeW(name.c_str(), 200)) Sleep(10);
    }
    // Another account could have made a pipe of this name first.
    PSID owner = nullptr;
    PSECURITY_DESCRIPTOR descriptor = nullptr;
    if (GetSecurityInfo(pipe.get(), SE_KERNEL_OBJECT, OWNER_SECURITY_INFORMATION, &owner, nullptr, nullptr, nullptr, &descriptor) != ERROR_SUCCESS) return {};
    const std::unique_ptr<void, LocalDeleter> descriptorOwner(descriptor);
    const std::vector<BYTE> user = CurrentUser();
    if (user.empty() || !owner || !EqualSid(owner, SidIn(user))) return {};

    constexpr DWORD kAnswerMs = 60'000;
    std::string answer;
    if (!WriteLine(pipe.get(), nullptr, kConnectionMs, line) || !ReadLine(pipe.get(), nullptr, kAnswerMs, answer)) return {};
    return answer;
}

} // namespace mdpp::mcp
