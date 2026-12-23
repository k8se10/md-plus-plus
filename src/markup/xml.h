// SPDX-License-Identifier: MIT
// A small XML parser. Input is untrusted: it reads no other file, defines no entities
// and stops at a depth where walking the tree recursively is still safe.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mdpp::convert {

struct XmlNode {
    std::string name; // As written, prefix included. Empty for text, "!" for a comment.
    std::string text;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::vector<XmlNode> children;
    std::size_t begin = 0, end = 0; // Where it stands in the source, tags included.

    bool Is(std::string_view wanted) const { return name == wanted; }
    bool IsElement() const { return !name.empty() && name != "!"; }
    std::string_view Attribute(std::string_view wanted) const;
    const XmlNode* Child(std::string_view wanted) const; // The first one; null if there is none.
};

// The children are the comments around the root, and the root. Nothing if the text is
// not well formed.
std::optional<XmlNode> ParseXml(std::string_view source);
const XmlNode* RootOf(const XmlNode& document);

std::string XmlText(const XmlNode& node); // All text below it.

// For text and for attributes in double quotes. Characters that XML does not allow, and
// broken UTF-8, are replaced.
std::string EscapeXml(std::string_view text);

} // namespace mdpp::convert
