#include <cstdio>

#include "../src/ui/command_search.h"

using mdpp::ui::MatchScore;

int main() {
    int failures = 0;
    const auto check = [&](const char* name, bool good) {
        if (!good) ++failures, std::printf("FAIL %s\n", name);
    };
    check("everyday word", MatchScore(L"todo", L"Tasks", L"todo checkbox") > 0);
    check("any case", MatchScore(L"BOLD", L"Bold", L"") > 0);
    check("name before other words", MatchScore(L"code", L"Code", L"") > MatchScore(L"code", L"Font", L"code"));
    check("whole name first", MatchScore(L"code", L"Code", L"") > MatchScore(L"code", L"Code block", L""));
    check("words in any order", MatchScore(L"theme dark", L"Dark theme", L"") > 0);
    check("every word counts", MatchScore(L"dark cheese", L"Dark theme", L"") < 0);
    check("letters in order", MatchScore(L"hdg", L"Heading 1", L"") > 0);
    check("two loose letters are not enough", MatchScore(L"hg", L"Heading 1", L"") < 0);
    check("swapped letters", MatchScore(L"tabel", L"Table", L"") > 0);
    check("a missing letter", MatchScore(L"hedaing", L"Bold", L"heading") > 0 && MatchScore(L"heding", L"Bold", L"heading") > 0);
    check("a wrong last letter", MatchScore(L"tablr", L"Table", L"") > 0);
    check("two slips are another word", MatchScore(L"tbael", L"Table", L"") < 0);
    check("right spelling first", MatchScore(L"line", L"Line", L"") > MatchScore(L"line", L"Link", L""));
    check("nothing typed", MatchScore(L"  ", L"Bold", L"") == 0);
    std::printf(failures ? "%d failure(s)\n" : "All passed\n", failures);
    return failures ? 1 : 0;
}
