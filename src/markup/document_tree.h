// SPDX-License-Identifier: MIT
// The tree every format converts through. Element names are HTML's, because HTML
// can express everything the other formats can.
#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace mdpp::convert {

struct Node {
    std::string tag; // Lower case; empty for text.
    std::string text;
    std::vector<std::pair<std::string, std::string>> attributes;
    std::vector<Node> children;

    static Node Text(std::string text) { return {{}, std::move(text), {}, {}}; }
    static Node Element(std::string tag, std::vector<Node> children = {}) { return {std::move(tag), {}, {}, std::move(children)}; }

    bool Is(std::string_view name) const { return tag == name; }
    std::string_view Attribute(std::string_view name) const;
    Node& Set(std::string name, std::string value);
};

// Deeper nesting is flattened, so walking a tree recursively is always safe.
inline constexpr int kMaxDepth = 100;

bool IsBlock(std::string_view tag);
bool IsVoid(std::string_view tag); // No content or end tag, such as br.

// Accepts any input, however broken. Scripts, styles and comments are dropped;
// dropped says if anything that would have been seen or run was among them.
Node ParseHtml(std::string_view html, bool* dropped = nullptr);
std::string WriteHtml(const Node& node);
std::string EscapeHtml(std::string_view text);
std::string DecodeEntities(std::string_view text);

// All text below a node, without markup.
std::string PlainText(const Node& node);

// One property of a style attribute, or empty.
std::string StyleValue(const Node& node, std::string_view property);

// Keeps relative links and harmless schemes; anything else becomes empty.
std::string SafeUrl(std::string_view url);

std::string Lower(std::string_view text);
std::string_view Trim(std::string_view text);
void ReplaceAll(std::string& text, std::string_view from, std::string_view to);
std::vector<std::string> Lines(std::string_view text); // Without line endings.

} // namespace mdpp::convert
