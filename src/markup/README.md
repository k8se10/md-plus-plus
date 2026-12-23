# src/markup/

Reads other markup languages into a tree of HTML-named elements (`document_tree`) and
writes that as MDP (`write_mdp`). MIT, and part of the MDP core, because a document can
hold blocks in these languages (`docs/MDP_FORMAT.md`).

- `read_bbcode`, `read_textile`, `read_mediawiki`, `read_restructuredtext`, `read_xml`. The writers
  are in `src/convert`.
- `xml`: a small XML parser, for `read_xml` and for the Word and OpenOffice readers. It loads
  nothing and expands no entities that a document defines.
- Footnotes are `<fnref>` and `<fnote>` elements. `SettleFootnotes` turns those without a
  partner back into words, so none vanishes.
- `mixed` finds these languages in the middle of MDP text. `FindMixed` says what is where
  and what is a guess (the editor's yellow lines); `ApplyMixed` turns it into MDP. The parts
  inside a part, and code and tags, are put in place of tokens while its reader works, so
  that no reader sees another language's text.
- `ReaderFor` lists the names of the blocks.

Input is untrusted. Every reader must finish in reasonable time on any text.
