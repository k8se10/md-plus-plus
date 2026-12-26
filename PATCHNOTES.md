# PATCHNOTES

## Version 2 — in progress

The complete editor: what people expect of a top editor and Version 1 still lacked. The ports to Linux, Android and
macOS move to Version 3.

**Added**
- **Formulas and diagrams are drawn**, in View and on paper: `$x^2$`, `$$x^2$$` and `mermaid` blocks, as on GitHub. MathJax and Mermaid run without a network, in a sealed frame of their own. Chemistry (`\ce{H2O}`), units and the alphabets of ℝ and 𝓛 are included. A few rare chemical arrows and bonds (`<=>>`, dashed bonds) are not drawn yet and say so. The web renderer has them too.
- **Tables without lining up a single `|`.** `Tab` goes from cell to cell and `Enter` from row to row, adding rows as needed. Format > Table does the rest.
- **Paste a screenshot** with `Ctrl+V`, or drop pictures on the text. An `.mdp` keeps them inside; beside a `.md` they become files.
- **A walkthrough of what is new**, once after the update, and in Help > Learn whenever you like.
- **Colours for programming languages.** 59 of them, such as Python, C++, JavaScript, JSON, SQL and Dockerfiles, known by the file's name or its first line. The status bar says which, and Format > Language for Colours chooses another. You can describe a language of your own in a small text file (`docs/GUIDE.md`).
- **Help while typing.** `Enter` keeps the indentation, goes on with a list and ends it on an empty item. In code it goes further in after `{` or Python's `:`, and brackets and quotes close themselves. The partner of a bracket lights up.
- **`Ctrl+/` comments out** the selected lines, or brings them back, with the marks of the file's language.
- **Settings for Writing** (`Ctrl+,`): the font, its size, the width of a tab, spaces or tabs, and a switch for each helper, shown as you change them. A file's own indentation wins unless you say otherwise.
- **A side bar with a folder's files** (File > Open Folder in Side Bar, `Ctrl+Shift+E`). It notices new and deleted files by itself.
- **Find in files** (`Ctrl+Shift+F`): every place in a folder, as you type, with `F4` to go through them. Unsaved text counts.
- **Spell check** with Windows' own dictionaries: a red line below the word, better words on a right-click or `F7`. It leaves code, links, tags and names alone, and nothing leaves your PC.
- **Two documents side by side** (`Ctrl+\`), as text or as pages, and scrolling together if you like.
- **Comparing two documents**: changed words marked, equal lines level, `F8` to go through the differences and one command to take the other side's version.
- **Right-click a tab** to close it, show it beside this document, compare it, or find it in File Explorer.
- **An outline of the headings** in the side bar (`Ctrl+Shift+O`), and **the number of words** in the status bar, also of what you selected. Click it for the rest.
- **Folding.** Headings, blocks of code, functions and the like fold with the arrow beside them, with `Ctrl+Shift+[` and `Ctrl+Shift+]`, or all at once.
- **Bookmarks.** `Ctrl+F2` marks a line, `F2` goes to the next. They come back with your documents at the next start.
- **Find marks every match** and says where you are, such as "3 of 17".

**Changed**
- The status bar counts selected characters, not bytes.

**Fixed**
- Selected words were invisible in the line with the caret.

**Docs**
- **The tests no longer get in the way.** `tests/apart.py` runs them on a hidden desktop, where their windows cannot be seen or take the keyboard. The app test always goes there by itself.

## Version 1 — 2026-12-24

The first release of MD++ and of its format, **Markdown Plus v1**, which is now final.

- Markdown opens as a page like GitHub's, and `Ctrl+E` turns it into a fast editor for any text file.
- One `.mdp` file holds colour, moving drawings, whole web pages, other markup languages and packed files.
- Word, OpenOffice, HTML, BBCode, Textile, MediaWiki, reStructuredText, RTF and XML, both ways.
- Type `/` and what you want, or learn 16 languages by writing them.
- Your work comes back after a crash, one part at a time if you like. An AI can edit along, if you let it.

Everything in it, and what is not tested or missing:

**Docs**
- `CLAUDE.md`/`AGENTS.md` gained a new "THE MDP VISION" section recording the long-term roadmap beyond v1: an eventual `.MDP` container format (Markdown as the mandatory backwards-compatible fallback layer, plus metadata/asset/history layers), attached-file/metadata support, non-linear "surgical" version history for granular recovery (not just linear undo), crash-resilient persistent history, real-time-visible AI/MCP-driven editing, and a game-inspired contextual command-layer keyboard UI (mouse stays fully usable) with formatting exposed as first-class UI. Explicitly recorded as intent, not locked architecture — v1 scope (editor core, View/Edit split, GFM preview, converters) is unchanged and remains the near-term build target; each MDP-vision piece needs its own dated, locked decision before implementation.
- Decided: Version 2 is about porting MD++ to Linux, Android and macOS. No iOS. Nothing of it is built yet. Word, OpenOffice and XML move into Version 1.
- **New README** with animated panels, pictures of the real app and an honest table of what is tested. `tools/make_readme_art.py` draws the panels.
- **New graphics in the README**: quick commands and lessons move in panels of their own, the pictures of the app are new, and two more panels are live: what works, drawn from the README's own table, and the commits and changes of the last 14 days.
- **The README's hero and numbers are live.** `tools/make_readme_live.py` counts them from the source, the history and GitHub's releases, and `readme-live.yml` redraws them every hour. The test suites had already fallen behind (22 shown, 25 real).
- **The README counts public MDP files**, at least those that can be found: in GitHub's code search and in `docs/mdp-places.txt`, which anyone may join. Only files that say they are Markdown Plus count, and copies count once. MD++ and the renderer report nothing. `mdp-count.json` on the `readme-live` branch has the number for widgets. The hourly job is live. **Known limit:** GitHub's search answered it with "too many requests" both times it was reached, so for now only the listed places are counted.
- **A guide** (`docs/GUIDE.md`) to every feature and shortcut, an index of all docs, a map of the code, and notes for the folders that had none. Outdated notes corrected.
- The MDP format and the editor have separate version numbers. Help > About shows both, and `docs/MDP_FORMAT.md` lists the format's.
- **Every `.mdp` says which version of MDP it is written in**, on its first line. MD++ adds it when saving, formatting leaves it alone, and a document newer than the program knows is shown with a warning.
- MDP's full name is **Markdown Plus**. The app shows the format as **Markdown Plus v1**. The README has a "What is an .mdp file?" section that builds one a click at a time.
- `LICENSE` now lists Isotherm Sans.
- `docs/DECISIONS.md` added: tracked record of the decisions locked on 2026-12-22 for the core app and MDP. Listing a decision there does not mean it is implemented.

**Added**
- **Word (`.docx`) and OpenOffice (`.odt`) files open, edit and save.** They open in View and are edited as Markdown Plus. Saving writes only the paragraphs, list items and table cells that changed. Those keep their own spacing, indents, page breaks, borders, numbering, bookmarks and comments, and a new paragraph looks like the one before it. MD++ then reads the result back, and gives up an old look rather than change what your text says. The other paragraphs, and everything MD++ does not show, such as comments and headers, stay as they were. What the format cannot hold is listed first. Save As, Import, Export and "Keep Word or expand into MDP" work as for the other formats, and Files That Open with MD++ lists them. Tested in the real app, with thousands of damaged files, and new Word files against the published schemas. **Not yet opened in Word, LibreOffice or OpenOffice**: none is on the PC used for testing.
- **XML.** `.xml` files get colours, a View that shows data as lists and tables, and conversion both ways. They open as text and never ask about formats. An `.mdp` can hold an `mdp-xml` block, or be an XML file itself (Format > Document Type > Data (XML)). The format stays Markdown Plus v1.
- **Lessons: learn a language by writing it.** Help > Learn has 16 short courses: Markdown Plus, Markdown, HTML, CSS, SVG drawings, BBCode, MediaWiki, Textile, reStructuredText, Mermaid diagrams, TeX formulas, JSON, YAML, INI, XML and search patterns. You type on the left and the page on the right follows. MD++ checks what the text does, so your own words count. It gives a hint when you are stuck, and **Show me** types the answer. It remembers where you were, and what you made can become a document. Diagrams and formulas are checked but not drawn yet, as in View.
- **Walkthroughs for where you come from.** The first card asks: new to this, Word, Notepad++ or another editor, or forums, wikis and websites. Another one shows what only MD++ does.
- **Print**, with `Ctrl+P` or File > Print: a preview on white paper, any printer, or a PDF. A switch chooses between the finished page (View, the default) and the text in the editor's colours (Edit). Scripts in a document never run there. Tested up to the preview in the real app, **not yet on a real printer**.
- **More quick commands:** `/progress 70`, `/timeline`, `/calendar march`, `/keys Ctrl+S`, `/learn html`, and whole pages to fill in: letter, meeting notes, recipe, CV, invitation, week plan and readme.
- **Quick commands: say it and it is there.** On an empty line, type `/` and what you want: `/table 3x4`, `/table Name, Price`, `/checklist milk, eggs and bread`, `/link example.org Our website`, `/red Hello`, `/diagram Order, Pack, Send`. The list shows what you will get. "In HTML", "in BBCode" and so on, or `Tab`, writes it in another language, and where a language has nothing quite like it the list says what comes instead. Small slips are understood, one undo takes it out, and `Esc` leaves what you typed as text. Do Anything (`Alt+/`), the deck (Insert, Quick) and Edit > Insert by Asking understand the same words. The walkthrough shows it. Edit > Ask After / on an Empty Line turns the `/` off.
- **Every font that RTF, Word and OpenOffice files name comes along**, in any script, as do highlights. The font that most of a document is in is stated once.
- **Large Word files are readable in both themes.** Tried on two real plans of 5 to 6 MB of text with over 200 tables each. Coloured table cells keep their colour, in View and when saved. Text whose colour can hardly be seen on the page, such as near-black on the dark one, is shown lighter or darker; the document is not changed. The soft black and the sizes that most of a file's text and tables have are no longer repeated at every paragraph and cell.
- **Known limits:** a Word or OpenOffice table that you give another number of columns loses its borders and widths, and MD++ asks before it saves that. No old `.doc`, no documents with a password, none over 20 MB, and no page layout, columns or text boxes. Saving one change to a 2 MB document takes 2 to 3 seconds.
- **Long work no longer holds up the window.** Import, export, turning a file into MDP and saving in another format now run beside it. After a moment a small box says what is happening and can cancel it. Exporting a 15 MB `.mdp` to HTML used to freeze MD++ for 9 seconds; now the longest pause is about 0.2 s. The View of long documents in other formats is made the same way. The yellow lines under mixed languages now work up to 20 MB; the limit was 512 KB. Tested in the real app, cancelling and closing halfway included. `tests/freeze_test.py` measures it.
- **The graphics card draws the editor's glass.** A full redraw on a 2560 x 1600 screen takes 1.1 ms instead of 8.3 ms, a scroll step 2 ms instead of 15 ms, and a key press 12 ms instead of 20 ms. The picture is the same to the last pixel, tested in the real app while resizing and after a lost graphics card. Without a usable card MD++ draws as before; `gpu=0` in `settings.ini` forces that. View mode was already drawn by the card.
- **The core's tests also run on Linux** (`tests/core`), with address checks, coverage and a fuzzer. They found the freezes under Fixed. A new test keeps the guide true to the app's menus, keys and command deck; four things were missing from it.
- **Other markup languages inside an `.mdp`**: a block that starts with ``` ```mdp-bbcode ```, `mdp-textile`, `mdp-wiki` or `mdp-rst` is shown like the rest of the document, in lists and quotes too (`docs/MDP_FORMAT.md`).
- **Mix languages in one line.** BBCode, wiki, Textile and reStructuredText marks work in the middle of an MDP document, without a block. Where a mark means different things in two languages, MD++ goes by the same line, then by what is around it, and draws a **jagged yellow line** below it; right-click to choose the language. Tested in the real app. Ordinary Markdown files are read as before.
- **Whole documents come into MDP from all six formats.** Tested in the real app with one realistic file each: imported, shown, saved, edited and opened again. New: footnotes from Textile, MediaWiki, reStructuredText and RTF; BBCode lines and videos; Textile pictures with descriptions; wiki definitions and categories; reStructuredText fields, drawn tables and definitions; RTF lists, code and letters of other alphabets. **Pictures inside RTF and HTML files are packed into the `.mdp`.** What cannot come along is said.
- **MDP as a library**, MIT: safe HTML from the C++ core with a C interface (`src/library`), and an npm package for browsers and Node.js, ready but not published. Tested with thousands of attacks, and against the browser renderer on every document here.
- **Markdown Plus v1, final** (`docs/MDP_FORMAT.md`): Markdown plus text styling, in-document SVG drawings and packed attachments.
- `mdp2md`: converts `.mdp` to ordinary Markdown with a folder for drawings and attachments. Refuses to overwrite without `--force`, reports dropped styling, and still converts the text when attachments are damaged. **Verified live:** converted `docs/showcase.mdp` and rendered the result through GitHub's own Markdown service with no MDP syntax left over.
- Web renderer (`docs/mdp-renderer.js`), the same C++ core compiled to WebAssembly, with an allowlist sanitiser. **Verified live** in Edge, including hostile documents.
- Showcase page (`docs/index.html`) that displays a real `.mdp` and its source, and opens `.mdp` files from disk or a public GitHub link.
- Converter tests: every GFM spec example passes through unchanged, 40,000 randomly mangled documents (also run under AddressSanitizer), and hostile sizes and paths.
- CTest wiring that runs the vendored `cmark-gfm` against its own CommonMark/GFM spec, extension, regression and pathological-input suites, built with MD++'s compiler settings.

- Scintilla 5.7.0 and Lexilla 5.6.0 vendored from the official archives and built as static libraries. A test drives a real Scintilla window with every bundled language.
- **The desktop editor.** Everything below was driven in the real app by `tests/app_test.py`, except where listed under "Not tested yet".
  - Tabs, find and replace (including regex), recent files, word wrap, zoom, go to line, and opening files in a window that is already running.
  - UTF-8 with or without BOM, UTF-16 LE/BE and ANSI are detected, can be overridden, and save back byte for byte, with their line endings.
  - Notices within seconds when another program saves an open file, such as a live `.ini`, and asks: load the new version, keep yours, or always load new ones. It waits while you type or work in another window, and a file saved again with the same text is no news. Also warns when the chosen encoding cannot store a character.
  - A 100 MB file opens in about 0.25 s on the development PC. Files over 20 MB have no wrapping, colouring, history or View mode.
- **View mode** (WebView2). Markdown and MDP open rendered; `Ctrl+E` switches to editing. The showcase renders about 0.4 s after launch.
- **Everything open comes back.** Closing MD++ keeps the list of open documents, which one you were in, where you were in each, and all unsaved text, never-saved documents included, without asking. They stay until you close their tab, which still asks about unsaved changes. If a file with unsaved changes was changed by another program meanwhile, it asks which to keep. View > Reopen Documents at Start turns it off. With several windows, the first one keeps the list and the others ask before closing.
- **History and crash recovery.** Every edit goes to a checksummed log in local app data. Unsaved work, including never-saved documents, is offered again after a crash. Long stretches of typing get a version at least every five minutes. The History window compares any version with the current text and restores one part or everything.
- **Converters** between MDP and BBCode, HTML, Textile, MediaWiki, reStructuredText, RTF and plain text, both ways. File > Import, Export and Convert This File to MDP; exporting lists what the target format cannot hold and asks first. All but plain text also get a rendered view with `Ctrl+E`. Tested with 30,000 mangled documents and 200 KB runs of single tokens.
- **Command deck.** A bar like a game's hotbar shows one layer of commands at a time, each with its key. `Alt`+letter runs a command, `Alt`+number switches layers, holding `Alt` lights the keys, and everything can be clicked. Commands that already apply to the text at the caret are lit, and pressing them takes the formatting off. Right-click a command to change its key. The layers fit what you are doing: Text, Blocks, Insert, Lines and File while writing; Lines and File for other text files; Reading and File in View mode. The same commands are in the Format menu. `Ctrl+B`, `Ctrl+I`, `Ctrl+U` and `Ctrl+K` always work.
- **Do anything (`Alt+/`).** One box finds every command, open tab, recent file, heading and line number. Everyday words work ("todo" finds Tasks), and so do small typing slips.
- **Usual shortcuts stay as they are elsewhere.** `Alt`+F, E, V, O and H open menus. Highlight is now `Alt+M` and History `Alt+R`; the build fails if a command takes a menu's key.
- **Arrow keys for everything.** Tap `Alt` to go to the deck, then use the arrows and `Enter`. No letters to learn.
- **Typing never runs a command.** Letters, digits and space only do with `Alt` or `Ctrl`; typed after an accidental tap on `Alt`, they go into the document. `AltGr` always types.
- **New icons**, drawn for MD++ in two tones, with one colour for each layer.
- **Every format is edited as itself.** In BBCode, HTML, Textile, MediaWiki, reStructuredText and RTF files the formatting commands write that language, and what it cannot express is dimmed. File > New in Another Format starts one, and "Turn this into MDP" is one step away.
- **Edit together with an AI, live.** An AI application such as Claude Code connects through `mdpp-mcp.exe` (MCP) and works in the documents you have open, while you type in them too. Its changes appear as it makes them and are marked; show, keep or undo each one, or all of them, and undoing never removes what you typed. Pause or stop it at any time. It is off until you switch it on in the new AI menu, and asks before it reads or changes a document. It can also open and start documents, switch views and run app commands such as save and export.
- **Full HTML in MDP, sealed.** Styles, forms, inline SVG and scripts now work instead of being dropped. Such a document is shown in a frame of its own, cut off from the app, your files and other documents. Scripts stay off until you press Run scripts, each time you open it, and then get no network; web pictures are off meanwhile, embedded pages show as links, and a link opened then is shown in full first. HTML files are viewed as they are, and turning one into MDP keeps these parts. **Tested** with a document that tries every way out known to us, against listeners that record anything that arrives, and with a script that never ends.
- **One document with everything**, `docs/experience.mdp`: writing, the same text in seven languages, a moving solar system, a shop, a tower defence game that plays itself, a chart drawn from a table in the text, and packed files. About 40 KB and no outside parts. The game and chart need Run scripts.
- **A whole website in one file**, `docs/website.mdp`: three pages in Markdown, HTML, CSS, SVG and JavaScript.
- **Choose which files open with MD++.** File > Files That Open with MD++ lists the kinds, such as Markdown, settings files and code, and takes any other ending. `.mdp` is ticked from the start, and the installer gives it to MD++ right away. Unticking puts back what was there. Where you chose an app in Windows before, only you can change that, so MD++ offers to open the right settings page (that page itself is not tested yet).
- **Edit with MD++ in the right-click menu**, for any file and several at once, ready to type in. It is in Windows 11's own menu where Windows allows that: until MD++ has a paid signature, only on PCs in developer mode. Elsewhere it is under "Show more options". The installer adds it, and File > Files That Open with MD++ has a tick for it.
- **Several files chosen in Explorer open in one window**, also when MD++ was not running.
- **The + beside the tabs works.** Clicks went through it to the window behind. It also lights up under the mouse now.
- **Polish, with nothing moved:** text boxes and lists in every window, the find bar and Do Anything are rounded like the buttons, with the text in the middle, and light up while you type in them. Code stands out from the glass in View mode, in both themes. Comments and the line that says a file is an MDP are quieter in the editor. History says "Today" and "Yesterday", and shows scroll bars only when there is something to scroll. The Packed Files window says what it is for.
- **Keep the format or expand it into MDP.** Before your first change to a Markdown, BBCode, HTML, Textile, MediaWiki, reStructuredText or RTF file, MD++ asks whether to edit that file or start an MDP document from it, leaving the original untouched. It can remember the answer for each format; View > Ask About Formats Again forgets it. Reading a file never asks, and nor do plain text and code.
- **Save As converts** between MDP and the other formats if you want it to, and lists what the other format cannot hold.
- **Colours while editing.** Marks, headings, bold, links and code are coloured in every markup format, and words with a colour or highlight show it, adjusted if it would be too faint to read.
- **Line commands** for any text file: move, duplicate, delete, join, sort, indent, change case and trim. They never touch packed files.
- **A glass bubble shows where the keys go.** Hold `Alt` and it flies from your text to the command deck; press a key and it snaps onto that command; let go and it flies back. It never takes a click or slows typing, leaves when `Alt` is meant for something else (menus, column selection, other windows), and stays still if Windows' animations are off.
- **Other kinds of Markdown.** MD++ recognises Obsidian, Pandoc, MultiMarkdown, Markdown Extra, kramdown, Quarto, MDX, MkDocs, GitLab, Discord, Reddit and Slack, and says how sure it is in the status bar ("Obsidian 97%"). View then shows what GitHub would not: wiki links, highlights, callouts, admonitions, definitions, abbreviations, raised and lowered text, spoilers and more; expanding, exporting or saving as MDP turns them into MDP. Click the status bar to choose another kind. Files that look like GitHub's are shown exactly as GitHub shows them, and reading never changes a file. Components, includes, citations and live code are left as they are.
- **Files without a telling name.** A `.txt` file, or one without an extension, that is clearly Markdown, BBCode, HTML, Textile, MediaWiki, reStructuredText or RTF gets its colours and a View. It still opens as text.
- **A walkthrough** at the first start: the window dims around one real thing at a time while the app types, formats, switches to View and converts a forum post by itself, and one step is yours to do. Skip or `Esc` leaves at any point, and Help > Show Me Around brings it back. Updates can show what they brought in the same way, once. It stays away if you opened a file, and does not glide if Windows' animations are off. Two steps answer "What is an .mdp file?": a page gets colour and a moving drawing while you watch.
- **One-click installer**, `mdpp-setup.exe`: no administrator, and everything the app needs. A **portable copy** from the same installer keeps the app, settings and history in one folder. Removing MD++ leaves your own files alone. **Verified live:** portable install, use and removal. The normal install was tested only against a scratch folder and registry, and fetching WebView2 not at all. It is not signed with a Windows certificate, so SmartScreen may warn.
- **New app icon**, and one for `.mdp` files.
- **Isotherm Sans** is the app's font, in menus and dialogs too. It is built in, so nothing needs installing, and it is first in the list when choosing a font for your own text. The installer puts the font files in a `fonts` folder, free to use anywhere (SIL OFL).
- **Menus in the app's look**, still ordinary Windows menus underneath.
- **Own title bar.** Icon, menus, document name and window buttons share one glass row. Dragging, double-clicking, snapping, Alt+letter, F10 and the window menu work as usual.
- **Document types.** The first line of an `.mdp` can say what it is: text, mixed, webpage, config, script or code (Format > Document Type). **An `.mdp` can also be a working file in another language**, with the MDP in its comments: `docs/settings.mdp` is a real INI file and reads as a manual. Formatting commands are off there, since they would break the file. **Verified live:** Windows' own INI functions and Python's parser read a saved one, and Python runs an `.mdp` script.
- **Versions are whole numbers**, starting with Version 1: Help > About MD++, the file's properties, and the release tags (`v1`, `v2`).
- **Updates**, brought over from MW32011NCP: finds new versions, asks, checks size, SHA-256, signature and version, installs all or nothing, and offers to restart. Help > Check at Every Start turns the check off. Tested without a network: version rules, signatures, installing, undoing and finishing an interrupted installation. A real download is untested until there is a Version 2.
- **Liquid glass.** The window is see-through: Windows blurs what is behind it, and tabs, tiles and buttons lie on it as softly lit glass, with a clear blue accent. View > Theme > Glass Tint sets how much: a dark tint in dark mode, white in light mode, and 100% is solid. Needs Windows 11 22H2 or later with transparency effects on; otherwise, and in contrast themes, it stays solid. Dialogs and text boxes are always solid.
- **Light and dark themes** using GitHub's page colours, for the editor, View mode, menus and dialogs. Follows Windows, or choose in View > Theme. High contrast uses your Windows colours.
- A View / Edit switch beside the tabs; tabs with close buttons, unsaved dots, middle-click closing and dragging; pickers for colour, size and font that work like the deck; a status bar you can click to change line endings and encoding; and an app icon.
- **Packed files.** Insert > Attach file packs a file into an `.mdp` and links it. File > Packed Files lists, saves out and removes them. The packed data is hidden while editing, and searching or formatting never touches it.

**Not tested yet**
- Screen readers and high contrast.
- A normal installation on a fresh PC, and fetching WebView2.
- Printing on a real printer, and Word and OpenOffice files in Word, LibreOffice or OpenOffice.

**Known limits**
- In Edit mode, very dark text colours without a highlight look faint in the dark theme when the window is very see-through.
- Programming languages are not coloured in the editor yet. Maths and Mermaid show as text.
- Page layout and Windows drawings in RTF, and wiki templates, are not converted. Templates are kept as their source, and MD++ says when a picture is left out. Tables inside tables are kept as HTML.

**Investigated, not resolved**
- WebView2 renderer trial: measurements recorded in `docs/DECISIONS.md`. Fast enough for normal files; 10 MB documents use too much memory without chunked loading.

- Plain `.mdp` rendering on GitHub: mapping the extension to Markdown in `.gitattributes` does not work. In 19 public files doing this with other extensions, GitHub left the Markdown unconverted.

**Fixed**
- The deck's Link command works in BBCode documents. It was greyed out.
- Italic, bold or struck-out line breaks, common in Word files, made the rest of the document italic and showed stray `</em>` marks.
- Highlighted words could not be read in the dark theme: white on yellow. They are now dark or white, whichever suits the highlight, unless the document states a colour.
- **No more freezes on odd files.** A long line full of marks that are never closed could stop MD++ for many seconds: mixed languages (`[b][`, `'''\`, `"a":/b`), Textile's `%{`, wiki and BBCode links, and other Markdowns (`{+`, `>!`, `](`; 15 seconds for 1 MB, now under half a second). Results are the same as before on 350,000 random documents, except for the fix below.
- A reStructuredText line that began with a form feed could keep MD++, and the web renderer, busy for ever. Five characters were enough. Found with random input.
- An unfinished colour mark in front of another one gave the editor a range that ran backwards.
- With solid glass (100% tint), what an AI wrote while the PC's screens were off could be missing on waking until the next repaint. The editor is now drawn again when the screens change. Not yet seen with real screens waking.
- Moving the window from a screen with larger scaling to one with smaller left the row of tabs too tall.
- Do Anything finds every command of the menus. Find, copy and paste, zoom, switching tabs, Exit, some encodings and turning Markdown variants into MDP were missing. Format > Which Markdown Is This is new in the menus. A test keeps the lists the same.
- When an AI asked for a document that was not on screen, the question stayed hidden if it could already edit the one that was. Questions now always show first. Found with a real AI.
- Documents with drawings or other full HTML had a solid background in the dark theme. They are on glass now, like the rest.
- "Show next" could stay in the AI bar in View mode, where it does nothing.
- A file in which you typed and then undid everything was opened again at the next start, as if it had unsaved work.
- MD++ crashed if another program closed it while one of its questions was open. It now stays until you have answered.
- Several BBCode blocks after each other on one line stay blocks. From the fifth on, they turned into a code block.
- Saving an `.mdp` that holds nothing but a line such as `#!/bin/sh`, without a line break, glued the version to that line, and it could not be read back.
- **Text added after the packed files no longer breaks them.** It is part of the document now, and MD++ puts the packed files last again when it next writes them. Git conflict marks, a file packed twice and a cut-off record no longer cost the other files either.
- **Colour and size carry on** through following paragraphs, headings, list items and table cells until the closing mark. They used to stop at the first paragraph without a word.
- **One damaged byte could cost most of a document's history.** Only the versions up to the next whole text are skipped now, whole texts are written more often, and a copy of the damaged log is kept. Tested by damaging a log of 1,000 edits in 400 places.
- A history log written by a newer MD++ is left alone. An older one used to overwrite its start.
- **Renaming or moving a file outside MD++ keeps its history**, on the same drive.
- **Redo brings an AI's text back marked as the AI's**, so Undo all finds it.
- **A paused AI can no longer read, save or export the document.** Pause used to stop only its edits.
- BBCode export writes text sizes on the 1 to 7 scale that forums use, and lists what it drops: picture descriptions, code languages, and pictures and links that need a full web address. MediaWiki, plain text and RTF had quiet losses too.
- A long plain text file could keep one processor core busy after a jump into the middle of it.
- In Edit mode, words on a coloured highlight could be unreadable, or cut holes in the glass. They now always stand out, and a highlight too dark for the light theme is shown lighter. The file is not changed.
- Switching to View a second time could show the editor's text through the page.
- `Ctrl+Z`, `Y`, `X`, `C`, `V` and `A` did nothing in Edit mode. `Ctrl+Shift+Z` now also redoes.
- `Alt`+letter did not open menus while writing.
- The app needed Microsoft's C++ runtime, which a fresh Windows does not have. It is built in now.
- Save As with another format's file name wrote Markdown into that file.
- Settings edited by hand in a Windows editor were misread because of their line endings.
- Being killed in the middle of a save could leave no file at its usual place, because Windows' `ReplaceFile` moves the old file away first. Saving now uses a single rename and keeps permissions, attributes, creation time and the download mark. Found and checked by killing the app during 60 saves.
- The README's example viewer link assumed a branch called `main`, so it failed for repositories that use `master`. It is now a real link that opens the viewer, and uses `HEAD`, which works for both.

**Changed**
- **Do Anything moved from `Ctrl+P` to `Alt+/`.** `Ctrl+P` prints, as in every other editor. `Ctrl+Shift+P` does nothing now.
- **Long documents no longer hold up the page.** The renderer reads them in a Web Worker (`docs/mdp-worker.js`), in View mode, on the web viewer and on your own site, which needs that file too. Without a worker it works as before. **Tested** in Edge and in the app's own View on Windows, and in Chrome on Linux, sealed frame included.
- **Pictures from the web wait for you**, in the app and on the web page, because loading one tells its website that you opened the document. Press Show pictures, or turn on View > Always Load Pictures from the Web. READMEs with badges look barer until then.
- Long documents are laid out as you scroll instead of all at once: a dense 1 MB one shows 0.85 s after launch instead of 1.7 s, a 15 MB one 7.5 s instead of 17 s.
- The MDP format and renderer are now MIT-licensed so any site or app can adopt them. The MD++ app stays source-available with no commercial charge.
- `cmark-gfm` is now configured as a static library only; MD++ never ships its DLL.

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
