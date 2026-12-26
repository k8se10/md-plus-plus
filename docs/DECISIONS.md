# MD++ technical decisions

Tracked record of locked architecture decisions. A decision being listed here
does **not** mean it is implemented; see `PATCHNOTES.md` for what works.

Earlier decisions (2026-08-16): C++20, native Win32, CMake + MSVC, Scintilla
for editing, `cmark-gfm` for parsing, View mode by default with an explicit
Edit switch, GitHub-faithful preview, in-house format converters,
source-available licence.

## Locked 2026-12-22

### Core app

1. **View renderer: WebView2.** Chosen for GitHub fidelity (HTML, CSS, images,
   animated SVG) and confirmed after the renderer trial below. Direct2D would
   start lighter but needs an in-house HTML/CSS layout engine.
2. **Scintilla 5.7.0 and Lexilla 5.6.0**, copied in from official scintilla.org
   releases with licences and checksums. No unofficial mirrors.
3. **GitHub styling:** vendored `github-markdown-css` (MIT). Mermaid and
   MathJax are bundled and loaded only when a document uses them, in a sealed frame of
   their own (done 2026-12-26, `src/web/README.md`). *Not done yet:* pages use our own
   GitHub-like `docs/viewer.css`.
4. **MDP is the one shared form.** Every markup language converts into MDP and
   back out. Exporting to a weaker format, including Markdown, reports what was
   simplified, never a silent loss. Programming languages are edited as
   themselves, not converted.
5. **UI:** tabs; `Ctrl+E` plus a button toggles View/Edit. Non-Markdown files
   always open in the editor.
   - **Every text language is supported in some form:** Lexilla's bundled
     languages get highlighting and folding; unknown types open as plain text;
     users can add languages with a definition file.
     *Not done yet:* only the markup formats have colours so far.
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
   pipe. Off by default, allowed per document. Built 2026-12-22. User's rules
   for it: it carries the project's own rules from the start, and stays light on
   tokens while full-featured; `tests/mcp_test.cpp` limits what every AI must
   read. See `src/mcp/README.md`.
9. **Command layers:** `Alt`+key actions, remappable. `Shift+Alt+number`
   switches layers if it survives testing against the Windows keyboard-layout
   hotkey; `Alt+number` is the fallback. Built 2026-12-22: both work, the
   layers depend on the context (writing, plain text, reading), and the deck
   shows only the active one.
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

13. **Languages inside MDP (user, 2026-12-23):** labelled blocks such as
    `mdp-bbcode` hold text in another markup language. For this the readers of
    BBCode, Textile, MediaWiki and reStructuredText became MIT (`src/markup`); the
    writers, RTF and the Markdown variants keep the app's licence.
14. **MDP library (user, 2026-12-23):** the C++ core makes HTML safe by itself, behind
    a small C interface (`src/library/mdp.h`), so that servers and programs without a
    browser can show MDP. In a browser, the renderer still rebuilds the page from the
    browser's own reading of it, which nothing outside a browser can match. Both use
    the same lists, and a test compares them.
15. **The extension stays `.mdp`** (user, 2026-12-23).
16. **Mixed languages (user, 2026-12-23):** other markup languages work in the middle of
    MDP text. A conflict goes to the language of the same line if possible, else of what
    is around it, and the editor draws a jagged yellow line under it, like a spell
    checker's, which a right-click settles. The choice is kept in the document. Only
    documents that say they are MDP are read this way, so that Markdown files never
    change their meaning.
17. **The format is called "Markdown Plus v1"** wherever a version is shown (user,
    2026-12-23).
18. **Public MDP files are counted from outside (user, 2026-12-23):** by looking at public
    places (`tools/count_mdp.py`). The app and the renderer never report anything.
    Published on the `readme-live` branch, so `master` gets no bot commits from it.
19. **Work happens directly on `master`** (user, 2026-12-23), without feature branches.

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

## For everyone, not only power users

**User, 2026-12-24.** The power is there; now anyone must be able to reach it without knowing a
language. The first step is quick commands: `/` on an empty line, then plain words, in any language
the converters write. The list says what comes before it is chosen, and nothing typed is ever lost.

## More decisions, by topic

**Format question before editing (user, 2026-12-22):** before the first change to
a file in another markup format, Markdown included, the app asks whether to keep
that format or expand it into a new MDP document. The original file is never
changed by expanding. The answer can be remembered for each format.

**Full HTML (user, 2026-12-22):** MDP supports all of HTML, with strong
protections instead of dropped features. A document that uses more than the
allowlist is shown in a sandboxed frame. Scripts need the reader's click each
time, get no network, and cannot be started by an AI. How it is sealed is in
`src/web/README.md`.

**Session (user, 2026-12-22):** open documents, unsaved text included, come back
at the next start until their tab is closed. Closing the app does not ask when
everything is kept.

**Look (user, 2026-12-22):** liquid glass with real transparency, built onto the
existing interface, with one tint slider: dark in dark mode, white in light mode.
It uses Windows' documented acrylic backdrop. Page text and colours in View mode
stay GitHub's; at 100% tint the page background is GitHub's too. Scintilla needed
a small change for this (`vendor/README.md`).

**Title bar (user, 2026-12-22):** the app draws its own, to match the glass, with
the menus in it.

**Document types (user, 2026-12-22):** an `.mdp` can say what it is. It can also be
a valid file in another language, such as INI, with the MDP in that language's
comments, so programs read it with no conversion (`docs/MDP_FORMAT.md`).

