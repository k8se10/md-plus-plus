// Word and OpenOffice files: reading, writing, and changing one without harming the rest.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <random>
#include <string>
#include <vector>

#include "../src/convert/formats.h"
#include "../src/convert/zip.h"
#include "../src/markup/xml.h"

using namespace mdpp::convert;

namespace {
int failures = 0;
void Equal(const std::string& name, const std::string& got, const std::string& want) {
    if (got == want) return;
    ++failures;
    std::printf("FAIL %s\n--- got\n%s\n--- want\n%s\n---\n", name.c_str(), got.c_str(), want.c_str());
}
void True(const std::string& name, bool value) { Equal(name, value ? "yes" : "no", "yes"); }

const char* folder = nullptr;
void Keep(const std::string& name, const std::string& bytes) {
    if (folder) std::ofstream(std::string(folder) + "/" + name, std::ios::binary) << bytes;
}
std::string Load(const std::string& name) {
    std::ifstream file(std::string(MDPP_IMPORTS) + name, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), {}};
}
std::map<std::string, std::string> Parts(const std::string& file) {
    std::map<std::string, std::string> parts;
    for (ZipEntry& each : ReadZip(file).value_or(std::vector<ZipEntry>{})) parts[each.name] = std::move(each.bytes);
    return parts;
}
std::string Joined(const std::vector<std::string>& lines) {
    std::string out;
    for (const std::string& line : lines) out += line + "\n";
    return out;
}
void Change(std::string& text, const std::string& from, const std::string& to) {
    const std::size_t at = text.find(from);
    True("there is '" + from + "'", at != std::string::npos);
    if (at != std::string::npos) text.replace(at, from.size(), to);
}

struct Kind {
    Format format;
    std::string name, text, title, remark; // text: the part that holds it.
};
const std::vector<Kind> kKinds = {{Format::Docx, "docx", "word/document.xml", "Quarterly report</w:t>", "commentReference"}, {Format::Odt, "odt", "content.xml", "Quarterly report</text:p>", "Really?"}};

void Reading() {
    for (const Kind& kind : kKinds) {
        const std::string file = Load("report." + kind.name);
        True(kind.name + " was read", CanRead(file, kind.format));
        const Converted made = ToMdp(file, kind.format);
        Keep("report." + kind.name + ".mdp", made.text);
        std::string want = Load("report." + kind.name + ".mdp");
        std::erase(want, '\r');
        Equal("the whole of report." + kind.name, made.text, want);
        if (folder) std::printf("%s cannot show:\n%s\n", kind.name.c_str(), Joined(made.simplified).c_str());
    }
}

// Letters only: the marks may be put another way.
std::string Letters(const std::string& all) {
    std::string out;
    for (const char c : all.substr(0, all.find("<!--mdp-data"))) {
        if (isalpha(static_cast<unsigned char>(c))) out += c;
    }
    return out;
}

