// The Model Context Protocol, without any input or output: one message in, one
// answer out. Speaks 2026-07-28 and the older versions that begin with a
// handshake.
#pragma once

#include <functional>
#include <optional>
#include <string>
#include <string_view>

#include "json.h"

namespace mdpp::mcp {

struct Reply {
    std::string text;
    bool error = false;
    bool retry = false; // Nothing to say yet: ask again shortly.
};

class Protocol {
public:
    // client: the name the AI application gives itself.
    using Call = std::function<Reply(const std::string& client, const std::string& tool, const Json& arguments)>;

    // Nothing if the message needs no answer.
    std::optional<std::string> Answer(std::string_view message, const Call& call);
    // The tool a message calls, if it is a well-formed call.
    static std::string ToolIn(const Json& message);

private:
    std::string client_; // From the handshake.
};

// What every connected AI is told, at the cost of its tokens: keep both short.
std::string_view Instructions();
std::string_view ToolList();

} // namespace mdpp::mcp
