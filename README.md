# MD++

> [!NOTE]
> **Early development.** The MDP format and web viewer work today. The desktop editor is being built.

A native Windows Markdown editor and viewer, in the spirit of Notepad++ —
built specifically around Markdown instead of treating it as one more
syntax-highlighted language among many.

**Status: early.** The MDP format, the `mdp2md` converter and a web renderer
work. The desktop editor does not exist yet; its executable is still a blank
smoke-test window.
Nothing here should be taken as a working feature until it's been verified
live and recorded as such in `CLAUDE.md`/`AGENTS.md`
(see [Project status](#project-status) below).

## MDP: one format for every markup language

[![BBCode, HTML, Textile, MediaWiki, reST and RTF combine into MDP: words, style, motion and files in one file](docs/showcase.assets/flow.svg)](https://k8se10.github.io/md-plus-plus/)

Every markup language is good at something, and each one makes you give up the
rest. **`.mdp` puts them together in one file:** Markdown at its base, plus
colour, size and fonts, animated drawings written in the document, and images
and files packed inside. Every `.md` file is already a valid `.mdp`.

**[See a real `.mdp` file, live](https://k8se10.github.io/md-plus-plus/)**

- **Share your own:** put the GitHub link of any public `.mdp` file after `?src=`,
  and readers see the full document in the viewer. This one works, so
  **[try it](https://k8se10.github.io/md-plus-plus/?src=https://github.com/k8se10/md-plus-plus/blob/HEAD/docs/showcase.mdp)**, then swap in your own file:

  ```
  https://k8se10.github.io/md-plus-plus/?src=https://github.com/k8se10/md-plus-plus/blob/HEAD/docs/showcase.mdp
  ```

  `HEAD` means the repository's default branch, whether that is `main` or `master`.

- **Show MDP on your own site:** the [renderer](src/web/README.md) is
  MIT-licensed and needs no build step.
- **Read or implement [the format](docs/MDP_FORMAT.md).**

GitHub can't show `.mdp` itself yet. It only considers a new file type once it is
widely used (its [language list](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md)
asks for about 2,000 public files), and other large platforms are likely to wait
for adoption too. Every public `.mdp` file helps.

Importing BBCode, HTML, Textile, MediaWiki, reStructuredText and RTF is the next
goal for the format, and is not built yet. If you ever need plain Markdown, the
`mdp2md` tool exports a copy without the features Markdown lacks.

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

None of the desktop features below are implemented yet (see [Project status](#project-status)).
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

This builds `build/Debug/mdp2md.exe`, the MDP converter, and
`build/Debug/mdpp.exe`, a smoke test that only opens a blank window. Tests need
Python 3; run them with `ctest --test-dir build -C Debug`.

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
- ✅ MDP to Markdown converter (`mdp2md`) and web renderer, tested against the
  GFM spec examples, damaged files and hostile input.
- ⏳ No desktop editor or preview yet, and no importers from other formats.

See [`PATCHNOTES.md`](PATCHNOTES.md) for the curated, dated change log, and
`CLAUDE.md`/`AGENTS.md` for the full set of locked
architecture decisions and the standards this project holds itself to.

## License

**The MDP format and renderer are [MIT](LICENSE-MIT):** use them anywhere,
including in paid products. [`LICENSE`](LICENSE) lists exactly which files.

**The MD++ app is [source-available, no commercial charge](LICENSE)** — source is fully open,
forkable, and freely modifiable; the Software (and any fork/derivative)
must always remain free to end users. See [`LICENSE`](LICENSE) for the full
terms, including third-party component licenses (`cmark-gfm`, and
Scintilla once vendored).

MD++ is an independent, unofficial project. It is not affiliated with,
endorsed by, or sponsored by GitHub, Microsoft, or Notepad++.

**Author:** Kye Savage — k8se10@gmail.com
