// SPDX-License-Identifier: MIT
// Writes a document as HTML that is safe inside another page. It is built anew from
// lists of what is allowed, and never from the source's own characters, so a browser
// that reads the source differently than we do cannot be led astray.
// docs/mdp-renderer.js follows the same lists; tests/web_renderer_test.html compares.
#pragma once

#include <functional>
#include <string>
#include <string_view>

#include "../markup/document_tree.h"

namespace mdpp::library {

struct SafeOptions {
    std::string baseUrl;    // Of the document; may be empty.
    bool webPictures = false;
    // The address of a packed file; empty if there is none. picture: it will be shown.
    std::function<std::string(const std::string& path, bool picture)> asset;
};

struct SafeHtml {
    std::string html;
    bool webPictures = false; // There are some, left out or not.
};

inline constexpr std::string_view kAssetFolder = "mdp-asset"; // Links into it are packed files.

SafeHtml WriteSafeHtml(convert::Node document, const SafeOptions& options);

// Whether more than WriteSafeHtml lets through is used.
bool UsesFullHtml(const convert::Node& document);

// As a browser would, for http and https. Without a base, what is relative stays so.
std::string ResolveUrl(std::string_view address, std::string_view base);

} // namespace mdpp::library
