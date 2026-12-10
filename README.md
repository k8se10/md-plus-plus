# MD++

> [!NOTE]
> **Concept phase.** This project is not in development and isn't expected to be at this time.

A native Windows Markdown editor and viewer, in the spirit of Notepad++ —
built specifically around Markdown instead of treating it as one more
syntax-highlighted language among many.

**Status: early scaffold.** No editor, preview, or conversion functionality
exists yet — this repository currently has a build system, a locked
architecture, and a smoke-test window that proves the toolchain works.
Nothing here should be taken as a working feature until it's been verified
live and recorded as such in `CLAUDE.md`/`AGENTS.md`
(see [Project status](#project-status) below).

## Why

Opening a `.md` file in most editors gets you syntax highlighting over raw
text — useful, but it isn't what the file is *for*. Markdown is written to
be published and read rendered (GitHub, a wiki, a blog, a README), and
checking "does this actually look right" usually means saving, switching to
a browser, and reloading a preview elsewhere.

MD++ keeps Notepad++'s actual strengths — fast native startup, low resource
use, real large-file handling, a mature text-editing core (Scintilla) — but
makes the rendered view the default way you look at a Markdown file, styled
to match how GitHub itself renders it, with editing one explicit switch
away.

## Planned features

Nothing below is implemented yet (see [Project status](#project-status)).
Recorded here as the locked design intent from
`CLAUDE.md`/`AGENTS.md`, so the repository's
direction is legible even before code lands.

- **View by default, Edit by explicit switch.** Opening a `.md` file shows
  the rendered result, not raw text — following the same precedent as
  OpenIV's edit-mode toggle: a safe, non-destructive default, with editing
  as a deliberate, explicit action rather than the default state.
- **Renders like GitHub, not just "some Markdown renderer."** The View mode
  target is GitHub's actual `markdown-body` presentation — fonts, spacing,
  colors, light/dark theme — so what you see is what you'd see on
  github.com, not a generic clean-but-different render.
- **GFM, not bare CommonMark.** Tables, task lists, strikethrough, autolinks
  — the flavor of Markdown GitHub actually renders, via `cmark-gfm`
  (GitHub's own reference implementation, vendored — see
  [`vendor/README.md`](vendor/README.md)).
- **A general editor, Markdown-first.** Like Notepad++, MD++ can open and
  edit any text file — Markdown just gets the special dual-mode treatment
  and drives the product's design.
- **Cross-format conversion.** Convert both ways between Markdown and
  BBCode, HTML, Textile, MediaWiki markup, reStructuredText, and plain
  text/RTF — original in-house converters (no Pandoc/GPL dependency; see
  [`src/convert/README.md`](src/convert/README.md)).
- **Large-file performance as a real, held bar.** Given the Notepad++
  lineage, this isn't a nice-to-have — it's a constraint the project is
  explicitly held to as features get added.
- **Never assumes a file's encoding.** UTF-8 (with/without BOM), UTF-16, and
  legacy ANSI/codepage Markdown files are detected and handled explicitly,
  not silently mis-read as UTF-8.

## Architecture

```
                 ┌─────────────────────────┐
                 │         src/ui/         │
                 │  Win32 shell, menus,    │
                 │  View/Edit mode toggle  │
                 └───────────┬─────────────┘
                              │ orchestrates
          ┌───────────────────┼───────────────────┐
          ▼                   ▼                   ▼
  ┌───────────────┐  ┌────────────────┐  ┌──────────────────┐
  │  src/editor/   │  │ src/markdown/  │  │   src/convert/    │
  │  Scintilla     │  │ cmark-gfm +    │  │ BBCode / HTML /   │
  │  wrapper       │  │ GitHub-style   │  │ Textile / Wiki /  │
  │  (Edit mode)   │  │ render         │  │ reST / RTF ⇄ MD   │
  │                │  │ (View mode)    │  │ (in-house)        │
  └───────┬────────┘  └───────┬────────┘  └──────────────────┘
          │                    │
          ▼                    ▼
  vendor/scintilla/    vendor/cmark-gfm/
  (not yet vendored)   (vendored, pinned)
```

Each module is independently testable and deliberately kept from tangling
with the others (parsing/rendering logic never lives in `src/ui/`) — see
each directory's own `README.md` for its exact scope, and
`CLAUDE.md`/`AGENTS.md` §5 for the reasoning.

## Requirements

- Windows
- CMake 3.20+
- MSVC (Visual Studio, with the "Desktop development with C++" workload)

## Building

```
git clone --recurse-submodules <this repo's URL>
cd MD++

cmake -B build -S .
cmake --build build --config Debug
```

`--recurse-submodules` matters — [`vendor/cmark-gfm`](vendor/README.md) is a
git submodule. If you already cloned without it:

```
git submodule update --init --recursive
```

Right now this builds a single smoke-test executable
(`build/Debug/mdpp.exe`) that opens a blank window titled "MD++" — proof the
toolchain works end to end, not a feature. See
[`src/ui/README.md`](src/ui/README.md).

## Project status

This project follows a strict "don't claim it works until it's been
verified live" discipline — see
`CLAUDE.md`/`AGENTS.md` §1, §7, §8. Concretely,
right now:

- ✅ Repository scaffolded: build system, module layout, license, docs.
- ✅ `cmark-gfm` vendored and confirmed to build (static lib).
- ✅ Smoke-test executable confirmed to build and produce a real `.exe`.
- ⏳ Scintilla not yet vendored (its canonical source isn't a single
  obviously-official Git repo — see [`vendor/README.md`](vendor/README.md)
  for why this wasn't guessed at rather than confirmed).
- ⏳ No editor, preview rendering, or format conversion implemented yet.

See [`PATCHNOTES.md`](PATCHNOTES.md) for the curated, dated change log, and
`CLAUDE.md`/`AGENTS.md` for the full set of locked
architecture decisions and the standards this project holds itself to.

## License

[Source-available, no commercial charge](LICENSE) — source is fully open,
forkable, and freely modifiable; the Software (and any fork/derivative)
must always remain free to end users. See [`LICENSE`](LICENSE) for the full
terms, including third-party component licenses (`cmark-gfm`, and
Scintilla once vendored).

MD++ is an independent, unofficial project. It is not affiliated with,
endorsed by, or sponsored by GitHub, Microsoft, or Notepad++.

**Author:** Kye Savage — k8se10@gmail.com
