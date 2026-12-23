// Writes BBCode, as used by phpBB, vBulletin, XenForo, Nexus Mods and Steam. The
// reader is src/markup/read_bbcode.cpp.
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <map>

#include "formats.h"

namespace mdpp::convert {
namespace {

class Writer {
public:
    explicit Writer(Report& report) : report_(report) {}

    std::string Blocks(const std::vector<Node>& nodes) {
        std::string out, run;
        const auto flush = [&] {
            const std::string_view text = Trim(run);
            if (!text.empty()) out.append(out.empty() ? "" : "\n\n").append(text);
            run.clear();
        };
        for (const Node& node : nodes) {
            if (IsBlock(node.tag)) {
                flush();
                const std::string block = Block(node);
                if (!block.empty()) out += (out.empty() ? "" : "\n\n") + block;
            } else {
                Inline(node, run);
            }
        }
        flush();
        return out;
    }

private:
    std::string Block(const Node& node) {
        const std::string& tag = node.tag;
        if (tag.size() == 2 && tag[0] == 'h' && tag[1] >= '1' && tag[1] <= '6') {
            // Few forums have heading tags; size and bold work everywhere.
            constexpr const char* kSizes[] = {"6", "5", "4", "4", "3", "3"};
            report_.Add("headings became large bold text");
            return std::string("[size=") + kSizes[tag[1] - '1'] + "][b]" + Blocks(node.children) + "[/b][/size]";
        }
        if (tag == "hr") return "[hr]";
        if (tag == "pre") {
            std::string code = PlainText(node);
            while (code.ends_with('\n')) code.pop_back();
            ReportCode(node, report_);
            return "[code]\n" + code + "\n[/code]";
        }
        if (tag == "blockquote") return "[quote]\n" + Blocks(node.children) + "\n[/quote]";
        if (tag == "ul" || tag == "ol") {
            std::string out = tag == "ul" ? "[list]" : "[list=1]";
            for (const Node& item : node.children) {
                if (!item.tag.empty()) out += "\n[*]" + Blocks(item.children);
            }
            return out + "\n[/list]";
        }
        if (tag == "table" || tag == "thead" || tag == "tbody" || tag == "tr") {
            const bool group = tag == "thead" || tag == "tbody";
            std::string out = group ? "" : "[" + tag + "]";
            for (const Node& child : node.children) {
                if (child.Is("td") || child.Is("th")) out += "[" + child.tag + "]" + Blocks(child.children) + "[/" + child.tag + "]";
                else if (IsBlock(child.tag)) out += (tag == "tr" || out.empty() ? "" : "\n") + Block(child);
            }
            return group ? out : out + (tag == "table" ? "\n[/table]" : "[/tr]");
        }
        if (tag == "details") {
            std::string title;
            std::vector<Node> body;
            for (const Node& child : node.children) {
                if (child.Is("summary")) title = Trim(PlainText(child));
                else body.push_back(child);
            }
            return "[spoiler" + (title.empty() || title == "Spoiler" ? "" : "=" + title) + "]" + Blocks(body) + "[/spoiler]";
        }
        const std::string inner = Blocks(node.children);
        const std::string align = Lower(node.Attribute("align"));
        if (!inner.empty() && (align == "center" || align == "right" || align == "justify")) return "[" + align + "]" + inner + "[/" + align + "]";
        return inner;
    }

    void Inline(const Node& node, std::string& out) {
        if (node.tag.empty()) {
            bool space = !out.empty() && (out.back() == ' ' || out.back() == '\n');
            for (const char c : node.text) {
                const bool blank = c == ' ' || c == '\n' || c == '\r' || c == '\t';
                if (!blank || !space) out += blank ? ' ' : c;
                space = blank;
            }
            return;
        }
        if (node.Is("br")) {
            out += '\n';
            return;
        }
        if (node.Is("img")) {
            ReportAddress(node.Attribute("src"), true, report_);
            if (!Trim(node.Attribute("alt")).empty()) report_.Add("descriptions of pictures were left out");
            out += "[img]" + std::string(node.Attribute("src")) + "[/img]";
            return;
        }
        if (node.Is("input")) {
            const bool checked = std::ranges::any_of(node.attributes, [](const auto& a) { return a.first == "checked"; });
            out += checked ? "[x] " : "[ ] ";
            report_.Add("checkboxes became text");
            return;
        }
        std::string inner;
        for (const Node& child : node.children) {
            if (IsBlock(child.tag)) inner += Block(child);
            else Inline(child, inner);
        }
        if (Trim(inner).empty()) {
            out += inner;
            return;
        }
        static const std::map<std::string, std::string, std::less<>> kTags = {
            {"b", "b"}, {"strong", "b"}, {"i", "i"}, {"em", "i"}, {"u", "u"}, {"ins", "u"}, {"s", "s"}, {"del", "s"}, {"sub", "sub"}, {"sup", "sup"}};
        if (const auto found = kTags.find(node.tag); found != kTags.end()) {
            out += "[" + found->second + "]" + inner + "[/" + found->second + "]";
            return;
        }
        if (node.Is("code") || node.Is("kbd")) {
            out += "[font=monospace]" + inner + "[/font]";
            return;
        }
        if (node.Is("a") && !node.Attribute("href").empty()) {
            ReportAddress(node.Attribute("href"), false, report_);
            out += "[url=" + std::string(node.Attribute("href")) + "]" + inner + "[/url]";
            return;
        }
        std::string open, close;
        const auto style = [&](const char* property, const std::string& name, bool number) {
            std::string value = StyleValue(node, property);
            if (value.empty()) return;
            if (number) {
                const double given = std::atof(value.c_str()), pixels = value.ends_with("pt") ? given * 4 / 3 : value.ends_with("em") ? given * 16 : value.ends_with('%') ? given * 0.16 : given;
                const auto nearest = std::ranges::min_element(kForumSizes, {}, [&](int each) { return std::abs(each - pixels); });
                value = std::to_string(nearest - std::begin(kForumSizes) + 1);
                if (*nearest != pixels) report_.Add("text sizes became the nearest of the seven that forums have");
            }
            open += "[" + name + "=" + value + "]";
            close = "[/" + name + "]" + close;
        };
        style("color", "color", false);
        style("font-size", "size", true);
        style("font-family", "font", false);
        style("background-color", "highlight", false);
        out += open + inner + close;
    }

    Report& report_;
};

} // namespace

std::string WriteBBCode(const Node& document, Report& report) {
    const std::string text = Writer(report).Blocks(document.children);
    return text.empty() ? text : text + "\n";
}

} // namespace mdpp::convert
