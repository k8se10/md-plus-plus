// SPDX-License-Identifier: MIT
#include "markup.h"

#include <algorithm>
#include <iterator>
#include <set>

namespace mdpp::convert {

void Report::Add(const std::string& what) {
    if (std::ranges::find(items_, what) == items_.end()) items_.push_back(what);
}

namespace {

using Names = std::set<std::string, std::less<>>;

// Footnotes do not work inside raw HTML, which these are written as.
bool IsRaw(const Node& node) {
    if (node.Is("dl")) return true;
    return (node.Is("td") || node.Is("th")) && (!node.Attribute("colspan").empty() || !node.Attribute("rowspan").empty());
}

void Collect(const Node& node, bool raw, Names& used, Names& given) {
    raw = raw || IsRaw(node) || (node.Is("table") && std::ranges::any_of(node.children, [](const Node& row) { return std::ranges::any_of(row.children, IsRaw); }));
    if (node.Is("fnref") && !raw) used.emplace(node.Attribute("name"));
    if (node.Is("fnote")) given.emplace(node.Attribute("name"));
    for (const Node& child : node.children) Collect(child, raw, used, given);
}

void Settle(Node& node, const Names& paired, Names& written) {
    const std::string name(node.Attribute("name"));
    if (node.Is("fnref") && !paired.contains(name)) {
        node = Node::Text("[" + name + "]");
    } else if (node.Is("fnote") && (!paired.contains(name) || !written.insert(name).second)) {
        node.tag = "div";
        std::vector<Node>& into = !node.children.empty() && node.children[0].Is("p") ? node.children[0].children : node.children;
        into.insert(into.begin(), Node::Text("[" + name + "] "));
    }
    for (Node& child : node.children) Settle(child, paired, written);
}

} // namespace

void SettleFootnotes(Node& document) {
    Names used, given, paired, written;
    Collect(document, false, used, given);
    std::ranges::set_intersection(used, given, std::inserter(paired, paired.end()));
    Settle(document, paired, written);
}

void RenameFootnotes(Node& node, const std::string& prefix) {
    if (node.Is("fnref") || node.Is("fnote")) {
        const std::string name = prefix + std::string(node.Attribute("name"));
        node.attributes = {{"name", name}};
    }
    for (Node& child : node.children) RenameFootnotes(child, prefix);
}

LanguageReader ReaderFor(std::string_view fence) {
    if (fence == "mdp-bbcode") return ReadBBCode;
    if (fence == "mdp-textile") return ReadTextile;
    if (fence == "mdp-wiki" || fence == "mdp-mediawiki") return ReadMediaWiki;
    if (fence == "mdp-rst") return ReadReStructuredText;
    if (fence == "mdp-xml") return ReadXml;
    return nullptr;
}

} // namespace mdpp::convert
