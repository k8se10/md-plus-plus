// SPDX-License-Identifier: MIT
// Turns an .mdp document into ordinary Markdown plus separate asset files.
// Pure: no file system, no UI. Format: docs/MDP_FORMAT.md.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "../mdp/data_block.h"

namespace mdpp::convert {

enum class StyleMode {
    Drop,   // Ordinary Markdown: styling is removed and reported.
    AsHtml, // For our own renderers: styling becomes validated inline CSS.
};

struct MdpOptions {
    std::string assetFolder; // Folder name used in links, not percent-encoded.
    StyleMode styles = StyleMode::Drop;
};

struct MdpResult {
    std::string markdown;
    std::vector<mdp::Attachment> assets; // Paths are relative to assetFolder.
    std::vector<std::string> simplified; // What Markdown could not express.
    std::vector<std::string> warnings;   // Problems found in the source.
};

// `source` must be UTF-8. Line endings and a byte order mark are preserved.
MdpResult ConvertMdp(std::string_view source, const MdpOptions& options);

} // namespace mdpp::convert
