// Random input for everything in the MDP core that reads a document, with libFuzzer.
// The first byte chooses the reader, so one corpus serves them all.
//
//   build/fuzz/fuzz_core -max_len=4096 -timeout=10 -dict=tests/core/mdp.dict CORPUS
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>

#include "../../src/convert/mdp_to_markdown.h"
#include "../../src/library/mdp.h"
#include "../../src/library/safe_html.h"
#include "../../src/markdown/gfm.h"
#include "../../src/markup/markup.h"
#include "../../src/markup/mixed.h"
#include "../../src/mdp/data_block.h"
#include "../../src/mdp/document_type.h"

using namespace mdpp;

static void Must(bool holds, const char* what) {
    if (holds) return;
    std::fprintf(stderr, "BROKEN: %s\n", what);
    std::abort();
}

// Crude on purpose: a second opinion on what the library calls safe.
static void Safe(std::string_view html) {
    std::string lower(html);
    for (char& c : lower) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    for (const char* bad : {"<script", "<iframe", "<object", "<embed", "<form", "<style", "<link", "<meta", "<base", "href=\"javascript:", "src=\"javascript:", "href=\"data:text", "href=\"vbscript:"}) Must(lower.find(bad) == std::string::npos, bad);
}

static void Markup(convert::Node (*read)(std::string_view), std::string_view text) {
    convert::Report report;
    const convert::Node tree = read(text);
    const std::string written = convert::WriteMdp(tree, report);
    Must(convert::WriteMdp(read(text), report) == written, "reading twice gives the same");
    markdown::RenderUnsafeHtml(written);
    convert::WriteHtml(tree);
}

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0) return 0;
    const std::string_view text(reinterpret_cast<const char*>(data) + 1, size - 1);
    switch (data[0] % 10) {
    case 0: Markup(convert::ReadBBCode, text); break;
    case 1: Markup(convert::ReadTextile, text); break;
    case 2: Markup(convert::ReadMediaWiki, text); break;
    case 3: Markup(convert::ReadReStructuredText, text); break;
    case 4: Markup([](std::string_view html) { return convert::ParseHtml(html); }, text); break;
    case 5: {
        std::size_t last = 0;
        for (const auto& part : convert::FindMixed(text)) {
            Must(part.begin < part.end && part.end <= text.size() && part.begin >= last, "a part lies in the text, in order");
            last = part.begin;
        }
        convert::Report report;
        convert::ApplyMixed(text, report);
        break;
    }
    case 6: {
        const mdp::SplitDocument split = mdp::SplitDataBlock(text);
        for (const auto& file : split.attachments) Must(mdp::IsSafePath(file.path), "a packed file's path is safe");
        const std::string block = mdp::WriteDataBlock(split.attachments);
        const mdp::SplitDocument again = mdp::SplitDataBlock(block);
        Must(again.attachments.size() == split.attachments.size(), "packed files survive writing");
        for (std::size_t i = 0; i < again.attachments.size(); ++i) Must(again.attachments[i].path == split.attachments[i].path && again.attachments[i].bytes == split.attachments[i].bytes, "a packed file is unchanged");
        break;
    }
    case 7: {
        const mdp::DocumentType type = mdp::ReadDocumentType(text);
        if (!type.language.empty()) mdp::ToReadable(text, type.language);
        for (const char* language : {"ini", "python", "html", "json", "bat", "lua"}) mdp::ToReadable(text, language);
        if (const auto edit = mdp::StateVersion(text, "\n")) {
            Must(edit->begin <= edit->end && edit->end <= text.size(), "the version goes into the text");
            const std::string stated = std::string(text.substr(0, edit->begin)) + edit->text + std::string(text.substr(edit->end));
            Must(mdp::ReadDocumentType(stated).version > 0, "a stated version can be read");
        }
        break;
    }
    case 8: {
        const markdown::CodeMap map = markdown::MapCode(text);
        std::size_t last = 0;
        for (const auto& range : map.code) {
            Must(range.begin <= range.end && range.end <= text.size() && range.begin >= last, "code lies in the text, in order");
            last = range.begin;
        }
        break;
    }
    default: {
        mdp_document* document = mdp_open(text.data(), text.size());
        if (!document) break;
        std::size_t length = 0;
        const char* html = mdp_html(document, "https://example.com/a/", nullptr, 0, &length);
        Safe({html, length});
        html = mdp_html(document, nullptr, "files/", MDP_WEB_PICTURES, &length);
        Safe({html, length});
        mdp_unsafe_html(document, &length);
        mdp_markdown(document, "files", &length);
        for (int i = 0; i < mdp_asset_count(document); ++i) mdp_asset_bytes(document, i, &length);
        for (int i = 0; i < mdp_note_count(document); ++i) mdp_note(document, i);
        mdp_close(document);
    }
    }
    return 0;
}
