// The paper version of a document: one web page, always light, laid out for sheets.
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace mdpp::convert {

enum class PrintKind { Mdp, Html, PlainText };

struct PrintPage {
    std::string html;
    std::map<std::string, std::string> files; // Packed in the document, by path. The page has them at kPrintFiles.
};

inline constexpr std::string_view kPrintAddress = "https://print.mdpp.invalid/"; // .invalid can never be a real site.
inline constexpr std::string_view kPrintFiles = "https://print.mdpp.invalid/mdp-asset/";

struct PrintRun { // Of plain text: this many bytes look like this.
    std::size_t size = 0;
    std::string css; // Ours, never the document's.
};

// baseUrl: where relative pictures are; may be empty. css: the looks of a rendered document.
PrintPage PageForPrinting(std::string_view text, PrintKind kind, std::string_view title, std::string_view baseUrl, std::string_view css, const std::vector<PrintRun>& runs = {});

} // namespace mdpp::convert
