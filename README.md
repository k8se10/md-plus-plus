<p align="center">
<img src="https://raw.githubusercontent.com/k8se10/md-plus-plus/readme-live/hero.svg" width="100%" alt="MD++: read it like a page, edit it like text. A native Windows editor for Markdown, MDP and every other text file. Below it, the current state of the project, updated every hour.">
</p>

<p align="center">
<a href="https://github.com/k8se10/md-plus-plus/releases/latest"><img src="https://img.shields.io/badge/Status-Version_1-64b5ff?style=for-the-badge&labelColor=0a1120" alt="Status: Version 1"></a>
<img src="https://img.shields.io/badge/Platform-Windows-3ddcc8?style=for-the-badge&labelColor=0a1120" alt="Platform: Windows">
<a href="https://github.com/k8se10/md-plus-plus/commits/master"><img src="https://img.shields.io/github/last-commit/k8se10/md-plus-plus?style=for-the-badge&label=Last%20commit&labelColor=0a1120&color=c79bff" alt="Last commit"></a>
<a href="LICENSE-MIT"><img src="https://img.shields.io/badge/Markdown_Plus-v1%2C_MIT-7bd88f?style=for-the-badge&labelColor=0a1120" alt="Markdown Plus v1, MIT"></a>
<a href="LICENSE"><img src="https://img.shields.io/badge/App-Free%2C_no_resale-ffb067?style=for-the-badge&labelColor=0a1120" alt="App: Free, no resale"></a>
<a href="https://ko-fi.com/officialk8"><img src="https://img.shields.io/badge/Support_on_Ko--fi-ffb067?style=for-the-badge&logo=kofi&logoColor=0a1120" alt="Support on Ko-fi"></a>
</p>

<p align="center">
<a href="https://k8se10.github.io/md-plus-plus/?src=experience.mdp"><img src="https://img.shields.io/badge/See_it_live-64b5ff?style=for-the-badge" alt="See it live"></a>
<a href="https://github.com/k8se10/md-plus-plus/releases/latest"><img src="https://img.shields.io/badge/Download_for_Windows-3ddcc8?style=for-the-badge" alt="Download for Windows"></a>
<a href="#what-is-mdp"><img src="https://img.shields.io/badge/What_is_an_.mdp%3F-16233a?style=for-the-badge" alt="What is an .mdp?"></a>
<a href="docs/GUIDE.md"><img src="https://img.shields.io/badge/Guide-16233a?style=for-the-badge" alt="Guide"></a>
<a href="docs/MDP_FORMAT.md"><img src="https://img.shields.io/badge/MDP_format-16233a?style=for-the-badge" alt="MDP format"></a>
<a href="src/web/README.md"><img src="https://img.shields.io/badge/Use_the_renderer-16233a?style=for-the-badge" alt="Use the renderer"></a>
<a href="#status"><img src="https://img.shields.io/badge/What_works-16233a?style=for-the-badge" alt="What works"></a>
<a href="PATCHNOTES.md"><img src="https://img.shields.io/badge/Patch_notes-16233a?style=for-the-badge" alt="Patch notes"></a>
<a href="docs/README.md"><img src="https://img.shields.io/badge/All_docs-16233a?style=for-the-badge" alt="All docs"></a>
</p>

**MD++ opens Markdown as the page it is meant to be, and turns into a fast text editor when you want to write.** It is a native Windows app in the spirit of Notepad++, for every kind of text file. Its own format, **Markdown Plus (MDP)**, is Markdown plus what Markdown leaves out: colour, moving drawings, whole web pages and packed files, all in one readable text file.

<p align="center">
<img src="assets/readme/app-view.png" width="49%" alt="MD++ showing a document as a page, in the dark theme">
<img src="assets/readme/app-edit.png" width="49%" alt="The same document in Edit mode, with the command deck above the text">
</p>
<p align="center"><sub>The same file in View and in Edit. The window is real glass, and one slider sets how much.</sub></p>