void Saving() {
    for (const Kind& kind : kKinds) {
        const std::string file = Load("report." + kind.name), mdp = ToMdp(file, kind.format).text;
        auto before = Parts(file);
        const Converted same = SaveInto(file, mdp, kind.format);
        Equal(kind.name + ": nothing changed, nothing lost", Joined(same.simplified), "");
        const auto body = [](const std::string& text) { return text.substr(std::min(text.find("body>"), text.size())); };
        Equal(kind.name + ": the text is the same to the byte", body(Parts(same.text)[kind.text]), body(before[kind.text]));
        Equal(kind.name + ": and reads the same", ToMdp(same.text, kind.format).text, mdp);

        std::string edited = mdp;
        Change(edited, "Between the lists.", "Between the **new** lists.\n\nAnd one more [link](https://new.example/).");
        const Converted saved = SaveInto(file, edited, kind.format);
        Keep("edited." + kind.name, saved.text);
        Equal(kind.name + ": one paragraph changed, nothing lost", Joined(saved.simplified), "");
        Equal(kind.name + ": the change is there", ToMdp(saved.text, kind.format).text, edited);
        auto after = Parts(saved.text);
        for (const auto& [name, bytes] : before) {
            const bool may = name == kind.text || name.ends_with(".rels") || name == "[Content_Types].xml" || name.ends_with("styles.xml") || name.ends_with("manifest.xml");
            True(kind.name + " still has " + name, after.contains(name) && (may || after[name] == bytes));
        }
        True(kind.name + ": the comment is as it was", after[kind.text].find(kind.remark) != std::string::npos);
        True(kind.name + ": the title too", after[kind.text].find(kind.title) != std::string::npos);

        std::string less = mdp;
        Change(less, "Remarked", "Remarkable");
        const Converted remarkable = SaveInto(file, less, kind.format);
        Equal(kind.name + ": a changed paragraph keeps its spacing and its comment", Joined(remarkable.simplified), "");
        const std::string part = Parts(remarkable.text)[kind.text];
        True(kind.name + ": they are there", part.find("Remarkable") != std::string::npos && part.find(kind.remark) != std::string::npos && part.find(kind.format == Format::Docx ? "<w:pPr><w:spacing w:before=\"600\"/></w:pPr>" : "<text:p text:style-name=\"P3\"><office:annotation") != std::string::npos);
        std::string field = mdp;
        Change(field, kind.format == Format::Docx ? "Changed in" : "The end", "Another");
        std::vector<std::string> lost = SaveInto(file, field, kind.format).simplified;
        std::ranges::sort(lost);
        Equal(kind.name + ": says what goes", Joined(lost), kind.format == Format::Docx ? "tracked changes\n" : "fields that the program fills in, such as page numbers and tables of contents\ntabs, which became spaces\n");

        // Each block taken away alone.
        std::vector<std::string> blocks;
        const std::string words = mdp.substr(0, mdp.find("<!--mdp-data"));
        for (std::size_t from = 0, at; (at = words.find("\n\n", from)) != std::string::npos; from = at + 2) blocks.push_back(words.substr(from, at - from));
        for (std::size_t i = 1; i < blocks.size(); ++i) {
            if (blocks[i].starts_with("<!--/mdp") || blocks[i].starts_with("<div") || blocks[i].starts_with("</div") || blocks[i - 1].starts_with("<div")) continue; // Half of something.
            if (blocks[i].find("[^1]") != std::string::npos) continue; // A footnote that nothing names does not show.
            std::string shorter = mdp;
            Change(shorter, blocks[i] + "\n\n", "");
            Equal(kind.name + ": without " + blocks[i].substr(0, 30), Letters(ToMdp(SaveInto(file, shorter, kind.format).text, kind.format).text), Letters(shorter));
            Equal(kind.name + ": a new one without " + blocks[i].substr(0, 30), Letters(ToMdp(FromMdp(shorter, kind.format).text, kind.format).text), Letters(shorter));
        }
        const std::string emptied = SaveInto(file, "", kind.format).text;
        Equal(kind.name + ": emptied", ToMdp(emptied, kind.format).text, "");
        True(kind.name + ": and filled again", ToMdp(SaveInto(emptied, "# New\n\nText\n", kind.format).text, kind.format).text.find("# New\n\nText\n") != std::string::npos);
    }
}

std::string Replaced(std::string text, const std::string& from, const std::string& to) {
    Change(text, from, to);
    return text;
}
std::size_t Count(const std::string& in, const std::string& what) {
    std::size_t count = 0;
    for (std::size_t at = 0; (at = in.find(what, at)) != std::string::npos; at += what.size()) ++count;
    return count;
}

// The report with another text in it.
std::string With(const Kind& kind, const std::string& body, const std::string& styles) {
    std::vector<ZipEntry> parts = ReadZip(Load("report." + kind.name)).value();
    const bool word = kind.format == Format::Docx;
    for (ZipEntry& each : parts) {
        std::string& text = each.bytes;
        if (each.name == kind.text) {
            const std::string open = word ? "<w:body>" : "<office:text>";
            const std::size_t begin = text.find(open) + open.size(), end = text.rfind(word ? "<w:sectPr" : "</office:text>");
            text.replace(begin, end - begin, body);
            if (!word) text.insert(text.find("</office:automatic-styles>"), styles);
        }
        if (word && each.name == "word/styles.xml") text.insert(text.find("</w:styles>"), styles);
    }
    return WriteZip(parts);
}

