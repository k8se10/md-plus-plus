// What the lessons teach. Every text is for someone who has never written any of it.
// tests/lessons_test.cpp checks that each answer works, and that nothing is done before.
#include "lessons.h"

namespace mdpp::learn {
namespace {

Need Has(const char* what, int count = 1, const char* words = "") { return {Need::Kind::Element, what, words, count}; }
Need Looks(const char* style) { return {Need::Kind::Look, style, ""}; }
Need Styles(const char* selector, const char* property) { return {Need::Kind::Rule, selector, property}; }
Need Draws(const char* what, int count = 1) { return {Need::Kind::Drawn, what, "", count}; }
Need Fenced(const char* kind, const char* pattern) { return {Need::Kind::Fence, kind, pattern}; }
Need Says(const char* pattern) { return {Need::Kind::Source, pattern, ""}; }
Need Value(const char* path, const char* value = "") { return {Need::Kind::Value, path, value}; }
Need Finds(const char* all) { return {Need::Kind::Finds, all, ""}; }

std::vector<Task> MarkdownPlusTasks() {
    return {
        {"Give a word a colour", "On an empty line, type / then red Hello. Press Enter, and MD++ writes it for you.", "/red Hello", "",
         "<!--mdp color=#d1242f-->Hello<!--/mdp-->", {Looks("color")}, "The / has to be the first thing on its line. A small list opens; press Enter there."},
        {"Make a box that warns", "Two lines that start with > make a box. The first one says which kind: NOTE, TIP or WARNING.", "> [!WARNING]\n> The plate is hot", "",
         "> [!WARNING]\n> The plate is hot", {Says(R"((^|\n)> ?\[!(NOTE|TIP|WARNING|IMPORTANT|CAUTION)\] *\n> *\S)")}, "The kind is in capitals, with ! before it and [ ] around it."},
        {"Hide the answer", "Words that show after a click. Type / then hidden, a title, a colon and what to hide.", "/hidden Who did it: The cat", "",
         "<details>\n<summary>Who did it</summary>\n\nThe cat\n\n</details>", {Has("details summary")}, "Start on an empty line with / and the word hidden."},
        {"Borrow from another language", "Markdown Plus understands other languages in the middle of a line. This is how a forum writes bold.", "Half forum, [b]half wiki[/b]", "",
         "Half forum, [b]half wiki[/b]", {Has("strong"), Says(R"(\[b\])")}, "Put [b] before the words and [/b] after them."},
        {"Draw something", "A drawing is text too, right inside your page. Find gray and write orange there instead.", "fill=\"orange\"",
         "# My drawing\n\n```mdp-svg\n<svg viewBox=\"0 0 200 80\">\n<circle cx=\"100\" cy=\"40\" r=\"30\" fill=\"gray\"/>\n</svg>\n```\n",
         "# My drawing\n\n```mdp-svg\n<svg viewBox=\"0 0 200 80\">\n<circle cx=\"100\" cy=\"40\" r=\"30\" fill=\"orange\"/>\n</svg>\n```\n",
         {Fenced("mdp-svg", R"re(<circle[^>]*fill="(?!gray")[^"]+"[^>]*/>)re")}, "Only change the word gray. The quotes stay."},
        {"Now on your own", "A clean page. Write your own: a title with # before it, and below it one coloured word.", "",
         "\n", "# My day\n\nIt was <!--mdp color=#1a7f37-->green<!--/mdp-->.\n", {Has("h1"), Looks("color")}, "A # and a space make a title. /green and a word make the colour."},
    };
}

std::vector<Task> MarkdownTasks() {
    return {
        {"A title", "Type a #, a space, and any title you like.", "# My first page", "", "# My first page", {Has("h1")}, "The space after the # matters."},
        {"Bold words", "Put two stars before and after a word to make it bold.", "This is **important**.", "", "This is **important**.", {Has("strong")}, "Two stars on each side, and none of them next to a space on the inside."},
        {"Slanted words", "One star on each side makes words slanted.", "This is *quite* nice.", "", "This is *quite* nice.", {Has("em")}, "Only one star this time."},
        {"A list", "Start each line with a - and a space. Make at least two.", "- Milk\n- Eggs", "", "- Milk\n- Eggs", {Has("ul li", 2)}, "One thing per line, each with its own - and a space."},
        {"A link", "The words go in [ ], the address right behind them in ( ).", "[Our website](https://example.org)", "", "[Our website](https://example.org)", {Has("a[href]")}, "No space between ] and (."},
        {"A checklist", "Like a list, with [ ] for an empty box and [x] for a ticked one. Make one of each.", "- [x] Learn lists\n- [ ] Tell a friend", "", "- [x] Learn lists\n- [ ] Tell a friend",
         {Has("input[type=checkbox]", 2), Has("input[checked]")}, "There is a space inside the empty box, and one after each box."},
        {"A table", "Put | between the columns. The line of --- below the titles is what makes it a table.", "| Name | Price |\n| --- | --- |\n| Tea | 2 |", "", "| Name | Price |\n| --- | --- |\n| Tea | 2 |",
         {Has("table th", 2), Has("table td")}, "Every line needs the same number of |, and the second line is only dashes."},
        {"Now on your own", "Write a short page: a title, a sentence with something bold in it, and a list of two things.", "", "\n", "# Saturday\n\nWe are **going out**.\n\n- Lunch\n- Cinema\n",
         {Has("h1"), Has("strong"), Has("ul li", 2)}, "# for the title, ** around the bold words, - before each thing."},
    };
}

std::vector<Task> HtmlTasks() {
    return {
        {"A heading", "HTML puts words between a pair of tags. <h1> opens a big heading and </h1> closes it.", "<h1>Hello!</h1>", "", "<h1>Hello!</h1>", {Has("h1")}, "The closing tag has a / in it."},
        {"A paragraph", "<p> is a paragraph. Inside it, <strong> makes words bold.", "<p>I write <strong>HTML</strong> now.</p>", "", "<p>I write <strong>HTML</strong> now.</p>", {Has("p strong")}, "Close <strong> before you close <p>."},
        {"A link", "A tag can carry more information. href says where the link goes.", "<a href=\"https://example.org\">Visit us</a>", "", "<a href=\"https://example.org\">Visit us</a>", {Has("a[href]")}, "The address is in quotes, and the words come between <a ...> and </a>."},
        {"A list", "<ul> is the list, and each <li> is one thing in it. Make two.", "<ul>\n  <li>Tea</li>\n  <li>Cake</li>\n</ul>", "", "<ul>\n  <li>Tea</li>\n  <li>Cake</li>\n</ul>", {Has("ul li", 2)}, "Everything is inside the <ul>, and each <li> has its own </li>."},
        {"A table", "<tr> is a row. In it, <th> is a title and <td> a normal cell.", "<table>\n  <tr><th>Drink</th><th>Price</th></tr>\n  <tr><td>Tea</td><td>2</td></tr>\n</table>", "", "<table>\n  <tr><th>Drink</th><th>Price</th></tr>\n  <tr><td>Tea</td><td>2</td></tr>\n</table>",
         {Has("table tr th"), Has("table tr td")}, "Rows are inside the table, and cells inside the rows."},
        {"Repair this one", "The link does not work: its closing tag is missing, so everything after it is a link too. Add it after the word here.", "</a>",
         "<p>Click <a href=\"https://example.org\">here to read more.</p>\n<p>This should be plain.</p>\n", "<p>Click <a href=\"https://example.org\">here</a> to read more.</p>\n<p>This should be plain.</p>\n",
         {Says(R"(here\s*</a>)"), Has("p", 2)}, "Write </a> right behind the word here."},
        {"Now on your own", "Make a small page: a heading, a paragraph, and a link in it.", "", "<!-- Your page goes below this line -->\n", "<h1>My page</h1>\n<p>I like <a href=\"https://example.org\">this place</a>.</p>\n", {Has("h1"), Has("p a[href]")}, "Put the <a> between <p> and </p>."},
    };
}

constexpr const char* kCard = "<div class=\"card\">\n<h1>Tea house</h1>\n<p>Open every day.</p>\n</div>\n";
std::string Sheet(const char* rules) { return std::string("<style>\n") + rules + "</style>\n\n" + kCard; }

std::vector<Task> CssTasks() {
    return {
        {"Colour the heading", "CSS says how a page looks. Name the part, then say what it gets, between { }. Write this between the <style> lines.", "h1 { color: teal; }", Sheet("\n"), Sheet("h1 { color: teal; }\n"), {Styles("h1", "color")}, "A : after color, and a ; at the end."},
        {"Give the card a background", "A dot means a name you gave: .card is everything with class=\"card\". Add this on a new line below.", ".card { background: beige; }", Sheet("h1 { color: teal; }\n\n"), Sheet("h1 { color: teal; }\n.card { background: beige; }\n"), {Styles(".card", "background")}, "Do not forget the dot before card."},
        {"Room to breathe", "padding is the room inside, border-radius rounds the corners. Add both to .card.", "padding: 20px;\nborder-radius: 12px;", Sheet("h1 { color: teal; }\n.card {\n  background: beige;\n\n}\n"),
         Sheet("h1 { color: teal; }\n.card {\n  background: beige;\n  padding: 20px;\n  border-radius: 12px;\n}\n"), {Styles(".card", "padding"), Styles(".card", "border-radius")}, "Both go before the closing }, each with a ; at the end."},
        {"React to the mouse", ":hover is what something looks like while the mouse is on it. Add this rule, then move over the card.", ".card:hover { background: gold; }", Sheet("h1 { color: teal; }\n.card { background: beige; padding: 20px; }\n\n"),
         Sheet("h1 { color: teal; }\n.card { background: beige; padding: 20px; }\n.card:hover { background: gold; }\n"), {Styles(".card:hover", "background")}, "No space between .card and :hover."},
        {"Now on your own", "Change how the paragraph looks. p is its name. Give it a color and a font-size.", "", Sheet(".card { background: beige; padding: 20px; }\n\n"), Sheet(".card { background: beige; padding: 20px; }\np { color: maroon; font-size: 20px; }\n"), {Styles("p", "color"), Styles("p", "font-size")}, "p { color: ...; font-size: 20px; }"},
    };
}

std::string Svg(const char* inside) { return std::string("```mdp-svg width=360\n<svg viewBox=\"0 0 200 100\">\n") + inside + "</svg>\n```\n"; }

std::vector<Task> SvgTasks() {
    return {
        {"A circle", "cx and cy say where the middle is, r how big it is. The page is 200 wide and 100 high. Write this between the <svg> lines.", "<circle cx=\"100\" cy=\"50\" r=\"30\" fill=\"gold\"/>", Svg("\n"), Svg("<circle cx=\"100\" cy=\"50\" r=\"30\" fill=\"gold\"/>\n"), {Draws("circle[r]")}, "Every value is in quotes, and the tag ends with />."},
        {"Something behind it", "What comes first lies at the back. Put a box above the circle's line. x and y are its top left corner.", "<rect x=\"0\" y=\"0\" width=\"200\" height=\"100\" fill=\"navy\"/>",
         Svg("\n<circle cx=\"100\" cy=\"50\" r=\"30\" fill=\"gold\"/>\n"), Svg("<rect x=\"0\" y=\"0\" width=\"200\" height=\"100\" fill=\"navy\"/>\n<circle cx=\"100\" cy=\"50\" r=\"30\" fill=\"gold\"/>\n"), {Draws("rect[width]"), Draws("circle"), Says(R"(<rect[\s\S]*<circle)")}, "The <rect .../> goes on the empty line above the circle."},
        {"Words", "text needs a place as well. text-anchor=\"middle\" puts its middle there.", "<text x=\"100\" y=\"92\" text-anchor=\"middle\" fill=\"white\">Moon</text>",
         Svg("<rect width=\"200\" height=\"100\" fill=\"navy\"/>\n<circle cx=\"100\" cy=\"45\" r=\"30\" fill=\"gold\"/>\n\n"), Svg("<rect width=\"200\" height=\"100\" fill=\"navy\"/>\n<circle cx=\"100\" cy=\"45\" r=\"30\" fill=\"gold\"/>\n<text x=\"100\" y=\"92\" text-anchor=\"middle\" fill=\"white\">Moon</text>\n"), {Draws("text[x]")}, "The words go between <text ...> and </text>."},
        {"Make it move", "animate changes one value over time. Put it inside the circle, between <circle ...> and </circle>.", "<animate attributeName=\"cx\" values=\"40;160;40\" dur=\"4s\" repeatCount=\"indefinite\"/>",
         Svg("<rect width=\"200\" height=\"100\" fill=\"navy\"/>\n<circle cx=\"100\" cy=\"50\" r=\"20\" fill=\"gold\">\n\n</circle>\n"), Svg("<rect width=\"200\" height=\"100\" fill=\"navy\"/>\n<circle cx=\"100\" cy=\"50\" r=\"20\" fill=\"gold\">\n<animate attributeName=\"cx\" values=\"40;160;40\" dur=\"4s\" repeatCount=\"indefinite\"/>\n</circle>\n"),
         {Draws("circle animate[values]")}, "attributeName has a big N, repeatCount a big C."},
        {"Now on your own", "Draw a face: one big circle and two small ones for the eyes.", "", Svg("\n"), Svg("<circle cx=\"100\" cy=\"50\" r=\"40\" fill=\"gold\"/>\n<circle cx=\"85\" cy=\"40\" r=\"5\" fill=\"black\"/>\n<circle cx=\"115\" cy=\"40\" r=\"5\" fill=\"black\"/>\n"), {Draws("circle[r]", 3)}, "Three <circle .../> lines. The eyes come after the face, or they are hidden behind it."},
    };
}

std::vector<Task> BBCodeTasks() {
    return {
        {"Bold words", "Forums use tags in square brackets: [b] switches bold on, [/b] switches it off.", "This is [b]important[/b].", "", "This is [b]important[/b].", {Has("strong")}, "The closing one has a / in it."},
        {"Colour", "Some tags say more after an =.", "[color=red]Read this first[/color]", "", "[color=red]Read this first[/color]", {Looks("color")}, "It is spelled color, the American way."},
        {"A link", "The address goes in the opening tag, the words between the tags.", "[url=https://example.org]Our website[/url]", "", "[url=https://example.org]Our website[/url]", {Has("a[href]")}, "Close it with [/url]."},
        {"A list", "[list] goes around it, and each thing starts with [*].", "[list]\n[*]Milk\n[*]Eggs\n[/list]", "", "[list]\n[*]Milk\n[*]Eggs\n[/list]", {Has("ul li", 2)}, "[*] is the only one that needs no closing tag."},
        {"Quote someone", "Answers in a forum often begin with what the other person wrote.", "[quote]Does this work?[/quote]\nYes!", "", "[quote]Does this work?[/quote]\nYes!", {Has("blockquote")}, "[quote] before, [/quote] after."},
        {"Now on your own", "Write a post: something bold, a link, and a list of two things.", "", "\n", "[b]Hello all![/b]\n\nI found [url=https://example.org]this[/url]. It has\n[list]\n[*]pictures\n[*]stories\n[/list]\n", {Has("strong"), Has("a[href]"), Has("ul li", 2)}, "[b], [url=...] and [list] with [*]."},
    };
}

std::vector<Task> MediaWikiTasks() {
    return {
        {"A section", "Wikipedia and many other wikis write headings between two = on each side.", "== History ==", "", "== History ==", {Has("h2")}, "The same number of = on both sides."},
        {"Bold words", "Three ' on each side make words bold. That is the straight one, not a double quote.", "The '''tea house''' opened in 1920.", "", "The '''tea house''' opened in 1920.", {Has("strong")}, "Three single ' signs in a row."},
        {"Slanted words", "Two ' on each side make words slanted.", "It is ''very'' old.", "", "It is ''very'' old.", {Has("em")}, "Two single ' signs, not one \"."},
        {"A link to another site", "One [ ], with the address first, then a space, then the words.", "[https://example.org the website]", "", "[https://example.org the website]", {Has("a[href]", 1, "website")}, "Only one [ for other sites. Two are for pages of the same wiki."},
        {"A list", "Each line starts with a *.", "* Green tea\n* Black tea", "", "* Green tea\n* Black tea", {Has("ul li", 2)}, "The * is the very first thing on the line."},
        {"Now on your own", "Write a short article: a section, a sentence with something bold in it, and a list of two things.", "", "\n", "== Tea ==\n\n'''Tea''' is a drink.\n\n* Green\n* Black\n", {Has("h2"), Has("strong"), Has("ul li", 2)}, "== == for the section, ''' ''' for bold, * for the list."},
    };
}

std::vector<Task> TextileTasks() {
    return {
        {"A heading", "h1 and a dot, then a space and the title. h2. makes a smaller one.", "h1. My project", "", "h1. My project", {Has("h1")}, "There is a dot after h1, then a space."},
        {"Bold words", "One star on each side. Redmine uses this.", "This is *important*.", "", "This is *important*.", {Has("strong")}, "One star, not two as in Markdown."},
        {"A link", "The words in quotes, a colon, and the address, without spaces between.", "\"Our website\":https://example.org", "", "\"Our website\":https://example.org", {Has("a[href]")}, "The : is right behind the closing quote."},
        {"A list with numbers", "Each line starts with a # and a space. MD++ counts for you.", "# Open it\n# Read it", "", "# Open it\n# Read it", {Has("ol li", 2)}, "In Textile the # is for numbers, not for titles."},
        {"A table", "| between the cells. A cell that starts with _. is a title.", "|_. Name |_. Price |\n| Tea | 2 |", "", "|_. Name |_. Price |\n| Tea | 2 |", {Has("table th", 2), Has("table td")}, "The title cells begin with |_. and a space."},
        {"Now on your own", "Write a note: a heading, something bold, and a list with numbers.", "", "\n", "h1. Plan\n\nWe do this *today*.\n\n# Buy tea\n# Drink it\n", {Has("h1"), Has("strong"), Has("ol li", 2)}, "h1. for the heading, * * for bold, # for each step."},
    };
}

std::vector<Task> ReStructuredTextTasks() {
    return {
        {"A title", "The title is underlined with = signs, at least as long as the title itself.", "My project\n==========", "", "My project\n==========", {Has("h1")}, "Count the = signs: not fewer than letters in the title."},
        {"Bold words", "Two stars on each side.", "This is **important**.", "", "This is **important**.", {Has("strong")}, "Two stars on each side, with a space or a dot outside."},
        {"A link", "Backticks around it, the address in < >, and a _ at the end.", "`Our website <https://example.org>`_", "", "`Our website <https://example.org>`_", {Has("a[href]")}, "The backtick is usually left of the 1 key. The _ comes after the last one."},
        {"A list", "A - and a space before each thing.", "- Milk\n- Eggs", "", "- Milk\n- Eggs", {Has("ul li", 2)}, "Leave an empty line above the list."},
        {"Show code", "Two colons, an empty line, and then the code, moved in a little.", "Run this::\n\n    print(\"tea\")", "", "Run this::\n\n    print(\"tea\")", {Has("pre")}, "The code line needs spaces at its start."},
        {"Now on your own", "Write a page: a title, something bold, and a list of two things.", "", "\n", "Tea\n===\n\nTea is **good**.\n\n- Green\n- Black\n", {Has("h1"), Has("strong"), Has("ul li", 2)}, "Underline the title with =, put ** around the bold words."},
    };
}

std::string Mermaid(const char* inside) { return std::string("```mermaid\n") + inside + "```\n"; }

std::vector<Task> DiagramTasks() {
    return {
        {"Two boxes", "GitHub and others draw it from these words; MD++ shows only the words for now. A box has a short name and, in [ ], what it says. Write this below flowchart LR.", "a[Order] --> b[Pack]", Mermaid("flowchart LR\n\n"), Mermaid("flowchart LR\na[Order] --> b[Pack]\n"), {Fenced("mermaid", R"(\w+\[[^\]\n]+\] *--> *\w+\[[^\]\n]+\])")}, "Two dashes and a > make the arrow."},
        {"One more", "Use a name again and the arrow goes on from that box.", "b --> c[Send]", Mermaid("flowchart LR\na[Order] --> b[Pack]\n\n"), Mermaid("flowchart LR\na[Order] --> b[Pack]\nb --> c[Send]\n"), {Fenced("mermaid", R"(\bb *--> *(?!b\b)\w+)")}, "Start with b, the name of the Pack box."},
        {"A question", "{ } makes a diamond. Words between | | stand on the arrow.", "b --> d{Paid?}\nd -->|yes| c[Send]", Mermaid("flowchart LR\na[Order] --> b[Pack]\n\n"), Mermaid("flowchart LR\na[Order] --> b[Pack]\nb --> d{Paid?}\nd -->|yes| c[Send]\n"),
         {Fenced("mermaid", R"(\w+\{[^}\n]+\})"), Fenced("mermaid", R"(--> *\|[^|\n]+\| *\w)")}, "The | | come right after the arrow."},
        {"A pie chart", "Another first word, another picture. Each line is a name in quotes, a colon and a number. Add a third slice.", "\"Fun\" : 15", Mermaid("pie\n\"Rent\" : 60\n\"Food\" : 25\n\n"), Mermaid("pie\n\"Rent\" : 60\n\"Food\" : 25\n\"Fun\" : 15\n"),
         {Fenced("mermaid", R"re(pie[^\n]*(\n+ *"[^"\n]+" *: *[0-9.]+ *){3})re")}, "The quotes and the colon are needed."},
        {"Now on your own", "Draw how you make tea: at least three boxes with arrows.", "", Mermaid("flowchart LR\n\n"), Mermaid("flowchart LR\na[Boil water] --> b[Add tea]\nb --> c[Drink]\n"), {Fenced("mermaid", R"(-->[\s\S]*-->)"), Fenced("mermaid", R"(\][\s\S]*\][\s\S]*\])")}, "a[Boil water] --> b[Add tea], then go on from b."},
    };
}

std::vector<Task> FormulaTasks() {
    return {
        {"A formula in a sentence", "Put a $ before and after it. ^ lifts what follows. GitHub and others draw it; MD++ shows only the text for now.", "The area is $x^2$.", "", "The area is $x^2$.", {Says(R"(\$[^$\n]*\^[^$\n]*\$)")}, "No space right after the first $ or before the last one."},
        {"Low letters", "_ puts what follows lower. If it is more than one letter, put { } around it.", "Water is $H_{2}O$.", "", "Water is $H_{2}O$.", {Says(R"(\$[^$\n]*_[^$\n]*\$)")}, "The _ goes between the letters."},
        {"A fraction", "Words that start with \\ are commands. \\frac wants two { }: top and bottom.", "Half is $\\frac{1}{2}$.", "", "Half is $\\frac{1}{2}$.", {Says(R"(\\frac *\{[^{}]+\} *\{[^{}]+\})")}, "The \\ leans to the left. Both parts need their own { }."},
        {"On a line of its own", "Two $ before and after make it large, in the middle of the page.", "$$\n\\sqrt{a^2 + b^2} = c\n$$", "", "$$\n\\sqrt{a^2 + b^2} = c\n$$", {Says(R"(\$\$[^$]*\\sqrt *\{[^$]+\}[^$]*\$\$)")}, "\\sqrt is the root, with what is below it in { }."},
        {"Now on your own", "Write a large formula with a fraction and something lifted in it.", "", "\n", "$$\nE = \\frac{m v^2}{2}\n$$\n", {Says(R"(\$\$[^$]*\\frac[^$]*\$\$)"), Says(R"(\$\$[^$]*\^[^$]*\$\$)")}, "$$ on both ends, \\frac{ }{ } and a ^ somewhere."},
    };
}

std::vector<Task> JsonTasks() {
    return {
        {"One value", "Programs use JSON to store things. It is a pair of { } with a name, a colon and a value in it. Names and words are in quotes.", "{\n  \"name\": \"Rex\"\n}", "", "{\n  \"name\": \"Rex\"\n}", {Value("name")}, "Straight quotes around both, and a : between them."},
        {"A number", "A comma goes between two values. Numbers have no quotes. Add the age on the empty line.", "\"age\": 4", "{\n  \"name\": \"Rex\"\n\n}\n", "{\n  \"name\": \"Rex\",\n  \"age\": 4\n}\n", {Value("name"), Value("age", "4")}, "The line above needs a comma at its end."},
        {"A list", "[ ] holds several values, with commas between them. Give Rex two toys.", "\"toys\": [\"ball\", \"rope\"]", "{\n  \"name\": \"Rex\",\n\n}\n", "{\n  \"name\": \"Rex\",\n  \"toys\": [\"ball\", \"rope\"]\n}\n", {Value("toys.0"), Value("toys.1")}, "Each toy is in quotes. There is no comma after the last one."},
        {"A box in a box", "A value can be another { }. Add the owner, who has a name too.", "\"owner\": { \"name\": \"Kim\" }", "{\n  \"name\": \"Rex\",\n\n}\n", "{\n  \"name\": \"Rex\",\n  \"owner\": { \"name\": \"Kim\" }\n}\n", {Value("owner.name")}, "Every { needs its own }."},
        {"Repair this one", "Two things are wrong here. The page beside it says in which line to look.", "", "{\n  \"name\": \"Rex\"\n  \"age\": 4,\n  \"good\": true,\n}\n", "{\n  \"name\": \"Rex\",\n  \"age\": 4,\n  \"good\": true\n}\n", {Value("name"), Value("age", "4"), Value("good", "true")}, "One comma is missing, and one is too many."},
        {"Now on your own", "Describe a book: its title, its pages as a number, and a list called tags with two words.", "", "{\n\n}\n", "{\n  \"title\": \"Tea\",\n  \"pages\": 120,\n  \"tags\": [\"drink\", \"leaf\"]\n}\n", {Value("title"), Value("pages"), Value("tags.0"), Value("tags.1")}, "title, pages and tags are the names, each in quotes."},
    };
}

std::vector<Task> YamlTasks() {
    return {
        {"Names and values", "Many tools are set up in YAML. A name, a colon, a space and the value. No quotes needed.", "name: Rex\nage: 4", "", "name: Rex\nage: 4", {Value("name"), Value("age")}, "The space after the : is needed."},
        {"What belongs together", "Lines that start further in belong to the line above. Use two spaces.", "owner:\n  name: Kim", "name: Rex\n\n", "name: Rex\nowner:\n  name: Kim\n", {Value("owner.name")}, "Nothing stands after owner:, and name starts two spaces in."},
        {"A list", "A - and a space before each thing, further in than the name of the list.", "toys:\n  - ball\n  - rope", "name: Rex\n\n", "name: Rex\ntoys:\n  - ball\n  - rope\n", {Value("toys.0"), Value("toys.1")}, "toys: stands alone on its line."},
        {"Repair this one", "The port should belong to server, like the host. The page beside it says what is wrong.", "", "server:\n  host: example.org\n port: 8080\n", "server:\n  host: example.org\n  port: 8080\n", {Value("server.host"), Value("server.port", "8080")}, "host and port have to start at the same place."},
        {"Now on your own", "Describe a shop: a name, and a list called sells with two things.", "", "# Your shop\n", "name: Tea house\nsells:\n  - tea\n  - cake\n", {Value("name"), Value("sells.0"), Value("sells.1")}, "name: and sells: start at the edge, the things further in."},
    };
}

std::vector<Task> IniTasks() {
    return {
        {"A setting", "Older programs and many games keep settings in INI files. A name, =, and the value.", "volume=80", "", "volume=80", {Value("volume")}, "Just = between them."},
        {"A section", "A name in [ ] starts a section. All settings below belong to it.", "[screen]\nwidth=1920", "volume=80\n\n", "volume=80\n\n[screen]\nwidth=1920\n", {Value("screen.width")}, "[screen] is alone on its line, the setting below it."},
        {"A note for people", "A line that starts with ; is for people only. Switch fullscreen off that way: put a ; before it.", "; fullscreen=1", "[screen]\nwidth=1920\nfullscreen=1\n", "[screen]\nwidth=1920\n; fullscreen=1\n", {Value("screen.width"), Says(R"((^|\n)\s*;\s*fullscreen\s*=\s*1)")}, "Leave the line there, with a ; as its first character."},
        {"Now on your own", "Write a section called player with a name and lives in it.", "", "; Your settings\n", "[player]\nname=Kim\nlives=3\n", {Value("player.name"), Value("player.lives")}, "[player], then name=... and lives=... below it."},
    };
}

std::vector<Task> XmlTasks() {
    return {
        {"One element", "XML looks like HTML, but you choose the names. One pair goes around everything.", "<pet>\n  <name>Rex</name>\n</pet>", "", "<pet>\n  <name>Rex</name>\n</pet>", {Value("pet.name")}, "Every <name> needs its </name>."},
        {"More about it", "A value can also stand inside the opening tag, always in quotes. Say what kind of pet it is.", "<pet kind=\"dog\">", "<pet>\n  <name>Rex</name>\n</pet>\n", "<pet kind=\"dog\">\n  <name>Rex</name>\n</pet>\n", {Value("pet@kind")}, "kind=\"dog\" goes between pet and >."},
        {"Several of them", "The same name can come again. Give Rex a second toy.", "<toy>rope</toy>", "<pet>\n  <toy>ball</toy>\n\n</pet>\n", "<pet>\n  <toy>ball</toy>\n  <toy>rope</toy>\n</pet>\n", {Value("pet.toy.0"), Value("pet.toy.1")}, "Inside <pet>, below the first toy."},
        {"Repair this one", "XML is strict: capital letters count, and a & has to be written as &amp;. Two things are wrong.", "&amp;", "<pet>\n  <Name>Rex</name>\n  <likes>balls & ropes</likes>\n</pet>\n", "<pet>\n  <name>Rex</name>\n  <likes>balls &amp; ropes</likes>\n</pet>\n", {Value("pet.name", "\"Rex\""), Value("pet.likes")}, "Name and name are different. Write both small."},
        {"Now on your own", "Describe a book with a title and an author in it.", "", "<!-- Your book -->\n", "<book>\n  <title>Tea</title>\n  <author>Kim</author>\n</book>\n", {Value("book.title"), Value("book.author")}, "<book> goes around <title> and <author>."},
    };
}

std::vector<Task> PatternTasks() {
    return {
        {"Plain letters", "Search with a pattern and you find many things at once. The first line is the pattern; what it finds lights up. Write cat there.", "cat", "dog\ncat, cats and a dog\nconcat\n", "cat\ncat, cats and a dog\nconcat\n", {Finds("cat|cat|cat")}, "Only change the first line."},
        {"Any digit", "\\d is any digit, and + means one or more. Find all the numbers.", "\\d+", "7\nRoom 7, floor 12, 1920\n", "\\d+\nRoom 7, floor 12, 1920\n", {Finds("7|12|1920")}, "The + makes 12 one find, not two."},
        {"One of these", "[ ] means any one of the letters in it. Find gray and grey.", "gr[ae]y", "gray\ngray or grey, but not gruy\n", "gr[ae]y\ngray or grey, but not gruy\n", {Finds("gray|grey")}, "a and e are both inside one [ ]."},
        {"Maybe", "A ? means that what stands before it may be missing. Find both spellings.", "colou?r", "colour\ncolor and colour\n", "colou?r\ncolor and colour\n", {Finds("color|colour")}, "The ? belongs to the u."},
        {"This or that", "| means or. Find both animals.", "cat|dog", "cat\ncat, dog, cow\n", "cat|dog\ncat, dog, cow\n", {Finds("cat|dog")}, "No spaces around the |."},
        {"Exactly so many", "{2} means exactly two of what stands before it. Find the times.", "\\d{2}:\\d{2}", "\\d\nFrom 08:30 to 17:05, room 4\n", "\\d{2}:\\d{2}\nFrom 08:30 to 17:05, room 4\n", {Finds("08:30|17:05")}, "Two digits, a colon, two digits."},
        {"Now on your own", "\\w is any letter or digit. Find both addresses: letters, an @, letters, a dot, letters. A dot is \\. because . alone means anything.", "", "@\nWrite to kim@tea.example or bo@cake.example today\n", "\\w+@\\w+\\.\\w+\nWrite to kim@tea.example or bo@cake.example today\n", {Finds("kim@tea.example|bo@cake.example")}, "\\w+ three times, with @ and \\. between them."},
    };
}

} // namespace

const std::vector<Course>& Courses() {
    static const std::vector<Course> all = {
        {Subject::MarkdownPlus, "mdp", "Markdown Plus", "MD++'s own: colours, boxes, drawings, all in one file", "mdp plus colours", "Lesson.mdp", "You can use what only Markdown Plus has. / on an empty line knows all of it, so there is nothing to remember.", MarkdownPlusTasks()},
        {Subject::Markdown, "markdown", "Markdown", "Notes, documentation and GitHub", "md github readme notes", "Lesson.mdp", "You know Markdown now. It works on GitHub, in many chat apps, and in every .mdp file.", MarkdownTasks()},
        {Subject::Html, "html", "HTML", "What every web page is made of", "web page website tags", "Lesson.html", "You can read and write the language of the web. CSS comes next: it makes pages beautiful.", HtmlTasks()},
        {Subject::Css, "css", "CSS", "How web pages get their colours and shapes", "style web design colours", "Lesson.html", "You can style a page now. Everything here also works in a style block inside an .mdp file.", CssTasks()},
        {Subject::Svg, "svg", "SVG drawings", "Pictures made of words, and they can move", "draw picture animation graphics vector", "Lesson.mdp", "You can draw and animate. A drawing like this can be part of any .mdp page.", SvgTasks()},
        {Subject::BBCode, "bbcode", "BBCode", "Posts in forums", "forum post board", "Lesson.bbcode", "You can write a good looking forum post anywhere now.", BBCodeTasks()},
        {Subject::MediaWiki, "wiki", "Wiki text", "Wikipedia and other wikis", "mediawiki wikipedia article fandom", "Lesson.wiki", "You can edit an article on Wikipedia and most other wikis.", MediaWikiTasks()},
        {Subject::Textile, "textile", "Textile", "Redmine and older blogs", "redmine", "Lesson.textile", "You know enough Textile for tickets and notes in Redmine.", TextileTasks()},
        {Subject::ReStructuredText, "rst", "reStructuredText", "Handbooks of Python projects", "rst sphinx python docs documentation", "Lesson.rst", "You can read and improve the handbooks of most Python projects.", ReStructuredTextTasks()},
        {Subject::Diagrams, "diagrams", "Diagrams", "Boxes, arrows and charts from words (Mermaid)", "mermaid flowchart chart graph pie", "Lesson.mdp", "You can draw a plan by describing it. The same words work on GitHub.", DiagramTasks()},
        {Subject::Formulas, "formulas", "Formulas", "Maths as in a textbook (LaTeX)", "latex tex math maths equation science", "Lesson.mdp", "You can write formulas. The same signs work in LaTeX, on GitHub and in many other places.", FormulaTasks()},
        {Subject::Json, "json", "JSON", "How programs store and send data", "data api config settings", "Lesson.json", "You can read and repair JSON, which half the programs in the world use.", JsonTasks()},
        {Subject::Yaml, "yaml", "YAML", "Settings of servers and tools", "yml config docker settings", "Lesson.yaml", "You can read and change most YAML settings. Mind the spaces at the start of a line.", YamlTasks()},
        {Subject::Ini, "ini", "INI", "Settings of games and Windows programs", "config settings cfg game", "Lesson.ini", "You can change any INI file. An .mdp can even be one: Format > Document Type.", IniTasks()},
        {Subject::Xml, "xml", "XML", "Data with names you choose", "data config", "Lesson.xml", "You can read XML. Word files, web feeds and many settings are made of it.", XmlTasks()},
        {Subject::Patterns, "patterns", "Search patterns", "Find many things at once (regular expressions)", "regex regular expression find replace search", "Lesson.txt", "You can search with patterns. They work in Ctrl+F when Regex is ticked.", PatternTasks()},
    };
    return all;
}

} // namespace mdpp::learn
