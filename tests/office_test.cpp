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
        std::vector<std::string> lost = SaveInto(file, less, kind.format).simplified;
        std::ranges::sort(lost);
        Equal(kind.name + ": says what goes", Joined(lost), "comments\nspacing, indents and frames of paragraphs\n");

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
    ThereAndBack();
    Xml();
    Zip();
    Speed();
    std::fflush(stdout);
    Hostile();
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