**Two version numbers (user, 2026-12-23):** the MDP format and the editor are
versioned apart, as each evolves at its own pace. The format's number is
`kFormatVersion` in `src/mdp/version.h`, explained in `docs/MDP_FORMAT.md`; the
editor's is `MDPP_VERSION`. Every saved `.mdp` must state its version, in the type
line (`mdp=1`); without one it is read as version 1.

**Versions (user, 2026-12-22):** whole numbers, like Chrome: Version 1, Version 2.

**Version 1 of both (user, 2026-12-24):** Markdown Plus v1 is final, and what its documents say
no longer changes; anything new to say needs v2. The editor is released as `v1`, the format
as `mdp-v1`.

**Updates (user, 2026-12-22):** the mechanism of MW32011NCP, with a signing key of
MD++'s own (`src/update/README.md`). Nothing unsigned is ever installed.

**Installer (user, 2026-12-22):** releases are one installer, not a zip:
`mdpp-vN-setup.exe`, with a portable option, and it brings every prerequisite
(`src/setup/README.md`). The C++ runtime is linked in.

**File types (user, 2026-12-23):** a window inside the app, like Notepad++'s, asks which
kinds of files open with MD++. `.mdp` is MD++'s by default. An app that the user chose in
Windows is never overridden; MD++ opens Windows' settings for that.

**Right-click menu (user, 2026-12-23):** "Edit with MD++" on every file, in Windows 11's
first menu, like Notepad++. Windows takes that only from a signed package or in developer mode;
otherwise the entry is under "Show more options" (`src/shell/README.md`). Buying a
certificate is not decided.

**Rich documents in Version 1 (user, 2026-12-23):** Word (`.docx`), OpenOffice (`.odt`), XML and
the fonts that RTF and those files name. Planned for Version 2 at first, then moved forward.
The MDP format stays v1. What works is in `PATCHNOTES.md`. How it was built:

- The converters, ZIP and XML are our own, like the other formats. XML reading is MIT, because
  an `.mdp` can hold an `mdp-xml` block; Word and OpenOffice keep the app's licence.
- A Word or OpenOffice file is edited as MDP and saved into itself. Unchanged paragraphs and
  all other parts of the file stay byte for byte. What would be lost is listed before saving.
- `.xml` files are data first: they open as text and never ask the format question.
- No old `.doc`, and no password-protected files.

**Markdown variants (user, 2026-12-22):** GitHub's Markdown stays the target, but other
variants are recognised with a confidence and shown and converted correctly. A
construct is only converted when the variants that have it are together at least 80%
likely. `.mdp` is always MDP.

**Shortcuts (user, 2026-12-24):** a standard shortcut does what it does in every other
editor; `Ctrl+P` is always Print. What only MD++ has gets a key of its own, held with
`Alt`: Do Anything is `Alt+/`, next to the `/` of the quick commands.

**Print (user, 2026-12-24):** the print window offers View or Edit and starts with View.

**Lessons (user, 2026-12-24):** MD++ teaches languages by letting people write them, those
of others too. Only in a lesson are the text and its page side by side; everywhere else
View and Edit stay two modes of one place.

**Font (user, 2026-12-22):** Isotherm Sans, the author's own (SIL OFL 1.1), is the
interface font and ships with the app for users to use.

**Name (user, 2026-12-23):** MDP is short for Markdown Plus. The walkthrough and the
README both explain what an `.mdp` file is.

**Walkthrough (user, 2026-12-22):** at the first start and after each update with new
features. It shows the real app, can always be skipped, and must be clear to someone
who knows no markup language.

**Text after the data block (2026-12-23):** it belongs to the document, and attachments
survive it, merge conflicts and duplicated blocks (`docs/MDP_FORMAT.md`). One lost
file would cost the format its trust.

**Pictures from the web (2026-12-23):** off until the reader asks, or always on by a
setting. The sealed frame's own policy enforces it.

**History (2026-12-23):** nothing is cut from a damaged log; the bad record is skipped
and a copy kept. A log from a newer MD++ is never written to. A small file named after
Windows' own number for the document finds its log after a rename or move on the same
drive; after another program has both replaced and renamed it, a new history starts.

**Version 2 is the complete editor (user, 2026-12-26):** what people expect of a top editor and MD++ still
lacked, before any port: colours for programming languages, indenting, brackets and comments, settings for
the font and tabs, a better find, find in files and folders, spell check, folding, bookmarks, two files side by side,
comparing files, drawn maths and Mermaid, pasted pictures, an outline, a word count and tables. No plugins or macros.
MD++ gets no paid Windows certificate; signing it ourselves would warn just the same, so we don't.

**Version 3 is porting (user, 2026-12-23, moved from Version 2 on 2026-12-26):** practically nothing else. Nothing of it is built yet.

- **Linux, Android and macOS.** They share the format, converters and history with the Windows
  app, which stays native Win32. Version 1 is Windows only.
- **Android matters most (user):** text editors there are paid or look dated. Markdown apps do exist
  (Markor, Obsidian), so what sets MD++ apart is being free and modern, rendering as GitHub
  does, MDP itself, and Word and OpenOffice files.
- **No iOS:** the author could not give it to people.
- **macOS cannot be tested by the author**, who has no Mac. Until someone runs it on one, it is
  described as untested.
- Linux gets a front end of its own using Scintilla's GTK version and WebKitGTK.
- Open: how the Android and macOS front ends are built, and who tests on a Mac.
