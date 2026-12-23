// SPDX-License-Identifier: MIT
// C interface to the MDP core for docs/mdp-renderer.js. One document at a time.
#include <emscripten/emscripten.h>

#include <string>

#include "../convert/mdp_to_markdown.h"
#include "../markdown/gfm.h"
#include "../mdp/document_type.h"

namespace {
mdpp::convert::MdpResult result;
std::string html;
std::string notes;
mdpp::mdp::DocumentType type;
} // namespace

extern "C" {

// styled: 1 renders HTML with styling, 0 converts to ordinary Markdown.
EMSCRIPTEN_KEEPALIVE void mdp_open(const char* text, int length, int styled) {
    using namespace mdpp;
    type = mdp::ReadDocumentType({text, static_cast<std::size_t>(length)});
    result = convert::ConvertMdp({text, static_cast<std::size_t>(length)},
                                 {styled ? "mdp-asset" : "document.assets",
                                  styled ? convert::StyleMode::AsHtml : convert::StyleMode::Drop});
    html = styled ? markdown::RenderUnsafeHtml(result.markdown) : std::string{};
    notes.clear();
    for (const auto& note : result.simplified) notes += "S" + note + "\n";
    for (const auto& warning : result.warnings) notes += "W" + warning + "\n";
}

EMSCRIPTEN_KEEPALIVE const char* mdp_html() { return html.data(); }
EMSCRIPTEN_KEEPALIVE int mdp_html_size() { return static_cast<int>(html.size()); }
EMSCRIPTEN_KEEPALIVE const char* mdp_markdown() { return result.markdown.data(); }
EMSCRIPTEN_KEEPALIVE int mdp_markdown_size() { return static_cast<int>(result.markdown.size()); }
EMSCRIPTEN_KEEPALIVE const char* mdp_notes() { return notes.data(); }
EMSCRIPTEN_KEEPALIVE int mdp_notes_size() { return static_cast<int>(notes.size()); }
EMSCRIPTEN_KEEPALIVE const char* mdp_type() { return type.type.c_str(); }
EMSCRIPTEN_KEEPALIVE int mdp_type_size() { return static_cast<int>(type.type.size()); }
EMSCRIPTEN_KEEPALIVE const char* mdp_language() { return type.language.c_str(); }
EMSCRIPTEN_KEEPALIVE int mdp_language_size() { return static_cast<int>(type.language.size()); }
EMSCRIPTEN_KEEPALIVE int mdp_version() { return type.version; }
EMSCRIPTEN_KEEPALIVE int mdp_asset_count() { return static_cast<int>(result.assets.size()); }
EMSCRIPTEN_KEEPALIVE const char* mdp_asset_path(int i) { return result.assets[i].path.data(); }
EMSCRIPTEN_KEEPALIVE int mdp_asset_path_size(int i) { return static_cast<int>(result.assets[i].path.size()); }
EMSCRIPTEN_KEEPALIVE const char* mdp_asset_bytes(int i) { return result.assets[i].bytes.data(); }
EMSCRIPTEN_KEEPALIVE int mdp_asset_bytes_size(int i) { return static_cast<int>(result.assets[i].bytes.size()); }

} // extern "C"
