// SPDX-License-Identifier: MIT
// What a document is (its type line), and how a file in another language, such
// as an INI file, is read as MDP. Format: docs/MDP_FORMAT.md.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>

namespace mdpp::mdp {

struct DocumentType {
    std::string type;     // "config", "webpage" and so on; empty if the document does not say.
    std::string language; // The file is in this language, "ini" for example; empty for MDP itself.
    int version = 0;      // Of the MDP format; 0 if the document does not say, which means 1.
};

// Looks only at the start of the document, so the first 2 KB are enough.
DocumentType ReadDocumentType(std::string_view source);

struct TypeEdit {
    std::size_t begin = 0, end = 0; // The bytes to replace,
    std::string text;               // with this.
};
// Adds or changes the type line, or removes it if there is no type and no version
// to write. Attributes this version does not know are kept.
TypeEdit WriteDocumentType(std::string_view source, const DocumentType& type, std::string_view lineEnding);

// Adds the format's version to a document that does not say it. Nothing to do if it
// does, whatever it says. The first 2 KB are enough here too.
std::optional<TypeEdit> StateVersion(std::string_view source, std::string_view lineEnding);

// Turns a file in another language into MDP: comments on lines of their own
// become text, and the rest code blocks.
std::string ToReadable(std::string_view source, std::string_view language);

} // namespace mdpp::mdp
