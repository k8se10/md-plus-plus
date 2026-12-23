// Random input for what the app itself reads: the converters, encodings, the session,
// messages from an AI, and the text on screen. MSVC's libFuzzer, with address checks.
// The first byte chooses the reader. tests/core/fuzz_core.cpp does the same for the core.
//
//   cmake -B build/fuzz -S . -DBUILD_TESTING=ON -DMDPP_FUZZ=ON
//   cmake --build build/fuzz --config Release --target fuzz_app
//   build/fuzz/tests/Release/fuzz_app.exe -max_len=2048 -timeout=10 FOLDER
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <vector>

#include "../src/convert/formats.h"
#include "../src/convert/markdown_variants.h"
#include "../src/editor/markup_colors.h"
#include "../src/editor/text_file.h"
#include "../src/history/diff.h"
#include "../src/mcp/json.h"
#include "../src/mcp/protocol.h"
#include "../src/ui/session.h"

using namespace mdpp;

static void Must(bool holds, const char* what) {
    if (holds) return;
    std::fprintf(stderr, "BROKEN: %s\n", what);
    std::abort();
}

static void Encodings(std::string_view bytes) {
    const editor::DecodedText text = editor::Decode(bytes);
    const auto back = editor::Encode(text.utf8, text.format);
    if (text.exact) Must(back && *back == bytes, "an exact text saves as the same bytes");
    for (const auto encoding : {editor::Encoding::Utf8, editor::Encoding::Utf8Bom, editor::Encoding::Utf16Le, editor::Encoding::Utf16Be, editor::Encoding::Ansi}) {
        editor::TextFormat format;
        format.encoding = encoding;
        const editor::DecodedText chosen = editor::Decode(bytes, format);
        const auto again = editor::Encode(chosen.utf8, chosen.format);
        if (chosen.exact) Must(again && *again == bytes, "so does one read in a chosen encoding");
    }
}

static void Compared(std::string_view text) {
    const std::size_t half = std::min(text.find('\0'), text.size());
    const std::string_view one = text.substr(0, half), two = text.substr(std::min(half + 1, text.size()));
    const auto before = history::SplitLines(one), after = history::SplitLines(two);
    std::string built;
    std::size_t from = 0, to = 0;
    for (const history::Difference& each : history::Compare(before, after)) {
        Must(each.oldBegin >= from && each.newBegin >= to && each.oldBegin <= each.oldEnd && each.newBegin <= each.newEnd && each.oldEnd <= before.size() && each.newEnd <= after.size(), "differences come in order");
        for (; from < each.oldBegin; ++from, ++to) built += before[from];
        Must(to == each.newBegin, "what is between them is the same");
        for (; to < each.newEnd; ++to) built += after[to];
        from = each.oldEnd;
    }
    for (; from < before.size(); ++from) built += before[from];
    Must(built == two, "the differences turn one text into the other");
}

static void Colours(std::string_view text) {
    for (int i = 0; i <= static_cast<int>(editor::Highlight::Rtf); ++i) {
        const auto language = static_cast<editor::Highlight>(i);
        const auto lines = history::SplitLines(text);
        int state = 0;
        for (std::size_t j = 0; j < lines.size(); ++j) {
            std::vector<unsigned char> styles(lines[j].size()); // Its own memory, so that one byte too far is noticed.
            state = editor::StyleMarkupLine(language, lines[j], j + 1 < lines.size() ? lines[j + 1] : std::string_view(), state, styles.data());
        }
        for (const editor::Tint& tint : editor::FindTints(language, text)) Must(tint.begin <= tint.end && tint.end <= text.size(), "a coloured word lies in the text");
    }
}

static void Messages(std::string_view text) {
    if (const auto json = mcp::Json::Parse(text)) {
        const std::string written = json->Write();
        Must(written.find('\n') == std::string::npos, "a message is one line");
        const auto again = mcp::Json::Parse(written);
        Must(again && again->Write() == written, "a message survives writing");
    }
    mcp::Protocol protocol;
    const auto answer = protocol.Answer(text, [](const std::string&, const std::string&, const mcp::Json& arguments) { return mcp::Reply{arguments.Write()}; });
    if (answer) Must(mcp::Json::Parse(*answer).has_value(), "every answer is JSON");
}

static void Sessions(std::string_view text) {
    std::wstring wide;
    for (const char c : text) wide += static_cast<wchar_t>(static_cast<unsigned char>(c));
    const std::wstring written = ui::WriteSession(ui::ReadSession(wide));
    Must(ui::WriteSession(ui::ReadSession(written)) == written, "a session survives writing");
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size < 2) return 0;
    const std::string_view text(reinterpret_cast<const char*>(data) + 2, size - 2);
    constexpr int kFormats = static_cast<int>(convert::Format::Xml) + 1;
    const auto other = static_cast<convert::Format>(data[1] % kFormats);
    switch (data[0] % 8) {
    case 0: {
        const convert::Converted mdp = convert::ToMdp(text, other);
        for (int i = 0; i < kFormats; ++i) convert::FromMdp(mdp.text, static_cast<convert::Format>(i));
        break;
    }
    case 1: convert::ToMdp(convert::FromMdp(text, other).text, other); break;
    case 2: {
        convert::VariantToMdp(text, convert::GuessVariant(text));
        convert::VariantToMdp(text, convert::Certainly(static_cast<convert::Variant>(data[1] % convert::kVariants)));
        convert::GuessLanguage(text);
        break;
    }
    case 3: Encodings(text); break;
    case 4: Compared(text); break;
    case 5: Colours(text); break;
    case 6: Messages(text); break;
    default: Sessions(text);
    }
    return 0;
}
