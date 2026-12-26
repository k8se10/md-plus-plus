// SPDX-License-Identifier: MIT
// Formulas in Markdown, as GitHub reads them: $x$, $`x`$ and $$x$$.
#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "gfm.h"

namespace mdpp::markdown {

struct Formula {
    Range range;          // With its marks.
    std::string tex;      // Without them.
    bool display = false; // On a line of its own.
};

// In order, and never in code, in a tag or in an address. Money stays money: "$5 or $6"
// has no formula, since one may neither end after a space nor before a letter or digit.
std::vector<Formula> FindFormulas(std::string_view text, const CodeMap& code);

} // namespace mdpp::markdown
