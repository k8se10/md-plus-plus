#include "light_markup.h"

#include <algorithm>

namespace mdpp::convert {

std::string LineWriter::Write(const Node& document) {
    const std::string text = Blocks(document.children);
    return text.empty() ? text : text + "\n";
}

std::string LineWriter::Paragraph(const std::string& text, const std::string& align) {
    if (!align.empty() && align != "left") report_.Add("text alignment was dropped");
    return text;
}

std::string LineWriter::Blocks(const std::vector<Node>& nodes) {
    std::string out, run;
    const auto add = [&](const std::string& block) {
        if (!Trim(block).empty()) out.append(out.empty() ? "" : "\n\n").append(block);
    };
    const auto flush = [&](const std::string& align) {
        const std::string text(Trim(run));
        run.clear();
        if (!text.empty()) add(Paragraph(text, align));
    };
    for (const Node& node : nodes) {
        const std::string& tag = node.tag;
        if (!IsBlock(tag)) {
            run += Inline(node);
            continue;
        }
        flush({});
        const std::string align = Lower(tag == "center" ? std::string("center") : std::string(node.Attribute("align")));
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') add(Heading(tag[1] - '0', InlineAll(node.children)));
        else if (tag == "hr") add(Rule());
        else if (tag == "pre") {
            std::string language(node.Attribute("lang")), code = PlainText(node);
            for (const Node& child : node.children) {
                if (child.Attribute("class").starts_with("language-")) language = child.Attribute("class").substr(9);
            }
            while (code.ends_with('\n')) code.pop_back();
            add(Code(code, language));
        } else if (tag == "blockquote") add(Quote(node));
        else if (tag == "ul" || tag == "ol") add(List(node));
        else if (tag == "table") {
            const auto rows = Rows(node);
            if (!rows.empty()) add(Table(rows));
        } else if (tag == "details") {
            report_.Add("spoilers are shown openly");
            for (const Node& child : node.children) add(child.Is("summary") ? InlineAll(child.children) : Blocks({child}));
        } else if (tag == "p" || (!align.empty() && std::ranges::none_of(node.children, [](const Node& c) { return IsBlock(c.tag); }))) {
            for (const Node& child : node.children) run += Inline(child);
            flush(align);
        } else {
            if (!align.empty() && align != "left") Paragraph({}, align);
            add(Blocks(node.children));
        }
    }
    flush({});
    return out;
}

std::string LineWriter::InlineAll(const std::vector<Node>& nodes) {
    std::string out;
    for (const Node& node : nodes) out += Inline(node);
    return std::string(Trim(out));
}

std::string LineWriter::Inline(const Node& node) {
    if (node.tag.empty()) {
        std::string text;
        for (const char c : node.text) {
            const bool blank = c == ' ' || c == '\n' || c == '\r' || c == '\t';
            if (!blank) text += c;
            else if (!text.ends_with(' ')) text += ' ';
        }
        return Escape(text);
    }
    if (node.Is("br")) return Break();
    if (node.Is("img")) return Image(std::string(node.Attribute("src")), std::string(node.Attribute("alt")));
    if (node.Is("input")) {
        report_.Add("checkboxes became text");
        const bool checked = std::ranges::any_of(node.attributes, [](const auto& a) { return a.first == "checked"; });
        return checked ? "[x]" : "[ ]"; // A space follows in the text.
    }
    if (node.Is("code")) return Span(node, PlainText(node));
    std::string inner;
    for (const Node& child : node.children) inner += Inline(child);
    const std::string_view core = Trim(inner);
    if (core.empty()) return inner;
    const auto lead = static_cast<std::size_t>(core.data() - inner.data());
    return inner.substr(0, lead) + Span(node, std::string(core)) + inner.substr(lead + core.size());
}

std::vector<LineWriter::Row> LineWriter::Rows(const Node& table) {
    std::vector<Row> rows;
    for (const Node& child : table.children) {
        if (child.Is("tr")) {
            Row row;
            for (const Node& cell : child.children) {
                if (cell.Is("td") || cell.Is("th")) row.push_back(&cell);
            }
            if (!row.empty()) rows.push_back(std::move(row));
        } else if (child.Is("thead") || child.Is("tbody") || child.Is("tfoot")) {
            for (Row& row : Rows(child)) rows.push_back(std::move(row));
        }
    }
    return rows;
}

std::vector<const Node*> LineWriter::Items(const Node& list) {
    std::vector<const Node*> items;
    for (const Node& child : list.children) {
        if (!child.tag.empty()) items.push_back(&child);
    }
    return items;
}

} // namespace mdpp::convert
