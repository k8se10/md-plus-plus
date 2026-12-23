# src/mdp/

What an `.mdp` has beyond Markdown text. MIT, and uses nothing from Windows. The rules
are in [`docs/MDP_FORMAT.md`](../../docs/MDP_FORMAT.md).

- `data_block`: reads and writes the files packed at the end. A record whose size or
  SHA-256 doesn't match is skipped with a warning, and paths that could leave their
  folder are refused.
- `document_type`: the type line, and reading a file in another language, such as INI, as
  a document.
- `version.h`: the number of the format itself, which is not the editor's.
- `sha256`: our own, so the core depends on nothing.

Colours, drawings and `mdp:` references are handled by
[`mdp_to_markdown`](../convert/README.md). After a change here, rebuild
`docs/mdp-core.js` ([how](../web/README.md)).
