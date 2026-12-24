#include "quick_commands.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <utility>

#include "../convert/native_format.h"
#include "../platform/win32.h"
#include "command_search.h"

namespace mdpp::ui {
namespace {

using convert::Format;

enum class Make { Table, Bullets, Numbers, Tasks, Heading, Quote, Note, Code, Link, Image, Spoiler, Rule, Date, Formula, Diagram, Chart, Marks, Keys, Progress, Calendar, Timeline, Page };

struct Element {
    Make make;
    const wchar_t* name;
    const wchar_t* called; // Everything people call it, with | between.
    const wchar_t* hint;   // Shown until there is more to say.
    Icon icon;
    bool inDeck = false;    // The deck has it too, as long as nothing more is asked of it.
    const char* open = "";  // Marks, or the kind of a note.
    const char* close = "";
    bool listed = true;
};

constexpr const char* kEnd = "<!--/mdp-->";
constexpr Element kElements[] = {
    {Make::Table, L"Table", L"table|grid|spreadsheet", L"table 3x4   or   table Name, Price, Stock", Icon::Table, true},
    {Make::Bullets, L"List", L"list|bullets|bullet list|bullet points|bulleted list|points|unordered list", L"list milk, eggs, bread   or   list 5", Icon::Bullets, true},
    {Make::Numbers, L"Numbered list", L"numbered list|numbers|steps|ordered list|number list|numbered", L"steps open it, write, save", Icon::Numbers, true},
    {Make::Tasks, L"Checklist", L"checklist|tasks|todo|to do list|to do|to-do|task list|todo list|to-do list|checkboxes|check list|shopping list", L"checklist call Sam, pay rent", Icon::Tasks, true},
    {Make::Heading, L"Heading", L"heading|title|header|headline|h1", L"heading My holiday   or   heading 2 Day one", Icon::Heading1, true},
    {Make::Heading, L"Smaller heading", L"subheading|subtitle|section|smaller heading|h2", L"section What we need", Icon::Heading2, true, "2"},
    {Make::Heading, L"Smallest heading", L"h3|subsection|smallest heading", L"subsection Details", Icon::Heading3, true, "3", "", false},
    {Make::Quote, L"Quote", L"quote|citation|blockquote|quotation", L"quote To be or not to be", Icon::Quote, true},
    {Make::Note, L"Note", L"note|info|box|info box|callout", L"note Bring a coat", Icon::Note, true, "NOTE"},
    {Make::Note, L"Tip", L"tip|hint|advice", L"tip Save often", Icon::Note, false, "TIP"},
    {Make::Note, L"Warning", L"warning|warn|alert", L"warning Hot!", Icon::Note, false, "WARNING"},
    {Make::Note, L"Important", L"important|important note", L"important Read this first", Icon::Note, false, "IMPORTANT", "", false},
    {Make::Note, L"Caution", L"caution|danger", L"caution This deletes everything", Icon::Note, false, "CAUTION", "", false},
    {Make::Link, L"Link", L"link|url|hyperlink|web address|website|link to", L"link example.org Our website", Icon::Link, true},
    {Make::Image, L"Picture", L"picture|image|photo|pic|img", L"picture cat.png My cat", Icon::Image, true},
    {Make::Code, L"Code", L"code block|code|program|source code|snippet", L"code python", Icon::CodeBlock, true},
    {Make::Spoiler, L"Hidden text", L"hidden text|spoiler|hidden|hide|fold|foldable|collapsible|details|dropdown", L"hidden Answer: it was the cat", Icon::Spoiler, true},
    {Make::Marks, L"Bold words", L"bold|strong|bold words|bold text", L"bold Hello", Icon::Bold, true, "**", "**"},
    {Make::Marks, L"Slanted words", L"italic|italics|slanted|emphasis|italic words|italic text|slanted words", L"italic Hello", Icon::Italic, true, "*", "*"},
    {Make::Marks, L"Underlined words", L"underline|underlined|underlined words|underlined text", L"underline Hello", Icon::Underline, true, "<ins>", "</ins>"},
    {Make::Marks, L"Crossed-out words", L"strike|strikethrough|crossed out|cross out|crossed-out|crossed-out words", L"cross out Hello", Icon::Strike, true, "~~", "~~"},
    {Make::Marks, L"Highlighted words", L"highlight|highlighted|marker|highlighted words|highlighted text", L"highlight Hello", Icon::Highlight, true, "<!--mdp background=#fff18a-->", kEnd},
    {Make::Marks, L"Red words", L"red|red words|red text|coloured words|colored words", L"red Hello   (also orange, gold, green, teal, blue, purple, pink, grey)", Icon::Color, false, "<!--mdp color=#d1242f-->", kEnd},
    {Make::Marks, L"Orange words", L"orange|orange words|orange text", L"orange Hello", Icon::Color, false, "<!--mdp color=#bc4c00-->", kEnd, false},
    {Make::Marks, L"Gold words", L"gold|yellow|gold words|gold text|yellow text", L"gold Hello", Icon::Color, false, "<!--mdp color=#9a6700-->", kEnd, false},
    {Make::Marks, L"Green words", L"green|green words|green text", L"green Hello", Icon::Color, false, "<!--mdp color=#1a7f37-->", kEnd, false},
    {Make::Marks, L"Teal words", L"teal|turquoise|teal words|teal text", L"teal Hello", Icon::Color, false, "<!--mdp color=#0f867c-->", kEnd, false},
    {Make::Marks, L"Blue words", L"blue|blue words|blue text", L"blue Hello", Icon::Color, false, "<!--mdp color=#0969da-->", kEnd, false},
    {Make::Marks, L"Purple words", L"purple|violet|purple words|purple text", L"purple Hello", Icon::Color, false, "<!--mdp color=#8250df-->", kEnd, false},
    {Make::Marks, L"Pink words", L"pink|pink words|pink text", L"pink Hello", Icon::Color, false, "<!--mdp color=#bf3989-->", kEnd, false},
    {Make::Marks, L"Grey words", L"grey|gray|grey words|grey text|gray text", L"grey Hello", Icon::Color, false, "<!--mdp color=#6e7781-->", kEnd, false},
    {Make::Rule, L"Line across", L"line|divider|separator|line across|horizontal line|rule", L"", Icon::Rule, true},
    {Make::Date, L"Today's date", L"date|today|today's date|todays date", L"", Icon::Document},
    {Make::Formula, L"Formula", L"formula|equation|maths|math", L"formula a^2 + b^2 = c^2", Icon::Raised},
    {Make::Diagram, L"Diagram", L"diagram|flowchart|flow chart|flow|process", L"diagram Order, Pack, Send", Icon::Drawing},
    {Make::Chart, L"Pie chart", L"pie chart|chart|pie|graph", L"chart Rent 60, Food 25, Fun 15", Icon::Drawing},
    {Make::Timeline, L"Timeline", L"timeline|milestones", L"timeline 1969 Moon landing, 1989 The web", Icon::Drawing},
    {Make::Progress, L"Progress bar", L"progress|progress bar|bar|percent|meter", L"progress 70 Painting the shed", Icon::Drawing},
    {Make::Calendar, L"Calendar", L"calendar|month", L"calendar   or   calendar March 2027", Icon::Table},
    {Make::Keys, L"Keys to press", L"keys|key|shortcut|keyboard|hotkey", L"keys Ctrl+Shift+P", Icon::Code},
    // Whole pages to fill in. {} is what was typed after the name.
    {Make::Page, L"Letter", L"letter|formal letter", L"letter Dear Kim", Icon::Page, false,
     "[Your name]  \n[Your address]\n\n{date}\n\n{Dear Sir or Madam},\n\n[What you want to say]\n\nYours sincerely,\n\n[Your name]"},
    {Make::Page, L"Meeting notes", L"meeting notes|meeting|minutes|notes from a meeting", L"meeting Garden party", Icon::Page, false,
     "# {Meeting}\n\n**Date:** {date}  \n**There:** [names]\n\n## What we talked about\n\n- [first thing]\n\n## What we decided\n\n- [decision]\n\n## Who does what\n\n- [ ] [task and name]"},
    {Make::Page, L"Recipe", L"recipe|cooking recipe", L"recipe Pancakes", Icon::Page, false,
     "# {Recipe}\n\n**For:** [4] people  \n**Takes:** [30] minutes\n\n## You need\n\n- [ ] [200 g flour]\n- [ ] [2 eggs]\n\n## How to make it\n\n1. [First step]\n2. [Second step]"},
    {Make::Page, L"CV", L"cv|resume|curriculum vitae", L"cv Kim Miller", Icon::Page, false,
     "# {Your name}\n\n[Town] | [Email] | [Phone]\n\n## Work\n\n**[Job], [company]**, [from] to [until]\n\n- [What you did there]\n\n## Education\n\n**[School or course]**, [year]\n\n## Good at\n\n- [Something you do well]"},
    {Make::Page, L"Invitation", L"invitation|invite|party invitation", L"invitation Birthday party", Icon::Page, false,
     "# {You are invited}\n\n**When:** [day and time]  \n**Where:** [place]\n\n[A few friendly words]\n\nPlease tell me by [day] if you can come."},
    {Make::Page, L"Week plan", L"week plan|weekly plan|week|planner|weekly planner|schedule", L"week", Icon::Page, false,
     "# {My week}\n\n| Day | Morning | Afternoon | Evening |\n| --- | --- | --- | --- |\n| Monday |  |  |  |\n| Tuesday |  |  |  |\n| Wednesday |  |  |  |\n| Thursday |  |  |  |\n| Friday |  |  |  |\n| Saturday |  |  |  |\n| Sunday |  |  |  |"},
    {Make::Page, L"Readme", L"readme|read me|project page", L"readme My project", Icon::Page, false,
     "# {Project name}\n\n[What it does, in one sentence]\n\n## Install\n\n1. [First step]\n\n## Use\n\n[An example]\n\n## Licence\n\n[Who may use it, and how]"},
};

struct Language {
    std::optional<Format> format; // Empty for MDP.
    const wchar_t* name;
    const wchar_t* called;
    const char* fence; // How an MDP document names it.
};
constexpr Language kLanguages[] = {
    {Format::Html, L"HTML", L"html|web page|webpage|website", ""},
    {Format::BBCode, L"BBCode", L"bbcode|bb code|forum", "mdp-bbcode"},
    {Format::Textile, L"Textile", L"textile|redmine", "mdp-textile"},
    {Format::MediaWiki, L"MediaWiki", L"mediawiki|wiki|wikipedia|wikitext", "mdp-wiki"},
    {Format::ReStructuredText, L"reStructuredText", L"restructuredtext|rst|sphinx", "mdp-rst"},
    {std::nullopt, L"Markdown", L"markdown|mdp|markdown plus|md|github", ""},
};

const Language* LanguageOf(std::optional<Format> format) {
    const auto found = std::ranges::find(kLanguages, format, &Language::format);
    return found == std::end(kLanguages) ? nullptr : &*found;
}

std::wstring Lower(std::wstring text) {
    CharLowerBuffW(text.data(), static_cast<DWORD>(text.size()));
    return text;
}

template <typename Text>
std::vector<Text> Tokens(const Text& text) {
    std::vector<Text> tokens;
    for (std::size_t at = 0; at < text.size();) {
        if (text[at] == ' ' || text[at] == '\t') {
            ++at;
            continue;
        }
        std::size_t end = at;
        while (end < text.size() && text[end] != ' ' && text[end] != '\t') ++end;
        tokens.push_back(text.substr(at, end - at));
        at = end;
    }
    return tokens;
}

std::wstring Joined(const std::vector<std::wstring>& tokens, std::size_t begin, std::size_t end) {
    std::wstring text;
    for (std::size_t i = begin; i < end; ++i) text.append(i > begin ? L" " : L"").append(tokens[i]);
    return text;
}

template <typename Visit>
bool AnyName(const wchar_t* called, const Visit& visit) {
    for (std::wstring_view rest = called; !rest.empty();) {
        const std::size_t end = std::min(rest.find(L'|'), rest.size());
        if (visit(rest.substr(0, end))) return true;
        rest.remove_prefix(std::min(end + 1, rest.size()));
    }
    return false;
}

// --- Numbers ---------------------------------------------------------------------

constexpr int kMostColumns = 20, kMostRows = 200, kMostItems = 200;

std::optional<int> Number(const std::string& word) {
    static constexpr const char* kWords[] = {"one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten"};
    const auto spelt = std::ranges::find(kWords, std::string_view(word), [](const char* each) { return std::string_view(each); });
    if (spelt != std::end(kWords)) return static_cast<int>(spelt - kWords) + 1;
    if (word.empty() || word.size() > 4 || word.find_first_not_of("0123456789") != std::string::npos) return {};
    return std::stoi(word);
}

std::string LowerAscii(std::string text) {
    for (char& c : text) c = c >= 'A' && c <= 'Z' ? static_cast<char>(c + 32) : c;
    return text;
}

struct Pair {
    int first, second;
};
std::optional<Pair> Product(std::string word) { // "3x4", also with the real sign.
    constexpr std::string_view kSign = "\xC3\x97";
    std::size_t at = word.find(kSign), size = kSign.size();
    if (at == std::string::npos) at = word.find_first_of("xX*"), size = 1;
    if (at == std::string::npos) return {};
    const auto first = Number(word.substr(0, at)), second = Number(word.substr(at + size));
    if (!first || !second) return {};
    return Pair{*first, *second};
}

bool IsColumn(std::string_view word) { return word == "column" || word == "columns" || word == "cols" || word == "col"; }
bool IsRow(std::string_view word) { return word == "row" || word == "rows"; }

bool IsMeasure(const std::wstring& token) {
    const std::string word = LowerAscii(platform::ToUtf8(token));
    return Number(word) || Product(word) || IsColumn(word) || IsRow(word) || word == "by" || word == "x";
}

// --- What was typed ----------------------------------------------------------------

std::vector<std::string> Items(const std::string& words) {
    std::vector<std::string> items;
    for (std::size_t begin = 0; begin <= words.size();) {
        const std::size_t end = std::min(words.find_first_of(",;\n", begin), words.size());
        const std::string_view item = convert::Trim(std::string_view(words).substr(begin, end - begin));
        if (!item.empty()) items.emplace_back(item);
        begin = end + 1;
    }
    // "milk, eggs and bread"
    if (items.size() > 1) {
        std::string& last = items.back();
        if (LowerAscii(last).starts_with("and ")) last.erase(0, 4);
        else if (const std::size_t at = LowerAscii(last).find(" and "); at != std::string::npos) {
            const std::string more = last.substr(at + 5);
            last.erase(at);
            items.push_back(more);
        }
    }
    if (items.size() > kMostItems) items.resize(kMostItems);
    return items;
}

struct Grid {
    int columns = 3, rows = 3;
    bool pair = false; // Two numbers, which may have been meant the other way round.
    std::vector<std::string> heads;
};

Grid GridOf(const std::string& words) {
    Grid grid;
    std::vector<std::string> tokens = Tokens(words);
    std::string rest; // Without the numbers.
    std::vector<int> loose;
    std::optional<int> columns, rows;
    const bool list = words.find_first_of(",;") != std::string::npos;
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const std::string word = LowerAscii(tokens[i]), next = i + 1 < tokens.size() ? LowerAscii(tokens[i + 1]) : "";
        const auto number = Number(word);
        if (number && (IsColumn(next) || IsRow(next) || IsRow(next.substr(0, next.find_first_of(",;"))) || IsColumn(next.substr(0, next.find_first_of(",;"))))) {
            (next[0] == 'c' ? columns : rows) = *number;
            ++i;
        } else if (const auto product = Product(word); product && !list) {
            columns = product->first, rows = product->second, grid.pair = true;
        } else if (number && !list) loose.push_back(*number);
        else if (!list && (word == "by" || word == "x")) continue;
        else if (word != "with" && word != "of" && (list || word != "and")) rest.append(rest.empty() ? "" : " ").append(tokens[i]);
    }
    if (!loose.empty() && !columns) columns = loose[0], loose.erase(loose.begin());
    if (!loose.empty() && !rows) {
        grid.pair = columns.has_value();
        rows = loose[0];
    }
    grid.heads = list ? Items(rest) : Tokens(rest);
    if (grid.heads.size() > kMostColumns) grid.heads.resize(kMostColumns);
    if (!grid.heads.empty()) grid.rows = 2;
    grid.columns = std::clamp(columns.value_or(grid.heads.empty() ? grid.columns : 1), std::max(1, static_cast<int>(grid.heads.size())), kMostColumns);
    grid.rows = std::clamp(rows.value_or(grid.rows), 1, kMostRows);
    return grid;
}

struct Month {
    int year, month; // From 1.
};
std::optional<Month> MonthOf(const std::string& words);

bool TakesWords(const Element& element, const std::wstring& words) {
    static constexpr std::wstring_view kCode[] = {L"text", L"python", L"py", L"javascript", L"js", L"typescript", L"ts", L"java", L"kotlin", L"swift", L"c", L"c++", L"cpp", L"c#", L"cs", L"csharp", L"go", L"rust", L"ruby", L"php", L"lua", L"perl", L"r",
        L"sql", L"bash", L"sh", L"shell", L"powershell", L"batch", L"bat", L"cmd", L"html", L"css", L"xml", L"json", L"yaml", L"toml", L"ini", L"markdown", L"diff", L"dart", L"scala", L"haskell", L"matlab", L"basic", L"vb", L"assembly", L"asm", L"makefile", L"dockerfile"};
    if (words.empty()) return true;
    if (element.make == Make::Rule || element.make == Make::Date) return false;
    if (element.make == Make::Calendar) return MonthOf(platform::ToUtf8(words)).has_value();
    return element.make != Make::Code || std::ranges::find(kCode, Lower(words)) != std::end(kCode);
}

struct Meaning {
    std::size_t element;
    std::wstring words;
};

std::vector<Meaning> Elements(std::vector<std::wstring> tokens) {
    static constexpr std::wstring_view kPolite[] = {L"a", L"an", L"the", L"i", L"want", L"need", L"please", L"insert", L"add", L"make", L"create", L"new", L"put", L"give", L"me", L"write", L"some"};
    if (tokens.size() > 3 && Lower(tokens[0]) == L"how") { // "how do I make a table"
        if (Lower(tokens[1]) == L"to") tokens.erase(tokens.begin(), tokens.begin() + 2);
        else if (Lower(tokens[2]) == L"i") tokens.erase(tokens.begin(), tokens.begin() + 3);
    }
    while (tokens.size() > 1 && std::ranges::find(kPolite, Lower(tokens[0])) != std::end(kPolite)) tokens.erase(tokens.begin());
    std::vector<Meaning> found;
    const auto add = [&](std::size_t element, const std::wstring& words) {
        if (TakesWords(kElements[element], words) && std::ranges::none_of(found, [&](const Meaning& each) { return each.element == element; })) found.push_back({element, words});
    };
    bool known = false; // Its name was typed right, though it may not take these words.
    const auto named = [&](std::size_t from, const std::wstring& before) {
        constexpr std::size_t kLongest = 3; // Words in a name.
        for (std::size_t n = std::min(kLongest, tokens.size() - from); n > 0 && found.empty(); --n) {
            std::wstring head = Lower(Joined(tokens, from, from + n));
            while (head.ends_with(L':')) head.pop_back();
            std::wstring words = Joined(tokens, from + n, tokens.size());
            words = before + (before.empty() || words.empty() ? L"" : L" ") + words;
            for (std::size_t i = 0; i < std::size(kElements); ++i) {
                if (AnyName(kElements[i].called, [&](std::wstring_view name) { return name == head; })) known = true, add(i, words);
            }
        }
    };
    if (tokens.empty()) return found;
    named(0, L"");
    std::size_t numbers = 0; // "3 by 4 table"
    while (numbers < tokens.size() && IsMeasure(tokens[numbers])) ++numbers;
    if (found.empty() && numbers > 0 && numbers < tokens.size()) named(numbers, Joined(tokens, 0, numbers));
    constexpr std::size_t kShortest = 4; // Below that, one other letter makes another word.
    if (const std::wstring head = Lower(tokens[0]); found.empty() && !known && head.size() >= kShortest) { // One slip.
        for (std::size_t i = 0; i < std::size(kElements); ++i) {
            const bool nearly = AnyName(kElements[i].called, [&](std::wstring_view name) {
                return name.size() + 1 >= head.size() && head.size() + 1 >= name.size() && MatchScore(head, name, L"") > 0;
            });
            if (nearly) add(i, Joined(tokens, 1, tokens.size()));
        }
    }
    if (std::ranges::any_of(found, [](const Meaning& each) { return !each.words.empty(); })) return found;
    // Still typing: whatever begins like this.
    std::vector<std::pair<int, std::size_t>> fits;
    for (std::size_t i = 0; i < std::size(kElements); ++i) {
        std::wstring names = kElements[i].called;
        std::ranges::replace(names, L'|', L' ');
        if (const int score = MatchScore(Joined(tokens, 0, tokens.size()), kElements[i].name, names); score > 0) fits.push_back({score, i});
    }
    std::ranges::stable_sort(fits, std::greater{}, [](const auto& each) { return each.first; });
    for (const auto& [score, i] : fits) add(i, L"");
    return found;
}

// The languages that "... in b" may mean, and where that begins.
struct Wanted {
    std::vector<const Language*> languages;
    std::size_t at = 0;
    bool exact = false;
};

Wanted LanguageAtEnd(const std::vector<std::wstring>& tokens) {
    Wanted wanted;
    for (std::size_t i = tokens.size(); i-- > 1;) {
        const std::wstring word = Lower(tokens[i]);
        if (word != L"in" && word != L"as") continue;
        const std::wstring name = Lower(Joined(tokens, i + 1, tokens.size()));
        for (const Language& each : kLanguages) {
            bool exact = false;
            if (!AnyName(each.called, [&](std::wstring_view called) { return exact = exact || called == name, called.starts_with(name); })) continue;
            if (exact && !wanted.exact) wanted.languages.clear();
            if (exact || !wanted.exact) wanted.languages.push_back(&each);
            wanted.exact = wanted.exact || exact;
        }
        wanted.at = i;
        break;
    }
    return wanted;
}

// --- Writing -----------------------------------------------------------------------

std::string Escaped(std::string_view text, std::string_view special) {
    std::string out;
    for (const char c : text) {
        if (special.find(c) != std::string_view::npos) out += '\\';
        out += c;
    }
    return out;
}

std::string Shortened(const std::vector<std::string>& items) {
    std::string text;
    for (const std::string& each : items) text.append(text.empty() ? "" : ", ").append(each);
    return text;
}

std::wstring Counted(std::size_t count, const wchar_t* one) { return std::to_wstring(count) + L" " + one + (count == 1 ? L"" : L"s"); }

// Splits "example.org Our website" into where it leads and what it says.
struct Target {
    std::string address, words;
};
Target TargetOf(const std::string& words, bool picture) {
    static constexpr std::string_view kFiles[] = {"md", "mdp", "txt", "pdf", "png", "jpg", "jpeg", "gif", "svg", "webp", "bmp", "html", "htm", "docx", "odt", "xlsx", "zip", "csv", "mp3", "mp4"};
    Target target;
    for (const std::string& token : Tokens(words)) {
        const std::size_t dot = token.rfind('.');
        const bool scheme = token.find("://") != std::string::npos || token.starts_with("mailto:") || token.starts_with("mdp:");
        const bool mail = !scheme && token.find('@') != std::string::npos && token.find('@') > 0 && token.find('@') + 1 < token.size();
        const bool dotted = dot != std::string::npos && dot > 0 && dot + 1 < token.size() && token.find_first_not_of("0123456789.,") != std::string::npos;
        if (!target.address.empty() || !(scheme || mail || dotted || token.starts_with('#') || token.find('/') != std::string::npos)) {
            target.words.append(target.words.empty() ? "" : " ").append(token);
            continue;
        }
        const bool file = dotted && token.find('/') == std::string::npos && std::ranges::find(kFiles, std::string_view(LowerAscii(token.substr(dot + 1)))) != std::end(kFiles);
        const bool bare = !scheme && !file && !token.starts_with('#') && !token.starts_with('/') && !token.starts_with("./") && !token.starts_with("../");
        const std::size_t slash = token.find('/');
        const bool site = bare && dotted && token.substr(0, slash).find('.') != std::string::npos; // "pictures/cat.png" is a file.
        if (mail) target.address = "mailto:";
        else if (site && !(picture && slash == std::string::npos)) target.address = "https://";
        for (const char c : token) target.address += c == '(' ? "%28" : c == ')' ? "%29" : c == '<' ? "%3C" : c == '>' ? "%3E" : std::string(1, c);
    }
    return target;
}

std::string Today() {
    const int size = GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, nullptr, nullptr, nullptr, 0, nullptr);
    if (size <= 0) return {};
    std::wstring date(static_cast<std::size_t>(size), L'\0');
    GetDateFormatEx(LOCALE_NAME_USER_DEFAULT, DATE_LONGDATE, nullptr, nullptr, date.data(), size, nullptr);
    date.pop_back();
    return platform::ToUtf8(date);
}