<p align="center">
<a href="#view-and-edit"><img src="assets/readme/tile-view.svg" width="49%" alt="Opens as a page. Rendered the way GitHub does. Ctrl+E when you want to write."></a>
<a href="#mdp"><img src="assets/readme/tile-mdp.svg" width="49%" alt="One file, everything. Style, motion, data and files, still plain text."></a>
</p>
<p align="center">
<a href="#quick"><img src="assets/readme/tile-quick.svg" width="49%" alt="Say it, and it's there. Type a slash and what you want. No syntax to know."></a>
<a href="#learn"><img src="assets/readme/tile-learn.svg" width="49%" alt="Learn by writing: HTML, CSS, JSON and more, one small step at a time."></a>
</p>
<p align="center">
<a href="#history"><img src="assets/readme/tile-history.svg" width="49%" alt="Work that comes back after a crash or a change of mind. Even just one part of it."></a>
<a href="#ai"><img src="assets/readme/tile-ai.svg" width="49%" alt="Write with an AI, live. See each change as it is made, and keep it or undo it."></a>
</p>

<p align="center">
<img src="https://raw.githubusercontent.com/k8se10/md-plus-plus/readme-live/numbers.svg" width="100%" alt="Live counts: markup formats, other Markdowns recognised, the time to open a 100 MB file, test suites, lines of our own code, languages to learn, and public Markdown Plus files found.">
</p>
<p align="center">
<img src="https://raw.githubusercontent.com/k8se10/md-plus-plus/readme-live/activity.svg" width="100%" alt="Live: commits on each of the last 14 days, and the latest changes in their own words.">
</p>
<p align="center"><sub>* Measured on the development PC. Do you use MDP? <a href="docs/mdp-places.txt">Add your files to the count</a>.</sub></p>

<a id="what-is-mdp"></a>

## What is an .mdp file?

<p align="center">
<img src="assets/readme/what.svg" width="100%" alt="An .mdp file is Markdown plus colour, motion, web pages and files, in one text file. Your .md files already work, any text editor can open it, and there is nothing else to send along.">
</p>

**MDP is short for Markdown Plus.** Markdown is plain text with a few simple marks: `#` makes a title, `**` makes bold. An `.mdp` file starts there and can also hold what Markdown leaves out. Build one yourself, one click at a time:

<details>
<summary><b>1. Start with Markdown</b></summary>

```markdown
# Night walk

The sky was green, and one star kept circling.
```

Save that as `night-walk.mdp` and you're done: every Markdown file is already a valid `.mdp`. MD++ adds one line at the top, `<!--mdp-type mdp=1-->`, which says the file is written in version 1 of MDP. Readers never see it.

</details>

<details>
<summary><b>2. Add colour</b></summary>

```markdown
The sky was <!--mdp color=#2da44e-->green<!--/mdp-->, and one star kept circling.
```

The marks are comments, so an app that only knows Markdown skips them and still shows the words. In MD++ you select the word and press `Alt+T`; you never type this by hand.

</details>

<details>
<summary><b>3. Add something that moves</b></summary>

````markdown
```mdp-svg name=star alt="A star circling a planet" width=360
<svg viewBox="0 0 360 120">
<style>.star { animation: circle 5s linear infinite; transform-origin: 180px 60px }
@keyframes circle { to { transform: rotate(360deg) } }</style>
<rect width="360" height="120" rx="16" fill="#10233f"/>
<circle cx="180" cy="60" r="22" fill="#64b5ff"/>
<circle class="star" cx="226" cy="60" r="7" fill="#ffb067"/>
</svg>
```
````

The drawing is part of the text, so there is no picture to lose.

</details>

<details>
<summary><b>4. Pack a file inside</b></summary>

```markdown
![Star map](mdp:images/star-map.svg)
```

**Attach file** in MD++ puts the file's contents at the end of the document and writes this line for you. Each packed file is checked when it is opened.

</details>

<details>
<summary><b>5. See one for real</b></summary>

