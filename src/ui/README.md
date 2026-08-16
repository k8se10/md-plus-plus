# src/ui/

**Status: minimal smoke-test entry point only (`main.cpp`) — no real UI yet.**

Owns the Win32 shell/chrome: main window, menus, the View/Edit mode toggle
(see `CLAUDE.md`/`AGENTS.md` § "View/edit mode split" — OpenIV-precedent
default-to-View-mode behavior), file-type detection and dispatch (Markdown
files get View/Edit dual mode; other text files open in plain-editor mode —
still to be confirmed explicitly per the "Editor scope" note in
`CLAUDE.md`/`AGENTS.md`), and general application-level state (recent files,
settings).

Should orchestrate `src/editor/` and `src/markdown/` (and `src/convert/` for
import/export actions) without containing parsing/rendering logic itself —
per the module-separation rule in §5.

`main.cpp` at the repo root's `src/` is the current placeholder application
entry point: it creates a blank window and nothing else, to prove the
CMake + MSVC build toolchain works end-to-end. It is a build smoke test, not
a feature — replace/absorb it into this module's real entry point once
`src/ui/` has actual content.
