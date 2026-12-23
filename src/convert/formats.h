// Conversion between MDP and the other markup formats. MDP is the hub: a format
// is read into a document tree and written as MDP, or the other way round.
#pragma once

#include <string>
#include <string_view>
#include <vector>

#include "document_tree.h"

namespace mdpp::convert {

enum class Format { Html, BBCode, Textile, MediaWiki, ReStructuredText, PlainText, Rtf };

struct Converted {
    std::string text;
    std::vector<std::string> simplified; // What the target could not express; no repeats.
};

// Input is untrusted UTF-8 (RTF is ASCII) and always produces a result.
Converted ToMdp(std::string_view source, Format from);
Converted FromMdp(std::string_view mdp, Format to);

// Collects the things a writer had to simplify.
class Report {
public:
    void Add(const std::string& what);
    std::vector<std::string> Take() { return std::move(items_); }

private:
    std::vector<std::string> items_;
};

// What a format cannot say, for the writers that drop it.
void ReportCode(const Node& pre, Report& report); // The language of a code block.
void ReportAddress(std::string_view address, bool picture, Report& report); // It leads nowhere on another site.

// One pair per format; each has its own source file.
Node ReadBBCode(std::string_view source);
Node ReadTextile(std::string_view source);
Node ReadMediaWiki(std::string_view source);
Node ReadReStructuredText(std::string_view source);
Node ReadPlainText(std::string_view source);
Node ReadRtf(std::string_view source);
std::string WriteBBCode(const Node& document, Report& report);
std::string WriteTextile(const Node& document, Report& report);
std::string WriteMediaWiki(const Node& document, Report& report);
std::string WriteReStructuredText(const Node& document, Report& report);
std::string WritePlainText(const Node& document, Report& report);
std::string WriteRtf(const Node& document, Report& report);
std::string WriteMdp(const Node& document, Report& report);

} // namespace mdpp::convert
