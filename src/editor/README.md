# src/editor/

**Status: not yet implemented.**

Owns the Scintilla integration — the raw-text Edit mode buffer (see
`CLAUDE.md`/`AGENTS.md` § "View/edit mode split"). Responsible for:

- Wrapping Scintilla's window/message-based API into something the rest of
  the app can use without touching Scintilla directly.
- Encoding detection and handling on open/save (UTF-8 with/without BOM,
  UTF-16, legacy codepages) — per `CLAUDE.md`/`AGENTS.md` §5.
- Large-file handling — no design that only works by loading a whole file
  into one contiguous buffer, per §5.

Depends on `vendor/scintilla/` once that's vendored (see `vendor/README.md`
for current status). Must stay independently testable from `src/ui/` — no UI
event-handling logic belongs in this module.
