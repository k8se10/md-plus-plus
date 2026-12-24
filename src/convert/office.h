// Word (.docx) and OpenOffice (.odt) files. Reading gives a document tree and says where
// each block stands, so that writing can leave everything that did not change exactly as
// the other program wrote it. Free of Windows; input is untrusted.
#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "rich_text.h"

namespace mdpp::convert {

std::optional<RichDocument> ReadDocx(std::string_view file); // Nothing if it is no such file, damaged or encrypted.
std::optional<RichDocument> ReadOdt(std::string_view file);

// The old file with its text replaced. Page setup, headers, styles and the rest stay.
// Empty if that is not possible.
std::string WriteDocx(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, Report& report, Carried& carried);
std::string WriteOdt(std::string_view old, const RichDocument& document, const std::vector<Step>& steps, Report& report, Carried& carried);

// A file without any text, to write a new document into. font: of ordinary text.
std::string EmptyDocx(const std::string& font);
std::string EmptyOdt(const std::string& font);

} // namespace mdpp::convert