// A changed block takes over all that is not shown of the old one, and the rest stays to the byte.
void Carrying() {
    for (const Kind& kind : kKinds) {
        const bool word = kind.format == Format::Docx;
        const auto p = [&](const std::string& words, const std::string& shape) {
            return word ? "<w:p w:rsidR=\"00AB\">" + (shape.empty() ? "" : "<w:pPr>" + shape + "</w:pPr>") + "<w:r><w:t>" + words + "</w:t></w:r></w:p>" : "<text:p text:style-name=\"" + shape + "\">" + words + "</text:p>";
        };
        const std::string spaced = word ? "<w:spacing w:before=\"40\" w:after=\"77\"/><w:ind w:left=\"333\"/><w:outlineLvl w:val=\"9\"/>" : "C1", paged = word ? "<w:pageBreakBefore/><w:spacing w:after=\"99\"/>" : "C2", tight = word ? "<w:spacing w:after=\"11\"/>" : "C3";
        const std::string mark = word ? "<w:bookmarkStart w:id=\"5\" w:name=\"here\"/>" : "<text:bookmark-start text:name=\"here\"/>", unmark = word ? "<w:bookmarkEnd w:id=\"5\"/>" : "<text:bookmark-end text:name=\"here\"/>";
        const auto item = [&](const std::string& words, int after) {
            return word ? p(words, "<w:pStyle w:val=\"Listenabsatz\"/><w:numPr><w:ilvl w:val=\"0\"/><w:numId w:val=\"2\"/></w:numPr><w:spacing w:after=\"" + std::to_string(after) + "\"/>") : "<text:list-item>" + p(words, after > 50 ? "C1" : "C3") + "</text:list-item>";
        };
        const auto cell = [&](const std::string& words, const std::string& fill) {
            return word ? "<w:tc><w:tcPr><w:tcW w:w=\"1234\" w:type=\"dxa\"/><w:tcBorders><w:top w:val=\"double\" w:sz=\"9\" w:color=\"FF0000\"/></w:tcBorders><w:shd w:val=\"clear\" w:color=\"auto\" w:fill=\"" + fill + "\"/><w:vAlign w:val=\"center\"/></w:tcPr>" + p(words, tight) + "</w:tc>"
                        : "<table:table-cell table:style-name=\"C" + fill + "\" office:value-type=\"string\">" + p(words, tight) + "</table:table-cell>";
        };
        const auto row = [&](const std::string& cells) { return word ? "<w:tr><w:trPr><w:trHeight w:val=\"555\"/></w:trPr>" + cells + "</w:tr>" : "<table:table-row table:style-name=\"R1\">" + cells + "</table:table-row>"; };
        const std::string head = row(cell("Name", "2E4057") + cell("Sum", "2E4057"));
        const std::string rows = row(cell("Tea", "FFFFFF") + cell("one", "FFFFFF")) + row(cell("Milk", "E8F5E9") + cell("two", "E8F5E9")) + row(cell("Salt", "FFFFFF") + cell("three", "FFFFFF"));
        const std::string table = word ? "<w:tbl><w:tblPr><w:tblStyle w:val=\"Tabellenraster\"/><w:tblW w:w=\"2468\" w:type=\"dxa\"/><w:tblLook w:val=\"0020\" w:firstRow=\"1\"/></w:tblPr><w:tblGrid><w:gridCol w:w=\"1234\"/><w:gridCol w:w=\"1234\"/></w:tblGrid>" + head + rows + "</w:tbl>"
                                       : "<table:table table:name=\"Prices\" table:style-name=\"T9\"><table:table-column table:style-name=\"W1\" table:number-columns-repeated=\"2\"/><table:table-header-rows>" + head + "</table:table-header-rows>" + rows + "</table:table>";
        const std::string list = (word ? "" : "<text:list xml:id=\"l7\" text:style-name=\"L2\">") + item("first item", 60) + item("second item", 30) + item("third item", 60) + (word ? "" : "</text:list>");
        std::string styles = word ? "<w:style w:type=\"paragraph\" w:styleId=\"Loud\"><w:name w:val=\"Loud\"/><w:basedOn w:val=\"Standard\"/><w:rPr><w:b/></w:rPr></w:style>" : "";
        if (!word) {
            const auto shape = [](const char* name, const char* what) { return std::string("<style:style style:name=\"") + name + "\" style:family=\"paragraph\" style:parent-style-name=\"Text_20_body\"><style:paragraph-properties " + what + "/></style:style>"; };
            styles = shape("C1", "fo:margin-left=\"1cm\"") + shape("C2", "fo:break-before=\"page\"") + shape("C3", "fo:margin-top=\"2cm\"") + "<style:style style:name=\"Loud\" style:family=\"paragraph\" style:parent-style-name=\"Text_20_body\"><style:text-properties fo:font-weight=\"bold\"/></style:style>";
            for (const char* fill : {"2E4057", "FFFFFF", "E8F5E9"}) styles += std::string("<style:style style:name=\"C") + fill + "\" style:family=\"table-cell\"><style:table-cell-properties fo:border=\"2pt solid #ff0000\" fo:background-color=\"#" + fill + "\"/></style:style>";
        }
        const std::string first = p("Alpha beta gamma.", spaced), marked = Replaced(Replaced(first, word ? "<w:r>" : "Alpha", mark + (word ? "<w:r>" : "Alpha")), word ? "</w:p>" : "</text:p>", unmark + (word ? "</w:p>" : "</text:p>"));
        const std::string body = marked + p("Second one here.", paged) + table + p("After the table.", tight) + list + p("Loud words.", word ? "<w:pStyle w:val=\"Loud\"/>" : "Loud") + p("The last.", tight);
        const std::string file = With(kind, body, styles), mdp = ToMdp(file, kind.format).text;
        const auto bodyOf = [&](const std::string& saved) {
            const std::string text = Parts(saved)[kind.text], open = word ? "<w:body>" : "<office:text>";
            const std::size_t begin = text.find(open) + open.size();
            return text.substr(begin, text.rfind(word ? "<w:sectPr" : "</office:text>") - begin);
        };
        // Saves one change. Then body must be the text of the file, if given; nothing may be lost unless said.
        const auto save = [&](const std::string& name, const std::string& edited, const std::string& want, const std::string& lost = {}) {
            const Converted saved = SaveInto(file, edited, kind.format);
            std::vector<std::string> said = saved.simplified;
            std::ranges::sort(said);
            Equal(kind.name + ", " + name + ": what is lost", Joined(said), lost);
            Equal(kind.name + ", " + name + ": reads right", ToMdp(saved.text, kind.format).text, edited);
            const std::string got = bodyOf(saved.text);
            if (!want.empty()) Equal(kind.name + ", " + name, got, want);
            for (const auto& [part, bytes] : Parts(saved.text)) {
                if (part.ends_with(".xml")) True(kind.name + ", " + name + ": " + part + " is well formed", ParseXml(bytes).has_value());
            }
            std::string file_ = name;
            std::ranges::replace(file_, ' ', '-');
            Keep("carry-" + file_ + "." + kind.name, saved.text);
            return got;
        };
        // Words written here are said to keep their spaces.
        const auto t = [&](const std::string& words) { return word ? "<w:t xml:space=\"preserve\">" + words + "</w:t>" : words; };
        const auto was = [&](const std::string& words) { return word ? "<w:t>" + words + "</w:t>" : words; };
        const auto plainCell = [&](const std::string& text) { return word ? text : Replaced(text, " office:value-type=\"string\"", ""); };

        save("nothing", mdp, body);
        save("paragraph", Replaced(mdp, "Alpha beta", "Alpha delta"), Replaced(body, was("Alpha beta gamma."), t("Alpha delta gamma.")));
        const std::string centred = save("centred", Replaced(mdp, "Alpha beta gamma.", "<div align=\"center\">\n\nAlpha beta gamma.\n\n</div>"), "", word ? "" : "spacing, indents and frames of paragraphs\n");
        if (word) True("docx: centred in the right place", centred.find("<w:ind w:left=\"333\"/><w:jc w:val=\"center\"/><w:outlineLvl w:val=\"9\"/></w:pPr>" + mark) != std::string::npos);
        const std::string added = save("new paragraph", Replaced(mdp, "Alpha beta gamma.\n", "Alpha beta gamma.\n\nQuite new.\n"), "");
        True(kind.name + ": a new paragraph looks like the one before", Count(added, word ? "<w:ind w:left=\"333\"/>" : "\"C1\"") == Count(body, word ? "<w:ind w:left=\"333\"/>" : "\"C1\"") + 1 && Count(added, mark) == 1 && added.starts_with(marked));
        const std::string next = save("new after a new page", Replaced(mdp, "Second one here.\n", "Second one here.\n\nQuite new.\n"), "");
        Equal(kind.name + ": but begins no page", std::to_string(Count(next, word ? "<w:pageBreakBefore/>" : "\"C2\"")), "1");
        save("both", Replaced(mdp, "Alpha beta gamma.\n\nSecond one here.", "Alpha gamma.\n\nSecond one there."), Replaced(Replaced(body, was("Alpha beta gamma."), t("Alpha gamma.")), was("Second one here."), t("Second one there.")));
        save("taken out", Replaced(mdp, "Alpha beta gamma.\n\n", ""), Replaced(body, marked, ""));
        save("cell", Replaced(mdp, ">two", ">twenty"), Replaced(body, cell("two", "E8F5E9"), plainCell(Replaced(cell("two", "E8F5E9"), was("two"), t("twenty")))));
        const std::string line = mdp.substr(mdp.find("| <!--mdp background=#e8f5e9-->Milk"), mdp.find("| Salt") - mdp.find("| <!--mdp background=#e8f5e9-->Milk"));
        save("row taken out", Replaced(mdp, line, ""), Replaced(body, row(cell("Milk", "E8F5E9") + cell("two", "E8F5E9")), ""));
        const std::string twice = save("new row", Replaced(mdp, line, line + "| Honey | ten |\n"), "");
        Equal(kind.name + ": the new row looks like the others", std::to_string(Count(twice, word ? "<w:trHeight" : "\"R1\"")), "5");
        True(kind.name + ": the old rows stay", twice.find(head) != std::string::npos && twice.find(row(cell("Salt", "FFFFFF") + cell("three", "FFFFFF"))) != std::string::npos);
        save("row at the end", Replaced(mdp, "| Salt | three |\n", "| Salt | three |\n| Honey | ten |\n"), "");
        save("other colour", Replaced(mdp, "<!--mdp background=#e8f5e9-->two", "<!--mdp background=#ff00ff-->two"), "", word ? "" : "borders and widths of tables\n");
        // Another number of columns is another table.
        const std::size_t from = mdp.find("| <!--mdp"), to = mdp.find("After the table.");
        std::string wide;
        for (std::size_t at = from; at < to;) {
            const std::size_t end = mdp.find('\n', at);
            const std::string each = mdp.substr(at, end - at);
            wide += each.empty() ? "\n" : each + (each.starts_with("| ---") ? " --- |\n" : " x |\n");
            at = end + 1;
        }
        save("new column", mdp.substr(0, from) + wide + mdp.substr(to), "", "borders and widths of tables\n" + std::string("spacing, indents and frames of paragraphs\n"));
        const auto plainList = [&](const std::string& text) { return text; };
        save("item", Replaced(mdp, "second item", "second thing"), plainList(Replaced(body, was("second item"), t("second thing"))));
        const std::string more = save("new item", Replaced(mdp, "2. second item\n3. third item", "2. second item\n3. between\n4. third item"), "");
        if (word) True("docx: the numbers go on", Count(more, "<w:numId w:val=\"2\"/>") == 4 && Count(more, "<w:numId ") == 4 && more.find(item("third item", 60)) != std::string::npos);
        else True("odt: the numbers go on", Count(more, "text:style-name=\"L2\"") == 1 && more.find("<text:list xml:id=\"l7\"") != std::string::npos);
        save("item taken out", Replaced(mdp, "2. second item\n3. third", "2. third"), Replaced(body, item("second item", 30), ""));
        // What the old shape says may be wrong now.
        save("no longer bold", Replaced(mdp, "<strong>Loud words.</strong>", "Loud words."), "", word ? "the names of paragraph styles\n" : "");
        save("still bold", Replaced(mdp, "Loud words.", "Loud new words."), "");
        save("now a heading", Replaced(mdp, "The last.", "## The last."), "", "spacing, indents and frames of paragraphs\n");
    }
}

