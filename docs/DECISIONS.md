# MD++ technical decisions

Tracked record of locked architecture decisions. A decision being listed here
does **not** mean it is implemented; see `PATCHNOTES.md` for what works.

Earlier decisions (2026-08-16): C++20, native Win32, CMake + MSVC, Scintilla
for editing, `cmark-gfm` for parsing, View mode by default with an explicit
Edit switch, GitHub-faithful preview, in-house format converters,
source-available licence.

## Locked 2026-12-22

### Core app

1. **View renderer: WebView2, provisional.** Chosen for GitHub fidelity (HTML,
   CSS, images, animated SVG). Direct2D would start lighter but needs an
   in-house HTML/CSS layout engine. Confirmed or replaced after the renderer
   trial measures cold start, memory and a 10 MB document.
2. **Scintilla 5.7.0 and Lexilla 5.6.0**, copied in from official scintilla.org
   releases with licences and checksums. No unofficial mirrors.
3. **GitHub styling:** vendored `github-markdown-css` (MIT). Mermaid and
   MathJax are bundled and loaded only when a document uses them.
4. **Conversion hub:** every format converts through Markdown. Content Markdown
   cannot express produces a visible warning, never a silent loss.
5. **UI:** tabs; `Ctrl+E` plus a button toggles View/Edit. Non-Markdown files
   always open in the editor.

### MDP

6. **`.mdp` container:** ordinary Markdown text followed by one trailing HTML
   comment holding compressed metadata, attachments and optional history.
   Other applications still read the text.
   - `name.mdp.md` is accepted as an equivalent name so GitHub renders it.
   - `*.mdp linguist-language=Markdown` in `.gitattributes` is offered for
     plain `.mdp`. Highlighting is documented by GitHub; full rendering is
     **untested**.
   - A GitHub-friendly save writes attachments to a sibling folder with
     relative links and keeps the hidden block small (GitHub truncates READMEs
     at 500 KiB).
7. **History:** in-house append-only, checksummed log in local app data. Plain
   `.md` files are never altered. Embedding history in an `.mdp` is opt-in per
   file because it also shares deleted text.
8. **MCP:** a small `mdpp-mcp.exe` talks to the open app over a private local
   pipe. Off by default, allowed per document.
9. **Command layers:** `Alt`+key actions, remappable. `Shift+Alt+number`
   switches layers if it survives testing against the Windows keyboard-layout
   hotkey; `Alt+number` is the fallback.
10. **Formatting:** bold and italic are Markdown, underline is `<ins>`. Font
    and size are stored only in `.mdp`.
11. **Animated and live SVG:** fenced `svg` blocks draw in place. Live blocks
    bind to data declaratively, without scripts; web data is off until allowed
    per document. The GitHub-friendly save exports them as linked `.svg`
    snapshots, and a command-line export lets CI refresh those.
