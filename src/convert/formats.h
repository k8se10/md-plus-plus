// Conversion between MDP and the other markup formats. MDP is the hub: a format
// is read into a document tree and written as MDP, or the other way round.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "../markup/markup.h"

namespace mdpp::convert {

enum class Format { Html, BBCode, Textile, MediaWiki, ReStructuredText, PlainText, Rtf, Docx, Odt, Xml };

// Word and OpenOffice documents are zip files, not text.
inline bool IsPacked(Format format) { return format == Format::Docx || format == Format::Odt; }

struct Converted {
    std::string text;
    std::vector<std::string> simplified; // What the target could not express; no repeats.
};

// Input is untrusted UTF-8 (RTF is ASCII, packed formats are bytes) and always produces a
// result, which is empty only for a packed file that CanRead refuses.
Converted ToMdp(std::string_view source, Format from);
Converted FromMdp(std::string_view mdp, Format to);

bool CanRead(std::string_view file, Format packed); // Not if it is damaged, protected with a password or something else.
// Puts a changed text into a Word or OpenOffice file. Whatever did not change stays as the
// other program wrote it, and so does all that MDP does not show. simplified says what was
// lost. The text is empty if it could not be done.
Converted SaveInto(std::string_view file, std::string_view mdp, Format packed);

// What a format cannot say, for the writers that drop it.
void ReportCode(const Node& pre, Report& report); // The language of a code block.
void ReportAddress(std::string_view address, bool picture, Report& report); // It leads nowhere on another site.

// Each format has its own source file. The other readers are in src/markup.
Node ReadPlainText(std::string_view source);
Node ReadRtf(std::string_view source, Report& report, std::string& font); // font: what most of it is in.
std::string WriteBBCode(const Node& document, Report& report);
std::string WriteTextile(const Node& document, Report& report);
std::string WriteMediaWiki(const Node& document, Report& report);
std::string WriteReStructuredText(const Node& document, Report& report);
std::string WritePlainText(const Node& document, Report& report);
std::string WriteRtf(const Node& document, Report& report, const std::string& font);

} // namespace mdpp::convert