// Changes far apart in a long document leave all between them alone.
void FarApart() {
    for (const Kind& kind : kKinds) {
        std::string body, mdp;
        constexpr int kMany = 6000;
        for (int i = 0; i < kMany; ++i) {
            const std::string words = i % 3 ? "Paragraph " + std::to_string(i) : "Again";
            body += kind.format == Format::Docx ? "<w:p><w:pPr><w:spacing w:after=\"" + std::to_string(i) + "\"/></w:pPr><w:r><w:t>" + words + "</w:t></w:r></w:p>" : "<text:p text:style-name=\"P3\" xml:id=\"i" + std::to_string(i) + "\">" + words + "</text:p>";
        }
        const std::string file = With(kind, body, "");
        mdp = ToMdp(file, kind.format).text;
        Change(mdp, "Paragraph 5\n", "Paragraph five\n");
        Change(mdp, "Paragraph 3001\n\n", "");
        Change(mdp, "Paragraph 5996\n", "Paragraph the third to last\n\nNew\n");
        const Converted saved = SaveInto(file, mdp, kind.format);
        Equal(kind.name + ", far apart: nothing lost", Joined(saved.simplified), "");
        True(kind.name + ", far apart: reads right", ToMdp(saved.text, kind.format).text == mdp);
        const std::string text = Parts(saved.text)[kind.text];
        std::size_t there = 0;
        for (int i = 0; i < kMany; ++i) there += text.find(kind.format == Format::Docx ? "<w:spacing w:after=\"" + std::to_string(i) + "\"/>" : "xml:id=\"i" + std::to_string(i) + "\"") != std::string::npos;
        Equal(kind.name + ", far apart: all but one are there", std::to_string(there), std::to_string(kMany - 1));
    }
}

