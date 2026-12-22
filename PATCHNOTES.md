# PATCHNOTES

## v0.0.0 — Scaffold

**Added**
- Initial git repository, `.gitignore`/`.gitattributes` for a Windows/CMake/MSVC C++ project.
- `LICENSE` — source-available, no commercial charge (matches the OneEncode/MW3-controller precedent), with third-party component terms documented (`cmark-gfm`; Scintilla pending).
- `README.md` — public-facing project description, planned-feature list, architecture diagram, build instructions, and honest current-status section.
- Top-level `CMakeLists.txt` (CMake + MSVC, locked build system) and a minimal `src/main.cpp` smoke-test entry point — a blank Win32 window, nothing else, proving the toolchain builds end to end. **Verified live:** configured and built successfully (`mdpp.exe` produced).
- `vendor/cmark-gfm` vendored as a git submodule, pinned to release tag `0.29.0.gfm.13` (GitHub's own GFM reference implementation, BSD-2-Clause). **Verified live:** builds successfully as a static library (`cmark-gfm_static.lib`) via its own CMake project, wired into the top-level build with a scoped `CMAKE_POLICY_VERSION_MINIMUM` workaround for its outdated `cmake_minimum_required` floor (vendored source left unpatched).
- Module skeleton (`src/editor/`, `src/markdown/`, `src/convert/`, `src/ui/`, `tests/`), each with a `README.md` recording its intended scope — no implementation yet in any of them.

**Investigated, not resolved**
- Scintilla vendoring: not added. Its canonical distribution is a Mercurial repository (scintilla.org), not a single obviously-official Git/GitHub source — rather than guess at an unofficial mirror for something vendored into a public repo, this needs a deliberate decision before it's added. Tracked in `CLAUDE.md`/`AGENTS.md` §2 and `vendor/README.md`.

**Docs**
- `CLAUDE.md`/`AGENTS.md` updated across this project's design conversation with locked decisions: View/Edit mode split (OpenIV precedent, View-mode-by-default), preview fidelity (mimic GitHub's actual rendering), editor scope (general editor, Markdown-first), cross-format conversion (BBCode/HTML/Textile/MediaWiki/reStructuredText/RTF, both directions, in-house, v1 scope), build system (CMake + MSVC), Markdown parser (`cmark-gfm`, vendored), Scintilla integration approach (vendored source), and licensing (source-available, no commercial charge).

## Unreleased

**Docs**
- `CLAUDE.md`/`AGENTS.md` gained a new "THE MDP VISION" section recording the long-term roadmap beyond v1: an eventual `.MDP` container format (Markdown as the mandatory backwards-compatible fallback layer, plus metadata/asset/history layers), attached-file/metadata support, non-linear "surgical" version history for granular recovery (not just linear undo), crash-resilient persistent history, real-time-visible AI/MCP-driven editing, and a game-inspired contextual command-layer keyboard UI (mouse stays fully usable) with formatting exposed as first-class UI. Explicitly recorded as intent, not locked architecture — v1 scope (editor core, View/Edit split, GFM preview, converters) is unchanged and remains the near-term build target; each MDP-vision piece needs its own dated, locked decision before implementation.
- `docs/DECISIONS.md` added: tracked record of the decisions locked on 2026-12-22 for the core app and MDP. Listing a decision there does not mean it is implemented.

**Added**
- MDP format, version 1 draft (`docs/MDP_FORMAT.md`): Markdown plus text styling, in-document SVG drawings and packed attachments.
- `mdp2md`: converts `.mdp` to ordinary Markdown with a folder for drawings and attachments. Refuses to overwrite without `--force`, reports dropped styling, and still converts the text when attachments are damaged. **Verified live:** converted `docs/showcase.mdp` and rendered the result through GitHub's own Markdown service with no MDP syntax left over.
- Web renderer (`docs/mdp-renderer.js`), the same C++ core compiled to WebAssembly, with an allowlist sanitiser. **Verified live** in Edge, including hostile documents.
- Showcase page (`docs/index.html`) that displays a real `.mdp` and its source, and opens `.mdp` files from disk or a public GitHub link.
- Converter tests: every GFM spec example passes through unchanged, 40,000 randomly mangled documents (also run under AddressSanitizer), and hostile sizes and paths.
- CTest wiring that runs the vendored `cmark-gfm` against its own CommonMark/GFM spec, extension, regression and pathological-input suites, built with MD++'s compiler settings.

- Scintilla 5.7.0 and Lexilla 5.6.0 vendored from the official archives and built as static libraries. A test drives a real Scintilla window with every bundled language. Not yet part of the app.

**Investigated, not resolved**
- WebView2 renderer trial: measurements recorded in `docs/DECISIONS.md`. Fast enough for normal files; 10 MB documents use too much memory without chunked loading. Renderer choice awaits confirmation.

- Plain `.mdp` rendering on GitHub: mapping the extension to Markdown in `.gitattributes` does not work. In 19 public files doing this with other extensions, GitHub left the Markdown unconverted.

**Fixed**
- The README's example viewer link assumed a branch called `main`, so it failed for repositories that use `master`. It is now a real link that opens the viewer, and uses `HEAD`, which works for both.

**Changed**
- The MDP format and renderer are now MIT-licensed so any site or app can adopt them. The MD++ app stays source-available with no commercial charge.
- `cmark-gfm` is now configured as a static library only; MD++ never ships its DLL.
