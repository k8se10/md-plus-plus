// Shared by the writers of line-based formats (Textile, MediaWiki,
// reStructuredText and plain text): walks the tree and leaves only the format's
// own syntax to each of them.
#pragma once

#include <string>
#include <vector>

#include "formats.h"

namespace mdpp::convert {

class LineWriter {
public:
    explicit LineWriter(Report& report) : report_(report) {}
    virtual ~LineWriter() = default;
    std::string Write(const Node& document);

protected:
    using Row = std::vector<const Node*>;

    std::string Blocks(const std::vector<Node>& nodes);
    std::string Inline(const Node& node); // One inline node, with its markup.
    std::string InlineAll(const std::vector<Node>& nodes); // Trimmed; nested blocks become text.
    static std::vector<Row> Rows(const Node& table);
    static std::vector<const Node*> Items(const Node& list);

    virtual std::string Escape(const std::string& text) = 0;
    virtual std::string Heading(int level, const std::string& text) = 0;
    virtual std::string Code(const std::string& code, const std::string& language) = 0;
    virtual std::string Quote(const Node& node) = 0;
    virtual std::string List(const Node& node) = 0;
    virtual std::string Table(const std::vector<Row>& rows) = 0;
    virtual std::string Span(const Node& node, const std::string& inner) = 0;
    virtual std::string Image(const std::string& source, const std::string& alt) = 0;
    virtual std::string Break() { return "\n"; }
    virtual std::string Rule() { return "----"; }
    virtual std::string Paragraph(const std::string& text, const std::string& align);

    Report& report_;
};

} // namespace mdpp::convert