// Any change at all must read as it was meant.
void AnyChange() {
    std::mt19937 random(11);
    for (const Kind& kind : kKinds) {
        const std::string file = Load("report." + kind.name), mdp = ToMdp(file, kind.format).text;
        const std::size_t data = mdp.find("<!--mdp-data");
        std::vector<std::string> words;
        for (std::size_t at = 0; at < data;) {
            const std::size_t end = std::min(mdp.find("\n\n", at), data);
            words.push_back(mdp.substr(at, end - at));
            at = end + 2;
        }
        for (int i = 0; i < 400; ++i) {
            std::vector<std::string> blocks = words;
            for (int change = static_cast<int>(random() % 3); change >= 0; --change) {
                const std::size_t at = 1 + random() % (blocks.size() - 2);
                std::string& one = blocks[at];
                if (one.starts_with("<!--") || one.starts_with("<div") || one.starts_with("</div") || one.starts_with("[^") || one.find("[^") != std::string::npos) continue;
                switch (random() % 5) {
                case 0: blocks.erase(blocks.begin() + static_cast<std::ptrdiff_t>(at)); break;
                case 1: blocks.insert(blocks.begin() + static_cast<std::ptrdiff_t>(at), "New words " + std::to_string(i)); break;
                case 2: blocks.insert(blocks.begin() + static_cast<std::ptrdiff_t>(at), std::string(one)); break;
                case 3: { // Another word somewhere.
                    const std::size_t letter = one.find_first_of("abcdefgh", random() % one.size());
                    if (letter == std::string::npos || one[0] == '<') break;
                    const std::size_t open = one.rfind('<', letter), close = one.rfind('>', letter); // Not in the name of a tag.
                    if (open == std::string::npos || (close != std::string::npos && close > open)) one.insert(letter, "zz");
                    break;
                }
                default: { // A line twice, or gone: an item, or a row.
                    const std::size_t line = one.rfind('\n');
                    if (line == std::string::npos || one[0] == '<' || one[0] == '`') break;
                    if (random() % 2) one += one.substr(line);
                    else if (one.find("---") == std::string::npos || line > one.find("---") + 5) one.erase(line);
                }
                }
            }
            std::string edited;
            for (const std::string& each : blocks) edited += each + "\n\n";
            edited += mdp.substr(data);
            const Converted saved = SaveInto(file, edited, kind.format);
            const auto said = [](std::string text) { // One <div> around two paragraphs, or one around each, is the same.
                for (const std::string mark : {"<div align=\"center\">", "</div>"}) {
                    for (std::size_t at = 0; (at = text.find(mark, at)) != std::string::npos;) text.erase(at, mark.size());
                }
                return Letters(text);
            };
            const std::string got = said(ToMdp(saved.text, kind.format).text), want = said(edited);
            if (got != want) {
                Equal(kind.name + ": change " + std::to_string(i) + "\n" + edited.substr(0, edited.find("<!--mdp-data")), got, want);
                break;
            }
            for (const auto& [name, bytes] : Parts(saved.text)) {
                if (name.ends_with(".xml") && !ParseXml(bytes)) True(kind.name + ": change " + std::to_string(i) + " leaves " + name + " well formed", false);
            }
            if (i < 25) Keep("change-" + std::to_string(i) + "." + kind.name, saved.text);
        }
    }
}