std::optional<Month> MonthOf(const std::string& words) { // "March 2027", "2027 3" or nothing for this one.
    static constexpr std::string_view kMonths[] = {"january", "february", "march", "april", "may", "june", "july", "august", "september", "october", "november", "december"};
    SYSTEMTIME now;
    GetLocalTime(&now);
    std::optional<int> month, year;
    for (const std::string& token : Tokens(words)) {
        const std::string word = LowerAscii(token);
        const auto named = std::ranges::find_if(kMonths, [&](std::string_view each) { return word.size() >= 3 && each.starts_with(word); });
        const auto number = Number(word);
        if (named != std::end(kMonths) && !month) month = static_cast<int>(named - kMonths) + 1;
        else if (number && *number >= 1700 && !year) year = *number; // Windows' calendar starts in 1601, and people's rarely before this.
        else if (number && *number >= 1 && *number <= 12 && !month) month = *number;
        else return {};
    }
    return Month{year.value_or(now.wYear), month.value_or(year ? 1 : now.wMonth)};
}

std::string CalendarOf(const Month& wanted) {
    static constexpr const char* kNames[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
    static constexpr const char* kDays[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
    DWORD first = 0; // 0 is Monday to Windows.
    GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, LOCALE_IFIRSTDAYOFWEEK | LOCALE_RETURN_NUMBER, reinterpret_cast<wchar_t*>(&first), sizeof first / sizeof(wchar_t));
    const int starts = (static_cast<int>(first) + 1) % 7;
    const std::chrono::year_month_day_last last{std::chrono::year(wanted.year), std::chrono::month_day_last(std::chrono::month(static_cast<unsigned>(wanted.month)))};
    const int days = static_cast<int>(static_cast<unsigned>(last.day()));
    const int weekday = static_cast<int>(std::chrono::weekday(std::chrono::sys_days(std::chrono::year(wanted.year) / wanted.month / 1)).c_encoding());
    std::string text = std::string("**") + kNames[wanted.month - 1] + " " + std::to_string(wanted.year) + "**\n\n|", rule = "|";
    for (int i = 0; i < 7; ++i) text += std::string(" ") + kDays[(starts + i) % 7] + " |", rule += " --- |";
    text += "\n" + rule;
    const int before = (weekday - starts + 7) % 7;
    for (int cell = 0; cell < (before + days + 6) / 7 * 7; ++cell) {
        if (cell % 7 == 0) text += "\n|";
        const int day = cell - before + 1;
        text += (day >= 1 && day <= days ? " " + std::to_string(day) : std::string(" ")) + " |";
    }
    return text;
}

// Fills in a page: {date} is today, {Something} the typed words or else that something.
std::string PageOf(std::string page, const std::string& words, std::string& select) {
    if (const std::size_t date = page.find("{date}"); date != std::string::npos) page.replace(date, 6, Today());
    const std::size_t open = page.find('{'), close = page.find('}', open);
    if (open == std::string::npos || close == std::string::npos) return page;
    const std::string otherwise = page.substr(open + 1, close - open - 1);
    page.replace(open, close - open + 1, words.empty() ? otherwise : words);
    if (words.empty()) select = otherwise;
    else if (const std::size_t gap = page.find('['); gap != std::string::npos && page.find(']', gap) != std::string::npos) {
        select = page.substr(gap, page.find(']', gap) - gap + 1);
        if (select == "[ ]") select.clear();
    }
    return page;
}

struct Written {
    std::string mdp;
    std::string select;
    std::wstring detail;
    bool block = true;
    bool onlyMdp = false; // Elsewhere not even nearly the same.
};

Written Write(const Element& element, const std::string& words, bool turned) {
    Written out;
    const auto text = [&](const char* otherwise) { return words.empty() ? out.select = otherwise : words; };
    const auto list = [&](const auto& mark) {
        std::vector<std::string> items = Items(words);
        std::optional<int> count = items.size() == 1 ? Number(LowerAscii(Tokens(items[0])[0])) : std::nullopt;
        if (count && Tokens(items[0]).size() > 1 && !LowerAscii(Tokens(items[0])[1]).starts_with("item")) count.reset();
        if (items.empty() || count) {
            items.clear();
            for (int i = 1; i <= std::clamp(count.value_or(3), 1, kMostItems); ++i) items.push_back("Item " + std::to_string(i));
            out.select = items[0];
            if (count) out.detail = Counted(items.size(), L"item");
        } else out.detail = Counted(items.size(), L"item") + L": " + platform::ToWide(Shortened(items));
        for (std::size_t i = 0; i < items.size(); ++i) out.mdp.append(i ? "\n" : "").append(mark(i)).append(items[i]);
    };
    switch (element.make) {
    case Make::Table: {
        Grid grid = GridOf(words);
        if (turned) std::swap(grid.columns, grid.rows), grid.columns = std::min(grid.columns, kMostColumns);
        std::string head = "|", rule = "|", row = "|";
        for (int i = 0; i < grid.columns; ++i) {
            const std::string name = i < static_cast<int>(grid.heads.size()) ? grid.heads[static_cast<std::size_t>(i)] : "Column " + std::to_string(i + 1);
            head += " " + Escaped(name, "|") + " |", rule += " --- |", row += "  |";
        }
        out.mdp = head + "\n" + rule;
        for (int i = 0; i < grid.rows; ++i) out.mdp += "\n" + row;
        if (grid.heads.empty()) out.select = "Column 1";
        if (!words.empty()) out.detail = (grid.heads.empty() ? Counted(static_cast<std::size_t>(grid.columns), L"column") : platform::ToWide(Shortened(grid.heads))) + L", " + Counted(static_cast<std::size_t>(grid.rows), L"row") + L" below the titles";
        break;
    }
    case Make::Bullets: list([](std::size_t) { return std::string("- "); }); break;
    case Make::Numbers: list([](std::size_t i) { return std::to_string(i + 1) + ". "; }); break;
    case Make::Tasks: list([](std::size_t) { return std::string("- [ ] "); }); break;
    case Make::Heading: {
        int level = element.open[0] ? element.open[0] - '0' : 1;
        std::string title = words;
        if (const auto tokens = Tokens(words); !tokens.empty() && tokens[0].size() == 1 && tokens[0][0] >= '1' && tokens[0][0] <= '6') {
            level = tokens[0][0] - '0';
            title = convert::Trim(std::string_view(words).substr(words.find(tokens[0]) + 1));
        }
        if (title.empty()) title = out.select = "Heading";
        out.mdp = std::string(static_cast<std::size_t>(level), '#') + " " + title;
        break;
    }
    case Make::Quote: out.mdp = "> " + text("Words of someone else"); break;
    case Make::Note: out.mdp = std::string("> [!") + element.open + "]\n> " + text("Text"); break;
    case Make::Code: {
        const std::string language = LowerAscii(words);
        out.select = "Your code";
        out.mdp = "```" + language + "\nYour code\n```";
        break;
    }
    case Make::Link:
    case Make::Image: {
        const bool picture = element.make == Make::Image;
        const Target target = TargetOf(words, picture);
        const std::string address = target.address.empty() ? "https://address" : target.address;
        const std::string says = !target.words.empty() ? target.words : picture ? "description" : target.address.empty() ? "text" : target.address;
        out.select = target.address.empty() ? address : target.words.empty() ? says : "";
        out.mdp = std::string(picture ? "!" : "") + "[" + Escaped(says, "[]\\") + "](" + address + ")";
        out.block = picture;
        if (!words.empty()) out.detail = target.address.empty() ? L"\"" + platform::ToWide(says) + L"\"; the address comes next" : L"\"" + platform::ToWide(says) + L"\" " + (picture ? L"from " : L"to ") + platform::ToWide(address);
        break;
    }
    case Make::Spoiler: {
        const std::size_t colon = words.find(':');
        std::string title(convert::Trim(std::string_view(words).substr(0, colon))), hidden(colon == std::string::npos ? "" : convert::Trim(std::string_view(words).substr(colon + 1)));
        if (hidden.empty()) hidden = out.select = "Hidden words";
        if (title.empty()) title = out.select = "Click to see";
        for (std::size_t at = 0; (at = title.find_first_of("<&", at)) != std::string::npos; at += 4) title.replace(at, 1, title[at] == '<' ? "&lt;" : "&amp;");
        out.mdp = "<details>\n<summary>" + title + "</summary>\n\n" + hidden + "\n\n</details>";
        if (!words.empty()) out.detail = L"\"" + platform::ToWide(title) + L"\" opens it";
        break;
    }
    case Make::Rule: out.mdp = "---"; break;
    case Make::Date:
        out.mdp = Today();
        out.detail = platform::ToWide(out.mdp);
        out.block = false;
        break;
    case Make::Formula: out.mdp = "$$\n" + text("a^2 + b^2 = c^2") + "\n$$", out.onlyMdp = true; break;
    case Make::Diagram: {
        std::vector<std::string> steps = Items(words);
        if (steps.empty()) steps = {"Start", "Work", "Done"}, out.select = "Start";
        else out.detail = Counted(steps.size(), L"box") + L", with arrows between";
        if (steps.size() != 1 && !words.empty()) out.detail = std::to_wstring(steps.size()) + L" boxes, with arrows between";
        out.mdp = "```mermaid\nflowchart LR";
        for (std::size_t i = 0; i < steps.size(); ++i) {
            std::string label = steps[i];
            for (std::size_t at = 0; (at = label.find('"', at)) != std::string::npos; at += 6) label.replace(at, 1, "#quot;");
            out.mdp += "\n    " + (i ? "s" + std::to_string(i) + " --> " : std::string()) + "s" + std::to_string(i + 1) + "[\"" + label + "\"]";
        }
        out.mdp += "\n```";
        out.onlyMdp = true;
        break;
    }
    case Make::Chart: {
        std::vector<std::string> slices = Items(words);
        if (slices.empty()) slices = {"First 60", "Second 40"}, out.select = "First";
        out.mdp = "```mermaid\npie";
        std::size_t good = 0;
        for (std::string slice : slices) { // "Rent 60%"
            while (slice.ends_with('%') || slice.ends_with(' ')) slice.pop_back();
            const std::size_t digits = slice.find_last_not_of("0123456789.") + 1;
            std::string label(convert::Trim(std::string_view(slice).substr(0, digits))), size = slice.substr(digits);
            while (label.ends_with(':') || label.ends_with(' ')) label.pop_back();
            std::erase(label, '"');
            const bool number = !size.empty() && size[0] != '.' && size.back() != '.' && std::ranges::count(size, '.') <= 1 && size.find_first_of("123456789") != std::string::npos;
            if (label.empty()) label = "Part " + std::to_string(good + 1);
            out.mdp += "\n    \"" + label + "\" : " + (number ? size : "1");
            ++good;
        }
        out.mdp += "\n```";
        if (!words.empty()) out.detail = Counted(good, L"slice");
        out.onlyMdp = true;
        break;
    }
    case Make::Marks: out.block = false; break;
    case Make::Keys: {
        std::string rest = words.empty() ? "Ctrl+S" : words;
        if (words.empty()) out.select = "Ctrl";
        for (std::size_t at = 0; at <= rest.size();) {
            const std::size_t end = std::min(rest.find('+', at + 1), rest.size()); // "Ctrl++" ends with the key +.
            const std::string key(convert::Trim(std::string_view(rest).substr(at, end - at)));
            if (!key.empty()) out.mdp += (out.mdp.empty() ? "<kbd>" : "+<kbd>") + convert::EscapeHtml(key) + "</kbd>";
            at = end + 1;
        }
        out.block = false;
        break;
    }
    case Make::Progress: {
        std::vector<std::string> tokens = Tokens(words);
        double percent = 50;
        std::string label;
        bool found = false;
        for (std::string token : tokens) {
            if (token.ends_with('%')) token.pop_back();
            if (!found && !token.empty() && token.size() <= 3 && token.find_first_not_of("0123456789") == std::string::npos) {
                percent = std::min(100, std::stoi(token));
                found = true;
            } else if (!token.empty()) label.append(label.empty() ? "" : " ").append(token);
        }
        const std::string size = std::to_string(static_cast<int>(percent)), width = std::to_string(static_cast<int>(percent * 3.8)), shown = convert::EscapeHtml(label.empty() ? "Done" : label);
        std::string alt = (label.empty() ? "Done" : label) + ": " + size + "%";
        std::erase_if(alt, [](char c) { return c == '"' || c == '`' || c == '\\'; });
        out.mdp = "```mdp-svg alt=\"" + alt + "\" width=400\n<svg viewBox=\"0 0 400 44\" font-family=\"sans-serif\" font-size=\"14\">\n"
                  "<text x=\"10\" y=\"15\" fill=\"#6e7781\">" + shown + "</text>\n<text x=\"390\" y=\"15\" text-anchor=\"end\" fill=\"#6e7781\">" + size + "%</text>\n"
                  "<rect x=\"10\" y=\"24\" width=\"380\" height=\"12\" rx=\"6\" fill=\"#6e7781\" opacity=\"0.25\"/>\n"
                  "<rect x=\"10\" y=\"24\" width=\"" + width + "\" height=\"12\" rx=\"6\" fill=\"#2da44e\"><animate attributeName=\"width\" from=\"0\" to=\"" + width + "\" dur=\"1s\"/></rect>\n"
                  "</svg>\n```";
        out.detail = platform::ToWide(alt) + L", and it fills up when the page opens";
        out.onlyMdp = true;
        break;
    }
    case Make::Calendar: {
        const auto month = MonthOf(words);
        if (month) out.mdp = CalendarOf(*month), out.detail = platform::ToWide(out.mdp.substr(2, out.mdp.find("**", 2) - 2));
        break;
    }
    case Make::Timeline: {
        std::vector<std::string> events = Items(words);
        if (events.empty()) events = {"2025 Start", "2026 Halfway", "2027 Done"}, out.select = "Start";
        else out.detail = std::to_wstring(events.size()) + (events.size() == 1 ? L" event" : L" events");
        out.mdp = "```mermaid\ntimeline";
        for (std::string event : events) {
            std::ranges::replace(event, ':', ' '); // It has a meaning here.
            const std::size_t space = event.find(' ');
            out.mdp += "\n    " + event.substr(0, space) + (space == std::string::npos ? "" : " : " + std::string(convert::Trim(std::string_view(event).substr(space))));
        }
        out.mdp += "\n```";
        out.onlyMdp = true;
        break;
    }
    case Make::Page:
        out.mdp = PageOf(element.open, words, out.select);
        out.detail = words.empty() ? L"A page to fill in" : L"\"" + platform::ToWide(words) + L"\", a page to fill in";
        break;
    }
    return out;
}

} // namespace

