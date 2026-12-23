// Markdown comes in many variants. This tells which one a text is written in, and
// how sure that is, and turns what GitHub lacks into MDP. Input is untrusted.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "formats.h"

namespace mdpp::convert {

enum class Variant { GitHub, Obsidian, Pandoc, MultiMarkdown, Extra, Kramdown, Quarto, Mdx, MkDocs, GitLab, Discord, Reddit, Slack };
inline constexpr std::size_t kVariants = 13;

struct VariantGuess {
    std::array<double, kVariants> share{1}; // How likely each is; together 1.
    Variant Best() const;
    int Percent(Variant variant) const;
};

const char* VariantName(Variant variant);
VariantGuess GuessVariant(std::string_view markdown);
VariantGuess Certainly(Variant variant); // When the user says so.
// A construct is only changed if the variants that have it are together likely
// enough, so ordinary GitHub Markdown comes back untouched.
Converted VariantToMdp(std::string_view markdown, const VariantGuess& guess);

// For a file whose name does not say what is in it.
struct LanguageGuess {
    bool markdown = false;
    std::optional<Format> format; // Neither: plain text.
    int percent = 0;
};
LanguageGuess GuessLanguage(std::string_view text);

} // namespace mdpp::convert
