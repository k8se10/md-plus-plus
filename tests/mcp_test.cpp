// The AI connection's JSON and protocol, without the app.
#include <cstdio>
#include <string>

#include "../src/mcp/protocol.h"

using namespace mdpp::mcp;

namespace {

int failures = 0;

void Check(const char* name, bool good) {
    if (good) return;
    std::printf("FAIL %s\n", name);
    ++failures;
}

} // namespace

int main() {
    for (const char* text : {R"({"a":[1,-2.5e3,true,null,"x\n\"\\"],"b":{}})", "[]", "\"\xC3\xA9\"", "0"}) {
        const auto parsed = Json::Parse(text);
        Check(text, parsed && parsed->Write() == text);
    }
    for (const char* text : {"", "{", "[1,]", "{\"a\"}", "01", "1.", "nul", "[1] 2", "\"a", "\"\n\"", "\"\xFF\"", "\"\xED\xA0\x80\"", "{a:1}", "-", "\"\\x\""}) {
        Check((std::string("refuses ") + text).c_str(), !Json::Parse(text));
    }
    const std::string u = "\\u";
    Check("a pair is one character", Json::Parse("\"" + u + "d83d" + u + "de00\"")->AsText() == "\xF0\x9F\x98\x80");
    Check("half a pair is replaced", Json::Parse("\"" + u + "d83d" + u + "0041\"")->AsText() == "\xEF\xBF\xBD" "A");
    Check("NUL is replaced", Json::Parse("\"" + u + "0000\"")->AsText() == "\xEF\xBF\xBD");
    Check("control characters are escaped", Json::Text("\x01").Write() == "\"" + u + "0001\"");
    Check("deep nesting is refused", !Json::Parse(std::string(100'000, '[')));

    Protocol protocol;
    std::string calledBy;
    const auto call = [&](const std::string& client, const std::string& tool, const Json& arguments) {
        calledBy = client;
        return Reply{tool + " " + arguments["doc"].Write(), tool == "edit"};
    };
    const auto ask = [&](const std::string& text) {
        const auto answer = protocol.Answer(text, call);
        return answer ? *Json::Parse(*answer) : Json();
    };
    Json answer = ask(R"({"jsonrpc":"2.0","id":1,"method":"initialize","params":{"protocolVersion":"2025-06-18","clientInfo":{"name":"Old","version":"1"},"capabilities":{}}})");
    Check("handshake", answer["result"]["protocolVersion"].AsText() == "2025-06-18" && !answer["result"]["instructions"].AsText().empty());
    answer = ask(R"({"jsonrpc":"2.0","id":2,"method":"initialize","params":{"protocolVersion":"1999-01-01","clientInfo":{"name":"Old"}}})");
    Check("handshake offers a known version", answer["result"]["protocolVersion"].AsText() == "2025-11-25");
    Check("notifications get no answer", ask(R"({"jsonrpc":"2.0","method":"notifications/initialized"})").Type() == Json::Kind::Null);
    answer = ask(R"({"jsonrpc":"2.0","id":"x","method":"tools/call","params":{"name":"read","arguments":{"doc":3}}})");
    Check("a call", answer["id"].AsText() == "x" && answer["result"]["content"].Items()[0]["text"].AsText() == "read 3" && calledBy == "Old" && !answer["result"].Has("resultType"));
    Check("an error is the tool's", ask(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"edit"}})")["result"]["isError"].AsBool());
    Check("unknown tool", ask(R"({"jsonrpc":"2.0","id":3,"method":"tools/call","params":{"name":"format_disk"}})")["error"]["code"].AsInteger() == -32602);
    Check("unknown method", ask(R"({"jsonrpc":"2.0","id":3,"method":"nope"})")["error"]["code"].AsInteger() == -32601);
    Check("broken message", ask("{")["error"]["code"].AsInteger() == -32700);

    const std::string meta = R"("_meta":{"io.modelcontextprotocol/protocolVersion":"2026-07-28","io.modelcontextprotocol/clientInfo":{"name":"New"},"io.modelcontextprotocol/clientCapabilities":{}})";
    answer = ask(R"({"jsonrpc":"2.0","id":4,"method":"server/discover","params":{)" + meta + "}}");
    Check("discover", answer["result"]["supportedVersions"].Items()[0].AsText() == "2026-07-28" && answer["result"]["resultType"].AsText() == "complete");
    answer = ask(R"({"jsonrpc":"2.0","id":5,"method":"tools/call","params":{"name":"docs",)" + meta + "}}");
    Check("a call without a handshake", answer["result"]["resultType"].AsText() == "complete" && calledBy == "New");
    answer = ask(R"({"jsonrpc":"2.0","id":6,"method":"tools/list","params":{"_meta":{"io.modelcontextprotocol/protocolVersion":"2030-01-01"}}})");
    Check("newer version is refused", answer["error"]["code"].AsInteger() == -32022 && answer["error"]["data"]["supported"].Items().size() == 1);

    answer = ask(R"({"jsonrpc":"2.0","id":7,"method":"tools/list"})");
    Check("seven tools", answer["result"]["tools"].Items().size() == 7);
    for (const Json& tool : answer["result"]["tools"].Items()) Check("a tool is complete", !tool["name"].AsText().empty() && !tool["description"].AsText().empty() && tool["inputSchema"].IsObject());
    // Every connected AI pays for these on every request.
    const std::size_t tools = answer["result"]["tools"].Write().size(), rules = Instructions().size();
    std::printf("Tool list %zu bytes, rules %zu bytes\n", tools, rules);
    Check("the tool list stays small", tools < 3200);
    Check("the rules stay small", rules < 1000);
    std::printf(failures ? "%d failed\n" : "All MCP tests passed\n", failures);
    return failures ? 1 : 0;
}
