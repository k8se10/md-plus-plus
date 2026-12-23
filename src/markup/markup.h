// SPDX-License-Identifier: MIT
// Reads other markup languages into a document tree and writes that as MDP. Part of
// the MDP core, because a document can hold blocks in these languages.
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "document_tree.h"

namespace mdpp::convert {

// Collects the things a writer had to simplify.
class Report {
public:
    void Add(const std::string& what); // Once each.
    std::vector<std::string> Take() { return std::move(items_); }

private:
    std::vector<std::string> items_;
};

// BBCode's sizes 1 to 7 in pixels: the old HTML sizes, and what most forums, Nexus
// Mods too, understand.
inline constexpr int kForumSizes[] = {10, 13, 16, 18, 24, 32, 48};

// Input is untrusted UTF-8 and always gives a result.
Node ReadBBCode(std::string_view source);
Node ReadTextile(std::string_view source);
// What the Textile writer must protect in ordinary words.
bool IsTextileMarkup(std::string_view words);
bool StartsTextileBlock(std::string_view line);
Node ReadMediaWiki(std::string_view source);
Node ReadReStructuredText(std::string_view source);
Node ReadXml(std::string_view source);
inline constexpr std::string_view kXmlDocument = "https://k8se10.github.io/md-plus-plus/ns/document"; // Names our own XML; nothing is loaded from it.
// keepMarkup: the words may hold Markdown, so nothing in them is protected.
std::string WriteMdp(const Node& document, Report& report, bool keepMarkup = false);

// Pairs of BBCode tags in a longer text, where skip is false for both tags.
struct Stretch {
    std::size_t begin = 0, end = 0;
    bool verbatim = false; // Code.
};
std::vector<Stretch> FindBBCode(std::string_view text, const std::function<bool(std::size_t)>& skip);

// Readers give footnotes as <fnref name=N> in the words and <fnote name=N> blocks.
// This turns those without a partner back into words, so that nothing vanishes.
void SettleFootnotes(Node& document);
// So that footnotes of several blocks in one document stay apart.
void RenameFootnotes(Node& node, const std::string& prefix);

// A fenced block in another language, by the first word after its fence:
// "mdp-bbcode", "mdp-textile", "mdp-wiki", "mdp-rst" or "mdp-xml". Null for any other word.
using LanguageReader = Node (*)(std::string_view source);
LanguageReader ReaderFor(std::string_view fence);

} // namespace mdpp::convert
