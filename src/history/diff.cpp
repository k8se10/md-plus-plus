#include "diff.h"

#include <algorithm>

namespace mdpp::history {
namespace {

// Beyond this many changed lines the middle is reported as one difference:
// the exact answer would take too long and be unreadable anyway.
constexpr int kMaxChanges = 2000;

} // namespace

std::vector<std::string_view> SplitLines(std::string_view text) {
    std::vector<std::string_view> lines;
    for (std::size_t begin = 0; begin < text.size();) {
        std::size_t end = text.find_first_of("\r\n", begin);
        if (end == std::string_view::npos) end = text.size();
        else end += text.substr(end, 2) == "\r\n" ? 2 : 1;
        lines.push_back(text.substr(begin, end - begin));
        begin = end;
    }
    return lines;
}

// Myers' O(ND) algorithm, after trimming what is the same at both ends.
std::vector<Difference> Compare(const std::vector<std::string_view>& before, const std::vector<std::string_view>& after, bool join) {
    std::size_t head = 0, tail = 0;
    while (head < before.size() && head < after.size() && before[head] == after[head]) ++head;
    while (tail < before.size() - head && tail < after.size() - head && before[before.size() - 1 - tail] == after[after.size() - 1 - tail]) ++tail;
    const int n = static_cast<int>(before.size() - head - tail), m = static_cast<int>(after.size() - head - tail);
    if (n == 0 && m == 0) return {};
    const Difference everything{head, head + static_cast<std::size_t>(n), head, head + static_cast<std::size_t>(m)};
    if (n == 0 || m == 0) return {everything};

    const int limit = std::min(n + m, kMaxChanges), offset = limit + 1;
    std::vector<int> furthest(static_cast<std::size_t>(2 * limit + 3), 0);
    std::vector<std::vector<int>> trace;
    const auto at = [&](int k) -> int& { return furthest[static_cast<std::size_t>(k + offset)]; };
    int changes = -1;
    for (int d = 0; d <= limit && changes < 0; ++d) {
        trace.emplace_back(furthest.begin() + (offset - d - 1), furthest.begin() + (offset + d + 2));
        for (int k = -d; k <= d; k += 2) {
            int x = k == -d || (k != d && at(k - 1) < at(k + 1)) ? at(k + 1) : at(k - 1) + 1;
            int y = x - k;
            while (x < n && y < m && before[head + static_cast<std::size_t>(x)] == after[head + static_cast<std::size_t>(y)]) ++x, ++y;
            at(k) = x;
            if (x >= n && y >= m) {
                changes = d;
                break;
            }
        }
    }
    if (changes < 0) return {everything};

    const std::size_t apart = join ? 1 : 0;
    std::vector<Difference> found; // Built backwards.
    int x = n, y = m;
    for (int d = changes; d > 0; --d) {
        const std::vector<int>& row = trace[static_cast<std::size_t>(d)];
        const auto was = [&](int k) { return row[static_cast<std::size_t>(k + d + 1)]; };
        const int k = x - y;
        const int previous = k == -d || (k != d && was(k - 1) < was(k + 1)) ? k + 1 : k - 1;
        const int px = was(previous), py = px - previous;
        const int cx = previous == k + 1 ? px : px + 1, cy = cx - k;
        const Difference one{head + static_cast<std::size_t>(px), head + static_cast<std::size_t>(cx), head + static_cast<std::size_t>(py),
                             head + static_cast<std::size_t>(cy)};
        if (!found.empty() && found.back().oldBegin - one.oldEnd <= apart && found.back().newBegin - one.newEnd <= apart) {
            found.back().oldBegin = one.oldBegin;
            found.back().newBegin = one.newBegin;
        } else {
            found.push_back(one);
        }
        x = px;
        y = py;
    }
    std::ranges::reverse(found);
    return found;
}

} // namespace mdpp::history