std::vector<QuickRequest> UnderstandQuick(std::wstring_view typed, bool all) {
    std::vector<QuickRequest> found;
    const std::vector<std::wstring> tokens = Tokens(std::wstring(typed.substr(0, 4000)));
    if (tokens.empty()) {
        for (std::size_t i = 0; all && i < std::size(kElements); ++i) {
            if (kElements[i].listed) found.push_back({i});
        }
        return found;
    }
    const auto add = [&](const std::vector<Meaning>& meanings, const Language* language) {
        // Its name is a command's; what only sounds like it would be in the way.
        if (!all && !language && !meanings.empty() && meanings[0].words.empty() && kElements[meanings[0].element].inDeck) return;
        for (const Meaning& each : meanings) {
            if (!all && !language && each.words.empty() && kElements[each.element].inDeck) continue;
            QuickRequest request{each.element, each.words, language != nullptr, language ? language->format : std::nullopt};
            if (std::ranges::find(found, request) != found.end()) continue;
            found.push_back(request);
            if (kElements[each.element].make != Make::Table) continue;
            const Grid grid = GridOf(platform::ToUtf8(each.words));
            if (!grid.pair || grid.rows == grid.columns || !grid.heads.empty() || grid.rows > kMostColumns) continue;
            request.turned = true;
            found.push_back(request);
        }
    };
    const Wanted wanted = LanguageAtEnd(tokens);
    const std::vector<Meaning> literally = Elements(tokens);
    if (!wanted.languages.empty()) {
        const std::vector<Meaning> meanings = Elements({tokens.begin(), tokens.begin() + static_cast<std::ptrdiff_t>(wanted.at)});
        for (const Language* each : wanted.languages) {
            // Many languages of one thing, not everything in each of them.
            if (wanted.languages.size() == 1 || meanings.empty()) add(meanings, each);
            else add({meanings[0]}, each);
        }
    }
    add(literally, nullptr); // "heading Made in Hungary"
    return found;
}

