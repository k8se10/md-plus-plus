# src/convert/

MDP is the hub: a format is read into a tree of HTML-named elements
(`src/markup/document_tree`) and written as MDP, or the other way round. Each format has one
reader and one writer, and nothing here needs a window. The readers of the languages
that an `.mdp` can hold are in `src/markup`, under the MIT licence.

- `formats.h`: `ToMdp` and `FromMdp`, which also report what was simplified.
- `bbcode`, `textile`, `mediawiki`, `restructuredtext` (also plain text), `rtf`.
  HTML is the tree itself.
- `light_markup`: what the writers of line-based formats share.
- `markdown_variants`: tells Obsidian, Pandoc, MkDocs, Discord and other Markdown
  apart from GitHub's, in percent, and turns what GitHub lacks into MDP. One table
  says who has what: a construct counts as evidence for its owners, and is only
  converted if they are together at least 80% likely, so GitHub Markdown is never
  touched. It also guesses the language of files whose name does not say it.
- `native_format`: formatting commands inside another format. It asks the writers
  what they would write, so there is no second list of marks.
- `mdp_to_markdown`: MDP to ordinary Markdown, for `mdp2md` and the renderers.
  MIT, unlike the rest of this folder; see `LICENSE`.

Input is untrusted. Every reader must finish in reasonable time on any text;
`tests/formats_test.cpp` checks random and repeated input. All converters are
written in-house.
