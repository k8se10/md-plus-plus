# src/markdown/

**Status: started.** `gfm.h` finds code regions and renders unsanitised GFM HTML,
for `src/convert/` and `src/web/`. The desktop View mode is not implemented.

Owns Markdown parsing and rendering for View mode. Responsible for:

- Driving `vendor/cmark-gfm/` (see `vendor/README.md`) to parse `.md`
  content per the GFM spec.
- Rendering the parsed output to look like GitHub's actual `markdown-body`
  presentation (fonts, spacing, colors, light/dark theme) — per
  `CLAUDE.md`/`AGENTS.md` § "Preview fidelity". This is the module that
  turns "spec-correct GFM" into "looks like the file's github.com blob view".
- Treating all Markdown content as **untrusted input** — a malformed or
  adversarial `.md` file must never crash the app or corrupt memory, per
  §5.

Must be testable independent of any window ever being created — this is the
module §8 expects real CommonMark/GFM spec edge-case tests against, once
work here starts.
