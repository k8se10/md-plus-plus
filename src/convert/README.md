# src/convert/

**Status: started.** `mdp_to_markdown.h` converts MDP to ordinary Markdown (the
`mdp2md` tool in `src/tools/`). No other format is implemented yet.

Owns cross-format conversion, both directions, between Markdown and:
**BBCode, HTML, Textile, MediaWiki markup, reStructuredText, and plain
text/RTF** — per `CLAUDE.md`/`AGENTS.md` § "Cross-format conversion".

All converters are **original, in-house implementations** — no third-party
conversion library (Pandoc is GPLv2 and was deliberately ruled out; see the
locked decision in `CLAUDE.md`/`AGENTS.md`). Expected shape once
implementation starts:

- MDP is the canonical pivot format: `import X → MDP →
  export Y`, not a direct X↔Y matrix per format pair (confirm this holds as
  real work starts — it's a design assumption, not yet proven against real
  cases).
- One converter module per format, each independently testable — same
  module-separation discipline as the rest of the app (§5). A converter
  module should not need `src/ui/` or a running window to be tested.
- Treat imported content from any format as untrusted input, same as
  `src/markdown/` treats `.md` files.
