// mdpp-mcp: started by an AI application, connects it to the open MD++ window.
// Messages arrive on standard input and answers leave on standard output, one
// line each.

#include <windows.h>

#include <fcntl.h>
#include <io.h>

#include <cstdio>
#include <iostream>
#include <mutex>
#include <set>
#include <string>
#include <thread>

#include "../mcp/pipe.h"
#include "../mcp/protocol.h"

namespace {

using mdpp::mcp::Json;
using mdpp::mcp::Reply;

constexpr ULONGLONG kPatienceMs = 25'000; // Below the time limits of common clients.
constexpr DWORD kPollMs = 250;
constexpr char kNotOpen[] = "MD++ is not accepting AI connections. Ask the user to open it and choose AI > Let AI Apps Connect.";

std::mutex output;
std::mutex cancelLock;
std::set<std::string> cancelled; // Ids, as written.

bool Cancelled(const std::string& id) {
    const std::lock_guard guard(cancelLock);
    return cancelled.contains(id);
}

Reply Ask(const std::string& id, const std::string& client, const std::string& tool, const Json& arguments) {
    const std::string line = Json::Object({{"client", Json::Text(client)}, {"tool", Json::Text(tool)}, {"arguments", arguments}}).Write();
    const ULONGLONG limit = GetTickCount64() + kPatienceMs;
    for (;;) {
        const auto answer = mdpp::mcp::AskApp(line);
        if (!answer) return {kNotOpen, true};
        const auto parsed = Json::Parse(*answer);
        if (!parsed) return {"MD++ gave an unreadable answer.", true};
        const Reply reply{(*parsed)["text"].AsText(), (*parsed)["error"].AsBool(), (*parsed)["retry"].AsBool()};
        if (!reply.retry || GetTickCount64() > limit || Cancelled(id)) return reply;
        Sleep(kPollMs);
    }
}

void Handle(mdpp::mcp::Protocol& protocol, const std::string& line, const std::string& id) {
    const auto answer = protocol.Answer(line, [&](const std::string& client, const std::string& tool, const Json& arguments) { return Ask(id, client, tool, arguments); });
    if (!answer || Cancelled(id)) return;
    const std::lock_guard guard(output);
    std::fwrite(answer->data(), 1, answer->size(), stdout);
    std::fputc('\n', stdout);
    std::fflush(stdout);
}

} // namespace

int main() {
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
    mdpp::mcp::Protocol protocol;
    for (std::string line; std::getline(std::cin, line);) {
        if (line.ends_with('\r')) line.pop_back();
        if (line.empty()) continue;
        const auto message = Json::Parse(line);
        const std::string id = message ? (*message)["id"].Write() : "null";
        if (message && (*message)["method"].AsText() == "notifications/cancelled") {
            const std::lock_guard guard(cancelLock);
            cancelled.insert((*message)["params"]["requestId"].Write());
            continue;
        }
        // Waiting must not hold up other calls. Everything else runs in order.
        if (message && mdpp::mcp::Protocol::ToolIn(*message) == "wait") std::thread([protocol, line, id]() mutable { Handle(protocol, line, id); }).detach();
        else Handle(protocol, line, id);
    }
    // The client has gone; a wait still running has nobody to answer.
    std::fflush(stdout);
    ExitProcess(0);
}
