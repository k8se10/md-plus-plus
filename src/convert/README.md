# src/convert/

MDP is the hub: a format is read into a tree of HTML-named elements
(`src/markup/document_tree`) and written as MDP, or the other way round. Each format has one
reader and one writer, and nothing here needs a window. The readers of the languages
that an `.mdp` can hold are in `src/markup`, under the MIT licence.

- `formats.h`: `ToMdp` and `FromMdp`, which also report what was simplified.
- `bbcode`, `textile`, `mediawiki`, `restructuredtext` (also plain text), `rtf`.
  HTML is the tree itself. Fonts, highlights and the font most of an RTF is in come along.
- `docx`, `odt` (`office.h`): Word and OpenOffice. `rich_text` is what both share: runs of
  text with a look, lists, and the step from their paragraphs to MDP. `zip` reads and writes their container.
  **Saving into an existing file** (`SaveInto`): the file is read again, its blocks are compared
  with the edited text, and only what differs is written anew. A new block takes over what MDP does not show
  from the old one it replaces (`carry`): the shape of paragraphs, their bookmarks and comments, the numbering of lists, and
  in tables every row and cell that stayed the same. The result is read back, and where an old shape would change
  what the text says, that block is written plainly instead. Everything else is copied byte for byte, and
  the other parts of the file are not touched. What had to go is reported.
- `light_markup`: what the writers of line-based formats share.
- `markdown_variants`: tells Obsidian, Pandoc, MkDocs, Discord and other Markdown
  apart from GitHub's, in percent, and turns what GitHub lacks into MDP. One table
  says who has what: a construct counts as evidence for its owners, and is only
  converted if they are together at least 80% likely, so GitHub Markdown is never
  touched. It also guesses the language of files whose name does not say it.
- `native_format`: formatting commands inside another format. It asks the writers
  what they would write, so there is no second list of marks.
- `print_page`: a document as one page for paper.
- `mdp_to_markdown`: MDP to ordinary Markdown, for `mdp2md` and the renderers.
  MIT, unlike the rest of this folder; see `LICENSE`.

Input is untrusted. Every reader must finish in reasonable time on any text;
`tests/formats_test.cpp` checks random and repeated input. All converters are
written in-house.
