# src/learn/

The lessons, without the window that shows them (`src/ui/lesson_panel`,
`src/ui/main_window_learn`). App licence, not MIT.

- `courses`: what is taught, as data. A task has a title, one or two sentences, an example,
  the text it begins with, an answer, what the result must have, and a hint.
- `lessons`: checks a text. It looks at the result, such as "there is a link", and not at the
  characters, so people can use their own words. `PageOf` is the page shown beside the text.
- `data_text`: small readers for JSON, INI, XML and the everyday part of YAML. They say in plain
  words which line is wrong.

**A new course** is one more entry in `Courses()`. `tests/lessons_test.cpp` checks for every task
that its answer solves it and that its beginning does not.

Texts are for someone who has never seen the language. Say only what MD++ really does: diagrams
and formulas are checked here as text; the page draws them.
