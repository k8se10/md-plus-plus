# src/convert/

MDP is the hub: a format is read into a tree of HTML-named elements
(`document_tree`) and written as MDP, or the other way round. Each format has one
reader and one writer, and nothing here needs a window.

- `formats.h`: `ToMdp` and `FromMdp`, which also report what was simplified.
- `bbcode`, `textile`, `mediawiki`, `restructuredtext` (also plain text), `rtf`.
  HTML is the tree itself.
- `light_markup`: what the writers of line-based formats share.
- `write_mdp`: the MDP writer.
- `native_format`: formatting commands inside another format. It asks the writers
  what they would write, so there is no second list of marks.
- `mdp_to_markdown`: MDP to ordinary Markdown, for `mdp2md` and the renderers.
  MIT, unlike the rest of this folder; see `LICENSE`.

Input is untrusted. Every reader must finish in reasonable time on any text;
`tests/formats_test.cpp` checks random and repeated input. All converters are
written in-house.
