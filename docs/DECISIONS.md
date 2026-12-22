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
4. **MDP is the one shared form.** Every markup language converts into MDP and
   back out. Exporting to a weaker format, including Markdown, reports what was
   simplified, never a silent loss. Programming languages are edited as
   themselves, not converted.
5. **UI:** tabs; `Ctrl+E` plus a button toggles View/Edit. Non-Markdown files
   always open in the editor.
   - **Every text language is supported in some form:** Lexilla's bundled
     languages get highlighting and folding; unknown types open as plain text;
     users can add languages with a definition file.
   - BBCode and the other convertible markup formats get highlighting (in-house
     where Lexilla has none) and, once their converter exists, a rendered View.

### MDP

6. **`.mdp` is the main format, in a single file:** ordinary Markdown text, then
   one trailing HTML comment holding attachments and, later, other data. See
   `MDP_FORMAT.md`. Other applications still read the text.
   - Documents stay in `.mdp`; the web viewer is how others read them. `mdp2md`
     is a fallback export for tools that need plain Markdown, not the normal
     workflow, and is not promoted as one.
   - Mapping `.mdp` to Markdown in `.gitattributes` was checked against 19
     public files using that trick and rejected: GitHub leaves the Markdown
     unconverted.
   - A web renderer, built from the same C++ core, shows `.mdp` in any page.
     Platform support depends on adoption; GitHub's Linguist asks for about
     2,000 public files.
7. **History:** in-house append-only, checksummed log in local app data. Plain
   `.md` files are never altered. Embedding history in an `.mdp` is opt-in per
   file because it also shares deleted text.
8. **MCP:** a small `mdpp-mcp.exe` talks to the open app over a private local
   pipe. Off by default, allowed per document.
9. **Command layers:** `Alt`+key actions, remappable. `Shift+Alt+number`
   switches layers if it survives testing against the Windows keyboard-layout
   hotkey; `Alt+number` is the fallback.
10. **Formatting:** bold and italic are Markdown, underline is `<ins>`. Colour,
    background, size and font are `<!--mdp key=value-->` marks, invisible in
    other Markdown applications.
11. **Animated and live SVG:** fenced `mdp-svg` blocks draw in place and convert
    to linked `.svg` files. Live blocks (not built yet) bind to data
    declaratively, without scripts; web data is off until allowed per document,
    and a command-line export lets CI refresh the converted copies.

12. **Licensing:** the MDP format, parser core, MDP to Markdown conversion and web
    renderer are MIT so other platforms can adopt them. The app, `mdp2md` command
    line tool and other converters stay source-available, no commercial charge.

## Renderer trial, 2026-12-22

Throwaway Release build on the development PC (Windows 11, WebView2 SDK
1.0.4370.26). Medians, timed from process creation. "Cold" after a reboot was
not measured. The Direct2D figure draws unformatted text only, so it is a lower
bound and not a Markdown renderer.

- Window visible: 18 ms in every mode.
- Small `.md`, first paint: Direct2D 161 ms; WebView2 315 ms; WebView2 with a
  brand-new profile folder 532 ms; WebView2 already running 119 ms.
- Small `.md`, memory: Direct2D 12 MB; WebView2 73 MB across the app and five
  helper processes.
- README with 15 animated SVGs: first paint 325 ms, 115 MB, 60 fps scrolling.
- 10 MB `.md`: parse and HTML 387 ms, first paint 1.5 s, fully loaded 2.4 s,
  877 MB, 60 fps scrolling.
- 10 MB with CSS `content-visibility:auto`: first paint 1.1 s, 465 MB, but
  scrolling fell to about 9 fps. Rejected; large files need chunked loading.
- One of 19 recorded WebView2 launches stalled for 4.9 s creating the view. Cause not
  established; the launch before it had just closed the same profile.