// What is written as a new file comes back.
void ThereAndBack() {
    const std::string document =
        "# Title\n\nSome **bold**, *italic*, <ins>under</ins>, ~~gone~~, `code` and H<sub>2</sub>O with a [link](https://a.b/c?d=1&e=2).\\\nNext line.\n\n"
        "<!--mdp color=#ff0000 size=24 font=Georgia-->styled<!--/mdp--> and <!--mdp background=#ffff00-->marked<!--/mdp--> \xE6\x97\xA5\xF0\x9F\x98\x80\n\n"
        "- one\n- two\n  1. deep\n  2. deeper\n- three\n\n<!-- -->\n\n5. five\n6. six\n\n<!-- -->\n\n- [ ] open\n- [x] done\n\n> Quoted\n\n```\nx = 1\n\n  y = 2\n```\n\n---\n\n"
        "| a | b |\n| --- | ---: |\n| 1 \\| 2 | **3** |\n\nNoted[^1] twice[^2].\n\n<div align=\"center\">\n\nMiddle\n\n</div>\n\n### Last\n\n[^1]: The *first*.\n\n[^2]: The second.\n";
    for (const Kind& kind : kKinds) {
        const Converted made = FromMdp(document, kind.format);
        Keep("new." + kind.name, made.text);
        Equal(kind.name + ": nothing to report", Joined(made.simplified), "");
        const std::string back = ToMdp(made.text, kind.format).text;
        Equal(kind.name + " there and back", back, document);
        Equal(kind.name + " again", ToMdp(SaveInto(made.text, back, kind.format).text, kind.format).text, back);
        for (const auto& [name, bytes] : Parts(made.text)) {
            if (name.ends_with(".xml") || name.ends_with(".rels")) True(kind.name + ": " + name + " is well formed", ParseXml(bytes).has_value());
        }
        Keep("copy." + kind.name, FromMdp(ToMdp(Load("report." + kind.name), kind.format).text, kind.format).text);
        const auto trip = [&](const std::string& mdp) { return ToMdp(FromMdp(mdp, kind.format).text, kind.format).text; };
        const std::string font = "<!--mdp font=\"Times New Roman\"-->\n\nA\n\nB\n\n<!--/mdp-->\n", other = "<!--mdp font=Arial-->\n\nA\n\nB\n\n<!--/mdp-->\n";
        Equal(kind.name + ": the font of a document", trip(font), font);
        Equal(kind.name + ": another font", ToMdp(SaveInto(FromMdp(font, kind.format).text, other, kind.format).text, kind.format).text, other);
        const std::string apart = "| a |\n| --- |\n| b |\n\n| c |\n| --- |\n| d |\n\n```\n1\n```\n\n```\n2\n```\n";
        Equal(kind.name + ": tables and code stay apart", trip(apart), apart);
        const std::string merged = "<table><tr><td colspan=\"2\">wide</td><td>x</td></tr><tr><td rowspan=\"2\">tall</td><td>a</td><td>y</td></tr><tr><td>b</td><td>z</td></tr></table>\n";
        Equal(kind.name + ": merged cells", trip(merged), merged);
        const std::string shaded = "| <!--mdp color=#ffffff background=#2e4057-->Name<!--/mdp--> | <!--mdp background=#e8f5e9-->Sum<!--/mdp--> |\n| --- | --- |\n| <!--mdp background=#fff3e0-->a *b*<!--/mdp--> | <!--mdp background=#ffff00-->c<!--/mdp--> d |\n";
        Equal(kind.name + ": colours of cells", trip(shaded), shaded);
        const std::string cells = Parts(FromMdp(shaded, kind.format).text)[kind.text];
        True(kind.name + ": they are the cells' own", cells.find(kind.format == Format::Docx ? "w:fill=\"2e4057\"/></w:tcPr>" : "fo:border=\"0.5pt solid #d0d7de\" fo:background-color=\"#2e4057\"/>") != std::string::npos);
        const std::string mergedColour = "<table><tr><td colspan=\"2\" style=\"background-color:#2e4057\">wide</td></tr><tr><td>a</td><td>b</td></tr></table>\n";
        Equal(kind.name + ": colour of a merged cell", trip(mergedColour), mergedColour);
        // Most text in one soft black is ordinary text. What is new gets that colour too.
        const std::string ink = FromMdp("<!--mdp color=#1a1a1a-->\n\nOne long line\n\nTwo\n\n<!--/mdp-->\n\n<!--mdp color=#2e4057-->Blue<!--/mdp-->\n", kind.format).text;
        const std::string plain = "One long line\n\nTwo\n\n<!--mdp color=#2e4057-->Blue<!--/mdp-->\n";
        Equal(kind.name + ": a usual colour needs no mark", ToMdp(ink, kind.format).text, plain);
        std::string longer = plain;
        Change(longer, "Two\n", "Two\n\nThree\n");
        const std::string added = SaveInto(ink, longer, kind.format).text;
        Equal(kind.name + ": nor afterwards", ToMdp(added, kind.format).text, longer);
        const auto inks = [&](const std::string& file) {
            const std::string part = Parts(file)[kind.text];
            const std::string mark = kind.format == Format::Docx ? "<w:color w:val=\"1a1a1a\"/>" : "<text:span ";
            std::size_t count = 0;
            for (std::size_t at = 0; (at = part.find(mark, at)) != std::string::npos; ++at) ++count;
            return count;
        };
        Equal(kind.name + ": the new line has it", std::to_string(inks(added)), std::to_string(inks(ink) + 1));
        // So has a table its own size, which body text in another does not follow.
        const std::string sizes = FromMdp("<!--mdp size=13-->Body text<!--/mdp-->\n\n| <!--mdp size=12-->Many more words in the cells<!--/mdp--> |\n| --- |\n| <!--mdp size=12-->than below<!--/mdp--> <!--mdp size=24-->big<!--/mdp--> |\n", kind.format).text;
        const std::string even = "Body text\n\n| Many more words in the cells |\n| --- |\n| than below <!--mdp size=24-->big<!--/mdp--> |\n";
        Equal(kind.name + ": usual sizes need no mark", ToMdp(sizes, kind.format).text, even);
        std::string wider = even;
        Change(wider, "than below", "than there are below");
        const std::string grown = SaveInto(sizes, wider, kind.format).text;
        Equal(kind.name + ": nor after a change", ToMdp(grown, kind.format).text, wider);
        if (kind.format == Format::Docx) {
            const std::string part = Parts(grown)[kind.text];
            const std::size_t at = part.rfind("<w:rPr>", part.find("than there are below"));
            True("docx: the cell keeps its size", at != std::string::npos && part.substr(at, part.find("</w:rPr>", at) - at).find("<w:sz w:val=\"18\"/>") != std::string::npos);
        }
        const std::string blue = "<!--mdp color=#0000ff-->All of it<!--/mdp-->\n";
        Equal(kind.name + ": another colour is said", trip(blue), blue);
        True(kind.name + ": a picture that is not there is said", !FromMdp("![Zebra](zebra.png)\n", kind.format).simplified.empty());
    }
}

