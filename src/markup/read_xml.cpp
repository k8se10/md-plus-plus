// SPDX-License-Identifier: MIT
// Shows XML for reading: records of one kind as a table, everything else as a list of
// names and values, and comments as text. A document that MD++ wrote as XML comes
// back as it was.
#include <algorithm>
#include <map>

#include "markup.h"
#include "xml.h"

namespace mdpp::convert {
namespace {

constexpr std::size_t kMostColumns = 12; // A wider table is harder to read than a list.

Node Strong(std::string_view words) { return Node::Element("strong", {Node::Text(std::string(words))}); }

// "text-body" and "textBody" stay as they are: the names are what a reader looks for.
bool IsDeclaration(std::string_view name) { return name == "xmlns" || name.starts_with("xmlns:") || name.starts_with("xsi:"); }

bool HasElements(const XmlNode& node) { return std::ranges::any_of(node.children, &XmlNode::IsElement); }
bool HasWords(const XmlNode& node) {
    return std::ranges::any_of(node.children, [](const XmlNode& child) { return child.name.empty() && !Trim(child.text).empty(); });
}
bool HasAttributes(const XmlNode& node) { return std::ranges::any_of(node.attributes, [](const auto& each) { return !IsDeclaration(each.first); }); }

void AddWords(std::vector<Node>& into, std::string_view words) {
    bool first = true;
    for (const std::string& line : Lines(Trim(words))) {
        if (!first) into.push_back(Node::Element("br"));
        into.push_back(Node::Text(std::string(Trim(line))));
        first = false;
    }
}

// Fields of a record that fits in one row, in order. Empty if it does not.
std::vector<std::pair<std::string, std::string>> Fields(const XmlNode& record) {
    std::vector<std::pair<std::string, std::string>> fields;
    const auto add = [&](const std::string& name, std::string value) {
        const bool fresh = std::ranges::find(fields, name, &std::pair<std::string, std::string>::first) == fields.end();
        if (fresh) fields.emplace_back(name, std::move(value));
        return fresh;
    };
    for (const auto& [name, value] : record.attributes) {
        if (!IsDeclaration(name) && !add(name, value)) return {};
    }
    if (HasElements(record)) {
        if (HasWords(record)) return {};
        for (const XmlNode& child : record.children) {
            if (child.Is("!")) return {};
            if (child.IsElement() && (HasElements(child) || HasAttributes(child) || !add(child.name, std::string(Trim(XmlText(child)))))) return {};
        }
    } else if (HasWords(record) && !add(record.name, std::string(Trim(XmlText(record))))) {
        return {};
    }
    return fields;
}

class Reader {
public:
    void Comment(const XmlNode& node, std::vector<Node>& into) const {
        if (Trim(node.text).empty()) return;
        Node words = Node::Element("em");
        AddWords(words.children, node.text);
        into.push_back(Node::Element("p", {std::move(words)}));
    }

    // The name, its attributes and, if it is short, its value.
    std::vector<Node> Heading(const XmlNode& node) const {
        std::vector<Node> line{Strong(node.name)};
        bool any = false;
        for (const auto& [name, value] : node.attributes) {
            if (IsDeclaration(name)) continue;
            line.push_back(Node::Text(any ? ", " : " ("));
            line.push_back(Node::Element("em", {Node::Text(name)}));
            line.push_back(Node::Text(" " + value));
            any = true;
        }
        if (any) line.push_back(Node::Text(")"));
        if (!HasElements(node) && HasWords(node)) {
            line.push_back(Node::Text(": "));
            AddWords(line, XmlText(node));
        }
        return line;
    }

    void Content(const XmlNode& node, std::vector<Node>& into) const {
        const auto& all = node.children;
        if (HasWords(node)) { // Text with elements in it, as in a page.
            if (!HasElements(node)) return;
            Node paragraph = Node::Element("p");
            for (const XmlNode& child : all) {
                if (child.name.empty()) paragraph.children.push_back(Node::Text(child.text));
                else if (child.IsElement()) paragraph.children.push_back(Node::Element("em", {Node::Text(XmlText(child))}));
            }
            into.push_back(std::move(paragraph));
            return;
        }
        for (std::size_t i = 0; i < all.size();) {
            if (all[i].Is("!")) Comment(all[i], into);
            if (!all[i].IsElement()) {
                ++i;
                continue;
            }
            std::vector<const XmlNode*> same;
            std::size_t end = i;
            for (; end < all.size() && (all[end].name.empty() || all[end].Is(all[i].name)); ++end) {
                if (all[end].IsElement()) same.push_back(&all[end]);
            }
            if (same.size() > 1 && Table(same, into)) {
                i = end;
                continue;
            }
            if (into.empty() || !into.back().Is("ul")) into.push_back(Node::Element("ul"));
            Node item = Node::Element("li");
            item.children.push_back(Node::Element("p", Heading(all[i])));
            Content(all[i], item.children);
            into.back().children.push_back(std::move(item));
            ++i;
        }
    }

private:
    static bool Table(const std::vector<const XmlNode*>& records, std::vector<Node>& into) {
        std::vector<std::string> columns;
        std::vector<std::vector<std::pair<std::string, std::string>>> rows;
        for (const XmlNode* record : records) {
            rows.push_back(Fields(*record));
            if (rows.back().empty()) return false;
            for (const auto& [name, value] : rows.back()) {
                if (std::ranges::find(columns, name) == columns.end()) columns.push_back(name);
            }
            if (columns.size() > kMostColumns) return false;
        }
        if (columns.size() == 1 && columns[0] == records[0]->name) return false; // One value each: a list says it better.
        into.push_back(Node::Element("p", {Strong(records[0]->name)}));
        Node table = Node::Element("table"), head = Node::Element("tr");
        for (const std::string& name : columns) head.children.push_back(Node::Element("th", {Node::Text(name)}));
        table.children.push_back(std::move(head));
        for (const auto& row : rows) {
            Node line = Node::Element("tr");
            for (const std::string& name : columns) {
                Node cell = Node::Element("td");
                const auto found = std::ranges::find(row, name, &std::pair<std::string, std::string>::first);
                if (found != row.end()) AddWords(cell.children, found->second);
                line.children.push_back(std::move(cell));
            }
            table.children.push_back(std::move(line));
        }
        into.push_back(std::move(table));
        return true;
    }
};

} // namespace

Node ReadXml(std::string_view source) {
    const auto document = ParseXml(source);
    if (!document) { // Nothing is guessed about broken XML; it can still be read as it is.
        Node code = Node::Element("pre", {Node::Text(std::string(source))});
        code.Set("lang", "xml");
        return Node::Element("body", {std::move(code)});
    }
    const XmlNode* root = RootOf(*document);
    if ((root->Is("document") && root->Attribute("xmlns") == kXmlDocument) || root->Is("html")) {
        Node page = ParseHtml(source);
        const auto own = std::ranges::find(page.children, "document", &Node::tag);
        if (own == page.children.end()) return page;
        Node content = std::move(*own);
        content.tag = "body";
        content.attributes.clear();
        return content;
    }
    Node body = Node::Element("body");
    const Reader reader;
    for (const XmlNode& child : document->children) {
        if (child.Is("!")) {
            reader.Comment(child, body.children);
        } else if (child.IsElement()) {
            body.children.push_back(Node::Element("p", reader.Heading(child)));
            reader.Content(child, body.children);
        }
    }
    return body;
}

} // namespace mdpp::convert