std::optional<QuickMade> MakeQuick(const QuickRequest& request, const QuickPlace& place) {
    const Element& element = kElements[request.element];
    if (place.plain && !request.named) return std::nullopt;
    const std::optional<Format> language = request.named ? request.language : place.language;
    const Language* const known = LanguageOf(language);
    if (!known) return std::nullopt;
    const std::string words = platform::ToUtf8(request.words);
    const Written written = Write(element, words, request.turned);

    QuickMade made;
    made.name = std::wstring(element.name) + (request.named ? std::wstring(L" in ") + known->name : L"");
    made.detail = !written.detail.empty() ? written.detail : !request.words.empty() ? L"\"" + request.words + L"\"" : *element.hint ? std::wstring(L"try:  ") + element.hint : std::wstring(L"Between two parts");
    made.icon = element.icon;
    made.block = written.block;
    made.select = written.select;
    const auto impossible = [&]() -> std::optional<QuickMade> {
        made.text = made.open = made.close = {};
        made.detail = std::wstring(known->name) + L" has no such thing";
        return made;
    };
    if (element.make == Make::Marks) {
        constexpr const char* kWords = "your words";
        std::string open = element.open, close = element.close;
        if (language) {
            const auto marks = convert::MarksIn(*language, open, close);
            if (!marks) return impossible();
            open = marks->open, close = marks->close;
        }
        if (words.empty()) {
            made.open = open, made.close = close, made.select = kWords;
            made.text = open + kWords + close;
        } else if (!language) made.text = open + words + close;
        else if (const auto said = convert::WordsIn(*language, element.open + words + element.close)) made.text = *said;
        else return impossible();
    } else if (!language) made.text = written.mdp;
    else if (written.onlyMdp) return impossible();
    else {
        convert::Converted nearest = convert::NearestIn(*language, written.mdp, made.block);
        if (nearest.text.empty() || (element.make == Make::Spoiler && !nearest.simplified.empty())) return impossible();
        made.text = std::move(nearest.text);
        if (made.text.find(made.select) == std::string::npos) made.select.clear(); // It was left out.
        if (!nearest.simplified.empty()) { // The hint would hide what matters now.
            made.detail = std::wstring(known->name) + L": " + platform::ToWide(nearest.simplified[0]);
        }
    }
    if (made.text.empty()) return std::nullopt;
    if (language == place.language && !place.plain) return made;
    // Another language than the document's own.
    const bool shown = !place.plain && !place.language && (language == Format::Html || place.mixes);
    if (shown && made.block && known->fence[0]) made.text = std::string("```") + known->fence + "\n" + made.text + "\n```";
    if (!shown) made.detail += L"  (this document shows it as text)";
    return made;
}

std::wstring NextQuickLanguage(std::wstring_view typed) {
    const std::vector<std::wstring> tokens = Tokens(std::wstring(typed));
    const Wanted wanted = LanguageAtEnd(tokens);
    const std::size_t end = wanted.exact ? wanted.at : tokens.size();
    const std::vector<std::wstring> words(tokens.begin(), tokens.begin() + static_cast<std::ptrdiff_t>(end));
    if (Elements(words).empty()) return std::wstring(typed);
    const std::size_t next = wanted.exact ? static_cast<std::size_t>(wanted.languages[0] - kLanguages) + 1 : 0;
    return Joined(words, 0, words.size()) + (next < std::size(kLanguages) ? std::wstring(L" in ") + kLanguages[next].name : L"");
}

} // namespace mdpp::ui