void Xml() {
    const std::string document = "# T & \\<\n\na **b** [l](https://x.y/?a=1&b=2)\\\nc\n\n- 1\n- 2\n\n| a |  |\n| --- | --- |\n| 1 | 2 |\n\n```py\nx < 1\n\ny\n```\n";
    const std::string xml = FromMdp(document, Format::Xml).text;
    True("xml is well formed: " + xml, ParseXml(xml).has_value());
    Equal("xml there and back", ToMdp(xml, Format::Xml).text, document);
    const std::string shop = ToMdp("<?xml version='1.0'?><shop><tea id='1'><name>Assam</name><price>3</price></tea><tea id='2'><name>Ceylon</name><price>4</price></tea></shop>", Format::Xml).text;
    True("xml records: " + shop, shop.find("| Assam | 3 |") != std::string::npos);
}

void Zip() {
    std::mt19937 random(7);
    int wrong = 0;
    for (int i = 0; i < 300; ++i) {
        std::string bytes;
        const unsigned kinds = 1 + random() % 256, length = random() % 5000;
        while (bytes.size() < length) {
            if (!bytes.empty() && random() % 4 == 0) bytes += bytes.substr(random() % bytes.size(), random() % 300);
            else bytes += static_cast<char>(random() % kinds);
        }
        if (Inflate(Deflate(bytes), bytes.size()) != bytes) ++wrong;
    }
    True("deflate there and back", wrong == 0);
    const std::string large(5'000'000, 'x');
    True("a long run packs well", Deflate(large).size() < 100'000);
    True("a wrong size is refused", !Inflate(Deflate(large), 10).has_value());
}

// Files that are broken on purpose. They may be refused, never crash or hang.
void Hostile() {
    std::mt19937 random(11);
    for (const Kind& kind : kKinds) {
        const std::string file = Load("report." + kind.name);
        for (int i = 0; i < 1500; ++i) {
            std::string broken = file;
            for (unsigned n = 1 + random() % 4; n > 0; --n) broken[random() % broken.size()] = static_cast<char>(random());
            if (random() % 4 == 0) broken.resize(random() % broken.size());
            ToMdp(broken, kind.format);
        }
        // Damage inside the parts, which the checksums would otherwise catch. Whole elements
        // go or move, so that the XML often stays well formed.
        const std::vector<ZipEntry> parts = ReadZip(file).value_or(std::vector<ZipEntry>{});
        const std::string mdp = ToMdp(file, kind.format).text;
        for (int i = 0; i < 1500; ++i) {
            std::vector<ZipEntry> changed = parts;
            std::string& bytes = changed[random() % changed.size()].bytes;
            const std::size_t from = bytes.find('<', random() % bytes.size()), to = bytes.find('<', random() % bytes.size());
            const std::size_t end = from == std::string::npos ? from : bytes.find("/>", from);
            if (to == std::string::npos || end == std::string::npos || end - from > 2000) continue;
            const std::string piece = bytes.substr(from, end + 2 - from);
            if (random() % 2) bytes.erase(from, piece.size());
            else bytes.insert(to, piece);
            const std::string made = WriteZip(changed);
            ToMdp(made, kind.format);
            if (i % 5 == 0) SaveInto(made, mdp + "\nmore\n", kind.format);
        }
        True(kind.name + ": nothing at all", !CanRead("", kind.format) && !CanRead("PK", kind.format) && !CanRead(WriteZip({{"a", "b"}}), kind.format));
        True(kind.name + ": the other kind", !CanRead(Load(kind.format == Format::Docx ? "report.odt" : "report.docx"), kind.format));
    }
}

void Speed() {
    std::string text;
    for (int i = 0; text.size() < 2'000'000; ++i) text += "Paragraph " + std::to_string(i) + " with **bold** words and [a link](https://a.b/" + std::to_string(i) + ") that goes on for a while.\n\n";
    for (const Kind& kind : kKinds) {
        const auto began = std::chrono::steady_clock::now();
        auto lap = [&kind, last = began](const char* what) mutable {
            const auto now = std::chrono::steady_clock::now();
            if (folder) std::printf("%s %s: %lld ms\n", kind.name.c_str(), what, static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(now - last).count()));
            last = now;
        };
        const std::string file = FromMdp(text, kind.format).text;
        lap("write 2 MB");
        std::string mdp = ToMdp(file, kind.format).text;
        lap("read 2 MB");
        Change(mdp, "Paragraph 9000 ", "Paragraph nine thousand ");
        const std::string saved = SaveInto(file, mdp, kind.format).text;
        lap("save a change");
        True(kind.name + ": the change is in the large file", ToMdp(saved, kind.format).text == mdp);
        const auto took = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - began).count();
        if (took > 60) Equal(kind.name + " is slow", std::to_string(took) + " s", "under 60 s");
    }
}
} // namespace

int main(int count, char** arguments) {
    if (count > 1) folder = arguments[1];
    Reading();
    Saving();
    Carrying();
    FarApart();
    AnyChange();
    ThereAndBack();
    Xml();
    Zip();
    Speed();
    std::fflush(stdout);
    Hostile();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