This is [one `.mdp` file with everything in it](https://k8se10.github.io/md-plus-plus/?src=experience.mdp), open in your browser. Press **MDP source** at the top to see the text behind it.

</details>

The walkthrough in the app does steps 1 to 3 in front of you.

MDP will grow, so it has [its own version number](docs/MDP_FORMAT.md#versions), separate from the editor's.

<a id="install"></a>

## Get started

**[Download the installer](https://github.com/k8se10/md-plus-plus/releases/latest)** (`mdpp-v1-setup.exe`) and run it. It needs 64-bit Windows; the see-through glass needs Windows 11 22H2 or later. Nothing to install yet? [Try MDP in your browser](https://k8se10.github.io/md-plus-plus/?src=experience.mdp).

> [!NOTE]
> Windows may say it "protected your PC", because the installer has no paid Windows certificate. **More info > Run anyway** goes on. If you'd rather check first, GitHub shows the file's SHA-256 beside the download, or you can [build it yourself](#build).

<p align="center">
<img src="assets/readme/install.svg" width="100%" alt="Run one file, with no administrator. Pick an installation for yourself or a portable copy in one folder. Then a walkthrough shows you around in the real app.">
</p>

The installer brings everything the app needs. A portable copy keeps the app, your settings and your history in one folder that you can carry around. Updates ask first, and MD++ never installs one that isn't signed with our key.

New to all this? The walkthrough at the first start shows each part on the real window, and **Help > Show Me Around** brings it back. The [guide](docs/GUIDE.md) has every feature and shortcut.

<a id="view-and-edit"></a>

## View and edit

<p align="center">
<img src="assets/readme/view.svg" width="100%" alt="One document shown as text and as a page. Files open as a page, so nothing changes by accident. Ctrl+E switches.">
</p>

A Markdown or MDP file opens as a page styled like GitHub's, light or dark. Nothing can change by accident there. `Ctrl+E` switches to the text, and back.

Everything else that is text opens straight in the editor: settings, logs, scripts, code. MD++ detects UTF-8, UTF-16 and ANSI, and saves the file back in the same encoding with the same line endings. If another program changes a file you have open, it asks which version you want.

<p align="center">
<img src="assets/readme/deck.svg" width="100%" alt="The command deck. Hold Alt and press the letter you see. The mouse and the arrow keys work too.">
</p>

You never have to remember a shortcut. The deck shows a few commands at a time with their letters, and they change with what you're doing. Hold `Alt` and a glass bubble flies to them. Or press `Alt+/` and type what you want in your own words.

<a id="quick"></a>

<p align="center">
<img src="assets/readme/quick.svg" width="100%" alt="Type /table Name, Price, Stock and a table appears. A checklist and a progress bar work the same way.">
</p>

**You don't need to know any syntax either.** On an empty line, type `/` and say what should go there. It works in Markdown Plus, HTML, BBCode, Textile, MediaWiki and reStructuredText.

| You type | You get |
|---|---|
| `/table Name, Price, Stock` | A table with those titles |
| `/checklist milk, eggs and bread` | Three boxes to tick |
| `/link example.org Our website` | A link that works |
| `/diagram Order, Pack, Send` | A Mermaid diagram, drawn here as on GitHub |
| `/recipe`, `/letter`, `/week plan` | A whole page to fill in |
| `/table 3x4 in HTML` | The same thing, in the language you name |

<a id="learn"></a>

<p align="center">
<img src="assets/readme/learn.svg" width="100%" alt="A lesson: you type HTML on the left, the page on the right follows, and MD++ says That's it.">
</p>

**And if you want to learn the languages, MD++ teaches them.** Help > Learn has 16 short courses. You type, the page beside it follows, and MD++ tells you when it works. They go well beyond our own format: HTML, CSS, SVG, Markdown, BBCode, MediaWiki, Textile, reStructuredText, Mermaid, TeX formulas, JSON, YAML, INI, XML and search patterns. Walkthroughs for people coming from Word, Notepad++ or the web show the rest.

<a id="mdp"></a>

## MDP: one format for everything

Every markup language is good at something, and each one makes you give up the rest. **MDP puts them together.** Every `.md` file is already a valid `.mdp`, and any Markdown app can still read the words in one.

| In one `.mdp` file | |
|---|---|
| **Style** | Colour, highlight, size and font, for any words |
| **Motion** | Animated drawings, written in the document |
| **Web pages** | All of HTML: styles, forms and scripts |
| **Files** | Pictures, data or anything else, packed inside and checked when opened |
| **Working files** | An `.mdp` can also be a real INI, Python or shell file, with its manual in the comments |

<p align="center">
<a href="https://k8se10.github.io/md-plus-plus/?src=experience.mdp"><img src="https://img.shields.io/badge/Everything_in_one_file-64b5ff?style=for-the-badge" alt="Everything in one file"></a>
<a href="https://k8se10.github.io/md-plus-plus/"><img src="https://img.shields.io/badge/The_showcase-3ddcc8?style=for-the-badge" alt="The showcase"></a>
<a href="https://k8se10.github.io/md-plus-plus/?src=website.mdp"><img src="https://img.shields.io/badge/A_whole_website-c79bff?style=for-the-badge" alt="A whole website"></a>
<a href="https://k8se10.github.io/md-plus-plus/?src=settings.mdp"><img src="https://img.shields.io/badge/A_real_INI_file-ffb067?style=for-the-badge" alt="A real INI file"></a>
</p>

These open real `.mdp` files in your browser. The first has a page, a shop, a moving solar system, data and a game that plays itself, in about 40 KB of text.

<p align="center">
<img src="assets/readme/sealed.svg" width="100%" alt="All of HTML, sealed off. Styles, forms, drawings and scripts stay inside the document, away from your files, the internet and other documents.">
</p>

A document that can do anything has to be kept in its place. Full HTML is shown in a sealed frame. Scripts stay off until you press **Run scripts**, each time you open the document, and then they run without a network. Pictures from other websites stay off until you ask for them, so nobody learns that you opened a document. The tests keep attacking that frame with every way out known to us.

<details>
<summary><b>Share an MDP file</b></summary>

GitHub shows an `.mdp` as plain text for now, so send people to the viewer instead. Put the GitHub link of any public file after `?src=`:

```
https://k8se10.github.io/md-plus-plus/?src=https://github.com/k8se10/md-plus-plus/blob/HEAD/docs/showcase.mdp
```

[Try that one](https://k8se10.github.io/md-plus-plus/?src=https://github.com/k8se10/md-plus-plus/blob/HEAD/docs/showcase.mdp), then swap in your own file. `HEAD` means the repository's default branch, whatever it is called.

GitHub only considers a new file type once it is widely used: its [language list](https://github.com/github-linguist/linguist/blob/main/CONTRIBUTING.md) asks for about 2,000 public files. Every public `.mdp` file helps.

</details>

<details>
<summary><b>Show MDP on your own site or in your own app</b></summary>

The format and the renderer are MIT, paid products included. The renderer needs no build step:

```js
import { renderMdp } from "./mdp-renderer.js";
const { fragment } = await renderMdp(text);
document.querySelector("#here").replaceChildren(fragment);
```

[Which files to copy, and how to run scripts safely](src/web/README.md) · [The format](docs/MDP_FORMAT.md)

</details>

<a id="formats"></a>

## Every format is welcome

<p align="center">
<img src="assets/readme/formats.svg" width="100%" alt="Word, OpenOffice, HTML, BBCode, Textile, MediaWiki, reStructuredText, RTF and XML convert into MDP and back out again.">
</p>

Open a forum post or a wiki page and edit it **as itself**: the same Bold button writes `[b]` in BBCode and `'''` in MediaWiki. Or expand it into MDP, which leaves the original untouched. MD++ asks once, before your first change, and can remember the answer.

When a format can't hold something, such as colours in reStructuredText, MD++ lists it before saving. All the converters are our own.

**Word and OpenOffice files too.** Open a `.docx` or `.odt`, change a sentence and save it. The rest of the document stays as it was, down to the comments and headers that MD++ doesn't show.

**Markdown isn't one language either.** MD++ recognises Obsidian, Pandoc, MultiMarkdown, Markdown Extra, kramdown, Quarto, MDX, MkDocs, GitLab, Discord, Reddit and Slack, and says how sure it is. Their wiki links, callouts and spoilers then show properly.

<a id="history"></a>

## Your work comes back

<p align="center">
<img src="assets/readme/history.svg" width="100%" alt="Four versions of a document. One section from Tuesday is restored into the current version, and everything else stays.">
</p>

- **Close MD++ whenever you like.** Your documents come back, unsaved text included, without a question.
- **A crash doesn't take your work.** Every edit goes into a log on your PC as you type.
- **History remembers past closing the file.** Compare any version with now, and restore one part or all of it.

It all stays in a folder on your PC. **File > Keep History** switches it off, and **Clear History of This File** deletes what is there.

<a id="ai"></a>

## Write with an AI, live

<p align="center">
<img src="assets/readme/ai.svg" width="100%" alt="You and an AI in the same document. The change it made is marked, with buttons to show, keep or undo it.">
</p>

Connect Claude Code or another AI app that speaks MCP, and it works in the document you have open while you type in it too. You see each change as it happens, marked, and can keep or undo it. Undoing the AI never removes what you typed.

It is off until you turn it on in the **AI** menu, and it asks before it reads or changes a document. [How it works](src/mcp/README.md)

<a id="status"></a>

## What works today

<img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> means our tests or we have seen it work in the real app. MD++ is new, so expect rough edges.

<p align="center">
<img src="https://raw.githubusercontent.com/k8se10/md-plus-plus/readme-live/works.svg" width="100%" alt="Live: every part of the table below with a sign for tested, partly tested, not tested or not built.">
</p>

| | Status |
|---|---|
| Editing, tabs, find and replace, encodings, 100 MB files | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| Rendered view, light and dark themes, glass | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| MDP: styles, drawings, packed files, full HTML, document types, mixed languages | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| BBCode, HTML, Textile, MediaWiki, reStructuredText, RTF, XML and plain text, both ways, and twelve Markdown variants | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| Word (`.docx`) and OpenOffice (`.odt`) files | <img src="https://img.shields.io/badge/Partly_tested-ffb067?style=flat-square" alt="Partly tested"> In MD++, and new Word files against the published schemas. Not yet opened in Word, LibreOffice or OpenOffice |
| Printing | <img src="https://img.shields.io/badge/Partly_tested-ffb067?style=flat-square" alt="Partly tested"> The preview, yes. On a real printer, not yet |
| Session, history and crash recovery | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| Command deck, quick commands, Do Anything, walkthroughs and lessons | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| Installer | <img src="https://img.shields.io/badge/Partly_tested-ffb067?style=flat-square" alt="Partly tested"> The portable copy, yes. A normal installation and fetching WebView2, not yet |
| Editing with an AI | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> With Claude Code |
| Updates | <img src="https://img.shields.io/badge/Partly_tested-ffb067?style=flat-square" alt="Partly tested"> Every step but a real download, which needs a Version 2 to exist |
| High-DPI, several screens and dragging files in | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> |
| Screen readers, high contrast | <img src="https://img.shields.io/badge/Not_tested-ff8fb8?style=flat-square" alt="Not tested"> |
| Colours for 59 programming languages, help while typing, spell check, word count, outline, folding, bookmarks, a side bar with a folder's files, finding in all of them, two documents side by side, comparing them | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> Comes with Version 2 |
| Formulas (TeX) and Mermaid diagrams, in View and on paper | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> Comes with Version 2 |
| Tables edited by their cells, pasted and dropped pictures | <img src="https://img.shields.io/badge/Tested-7bd88f?style=flat-square" alt="Tested"> Comes with Version 2. Pasting itself only with a clipboard made for the test |
| Live data in drawings | <img src="https://img.shields.io/badge/Not_built-66727a?style=flat-square" alt="Not built"> |
| Linux, Android, macOS | <img src="https://img.shields.io/badge/Not_built-66727a?style=flat-square" alt="Not built"> Planned for Version 3 |

Very large documents take a while to show as a page: about 12 seconds for 10 MB. The editor itself isn't affected. The details are in the [patch notes](PATCHNOTES.md).

<a id="build"></a>

## Build it

You need Windows, [CMake](https://cmake.org) 3.20 or later, and Visual Studio with **Desktop development with C++**.

```
git clone --recurse-submodules https://github.com/k8se10/md-plus-plus
cd md-plus-plus
cmake -B build -S . -DBUILD_TESTING=OFF
cmake --build build --config Release
```

Already cloned without `--recurse-submodules`? Run `git submodule update --init --recursive` once.

| In `build\Release` | What it is |
|---|---|
| `mdpp.exe` | The editor. Keep `WebView2Loader.dll` beside it |
| `mdpp-setup.exe` | The installer, with everything inside it |
| `mdpp-mcp.exe` | Connects AI apps to the open editor |
| `mdp2md.exe` | Writes a plain Markdown copy of an `.mdp`, for tools that need one |

<details>
<summary><b>Run the tests</b></summary>

They need Python 3 and take about seven minutes. One of them opens and drives the real app, so leave the PC alone meanwhile.

```
cmake -B build -S . -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

[What each test covers](tests/README.md)

</details>

<details>
<summary><b>How the code is laid out</b></summary>

The window, the editor and the formats are kept apart, so everything but the window is tested without one.

```mermaid
flowchart TD
    ui["ui: the window, glass, View mode"] --> editor["editor: Scintilla and files"]
    ui --> history["history: versions and recovery"]
    ui --> convert["convert: every format to and from MDP"]
    ui --> update["update: new versions"]
    ai["AI app"] --> mcp["mcp: live editing"] --> ui
    convert --> core["mdp and markdown: the MDP core"]
    web["web: the browser renderer"] --> core
    core --> gfm["cmark-gfm"]
```

Each folder has its own notes: [the map](src/README.md). The reasons behind the big choices are in [Decisions](docs/DECISIONS.md).

</details>

## Credits

<a href="https://www.scintilla.org"><img src="https://img.shields.io/badge/Scintilla_and_Lexilla-16233a?style=for-the-badge" alt="Scintilla and Lexilla"></a> <a href="https://github.com/github/cmark-gfm"><img src="https://img.shields.io/badge/cmark--gfm-16233a?style=for-the-badge" alt="cmark-gfm"></a> <a href="https://developer.microsoft.com/microsoft-edge/webview2/"><img src="https://img.shields.io/badge/WebView2-16233a?style=for-the-badge" alt="WebView2"></a> <a href="https://github.com/k8se10/isotherm-sans"><img src="https://img.shields.io/badge/Isotherm_Sans-16233a?style=for-the-badge" alt="Isotherm Sans"></a>

The editing component is **Scintilla** with **Lexilla**, by Neil Hodgson. Markdown is read by **cmark-gfm**, by John MacFarlane, GitHub and contributors. Pages are drawn by Microsoft's **WebView2**. The interface font is **Isotherm Sans**, based on Manrope. Each keeps its own licence, listed in [`LICENSE`](LICENSE).

## License

**The MDP format and renderer are [MIT](LICENSE-MIT)**, so anyone can build on them. **The app is free to use, change and fork, but never to sell**: neither MD++ nor a version of it may be charged for. That one limit means the app's [license](LICENSE) isn't "open source" by the OSI's formal definition. The same file lists which parts are which.

MD++ is independent. It isn't affiliated with or endorsed by GitHub, Microsoft or Notepad++.

**Author:** Kye Savage — k8se10@gmail.com

<p align="center">
<a href="https://www.youtube.com/@officialk8yt"><img src="https://img.shields.io/badge/OfficialK8-ff8fb8?style=for-the-badge&logo=youtube&logoColor=0a1120" alt="OfficialK8"></a>
<a href="https://ko-fi.com/officialk8"><img src="https://img.shields.io/badge/Support_on_Ko--fi-ffb067?style=for-the-badge&logo=kofi&logoColor=0a1120" alt="Support on Ko-fi"></a>
</p>
