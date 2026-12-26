# MD++ guide

Everything the app does and how to reach it. If you'd rather be shown, use
**Help > Show Me Around**. If you'd rather learn by doing, use [Help > Learn](#learn).

[Learn](#learn) · [Find anything](#find-anything) · [Quick commands](#quick-commands) · [View and Edit](#view-and-edit) · [Writing code](#writing-code) · [Two documents](#two-documents-side-by-side) · [Outline](#outline-and-word-count) · [Spelling](#spelling) · [Folders](#folders-and-finding-in-files) · [Tables](#tables) · [Pictures](#pictures) · [Formulas](#formulas-and-diagrams) · [The command deck](#the-command-deck) · [MDP extras](#mdp-extras) · [Other formats](#other-formats) · [History](#history) · [Encodings](#encodings-and-line-endings) · [Look](#look) · [Print](#print) · [AI](#work-with-an-ai) · [Install](#install-update-remove) · [Shortcuts](#shortcuts) · [Problems](#if-something-is-wrong)

## Learn

**Help > Learn** has short lessons and walkthroughs. No account, no internet, and nothing
to know beforehand.

**Lessons** teach you a language by writing it. You type on the left and the page on the
right follows. MD++ looks at what your text *does*, so your own words count, not only the
example.

![A lesson: the text on the left, its page on the right](../assets/readme/app-learn.png)

- **Show me** (or `F1`) types the answer for you. **Let me try** takes it out again.
- **Next** goes on (`Ctrl+Enter`), **Skip** passes over a step, and **Back** goes back.
- **Leave** (or `Esc`) ends the lesson at any time. MD++ remembers where you were.
- At the end, **Keep my page** makes what you wrote a document of your own.

| Subject | Lessons |
|---|---|
| MD++'s own | Markdown Plus |
| Documents | Markdown, Textile, reStructuredText |
| The web | HTML, CSS, SVG drawings |
| Forums and wikis | BBCode, MediaWiki |
| Diagrams and formulas | Mermaid, TeX maths |
| Files that programs read | JSON, YAML, INI, XML |
| Searching | Search patterns (regular expressions) |

**Walkthroughs** show the real app and are for watching. There is one for first steps, one
each if you come from Word, from Notepad++, or from forums, wikis and websites, and one
about what only MD++ does and one about what is new in Version 2. The first card at the first start asks where you come from.

You can also type `/learn html` on an empty line, or "learn html" in Do Anything.

## Find anything

Press `Alt+/`, or click **Do anything** at the top, and type. The box finds every command, open document, recent file,
heading and line number. Everyday words work: "todo" finds Tasks.

## Quick commands

Say what you want and MD++ writes it. **On an empty line, type `/`**, then some words, then
`Enter`. The list shows what you will get before you choose it.

| Type | You get |
|---|---|
| `/table 3x4` | A table with 3 columns and 4 rows |
| `/table Name, Price, Stock` | A table with these titles |
| `/checklist milk, eggs and bread` | Three boxes to tick. `list` and `steps` work the same way |
| `/heading My holiday` | A heading. `section` makes a smaller one |
| `/link example.org Our website` | A link. `picture` works the same way |
| `/warning The plate is hot` | A coloured box. Also `note` and `tip` |
| `/hidden Answer: it was the cat` | Words that show after a click |
| `/red Hello` | Words in a colour. Also `bold`, `italic`, `underline` and `highlight` |
| `/diagram Order, Pack, Send` | Boxes with arrows, as a Mermaid diagram. Also `chart Rent 60, Food 40` and `formula` |
| `/progress 70 Painting the shed` | A bar that fills |
| `/timeline 2020 Start, 2024 Growth` | Events in order, as a Mermaid diagram |
| `/calendar march` | A month, as a table |
| `/keys Ctrl+S` | Keys that look like keys |
| `/letter`, `/recipe`, `/cv`, `/invitation`, `/meeting notes`, `/week plan`, `/readme` | A whole page to fill in |
| `/code python`, `/line`, `/date` | Code, a line across, today's date |

- **In any language:** end with "in HTML", "in BBCode", "in Textile", "in wiki" or "in rst", or press
  `Tab` to go through them. Without that you get the language of the document. Where a language has
  nothing quite like it, the list says what you get instead.
- **Small slips are fine:** "tabel 3 by 4" works.
- **You only wanted a slash?** `Esc` leaves everything you typed as text. **Edit > Ask After / on an
  Empty Line** turns it off, and **Edit > Insert by Asking** opens the same list anywhere.
- **Do Anything** (`Alt+/`) understands the same words. In a file that is not markup, such as a program, name the
  language there: "table 2x2 in HTML".

## View and Edit

Markdown and MDP files open as a page. Press `Ctrl+E`, or use the switch at the top
right, to change to the text and back. Other text files open in the editor; the
markup formats can be shown as a page with `Ctrl+E` too.

- **Before your first change** to a file in another markup format, Markdown
  included, MD++ asks: keep that format, or start an MDP document from it? The
  original stays as it is. **View > Ask About Formats Again** forgets remembered
  answers.
- **Scripts in a document** are off until you press **Run scripts**, each time you
  open it. They get no network and none of your files.
- **Pictures from the web are off** until you press *Show pictures*, because loading
  one tells its website that you opened the document. View > Always Load Pictures
  from the Web turns that on for good. Pictures beside the document always show.

## Writing code

A program, script or settings file opens as text, in colours. MD++ knows 59 languages, from Python
and C++ to JSON, SQL and Dockerfiles, by the file's name or by its first line, such as `#!/bin/bash`. The status bar
says which one. **Format > Language for Colours** chooses another, or none.

- **`Enter` keeps your place.** A new line starts as far in as the last, goes one step further
  after `{` or Python's `:`, and in Markdown it goes on with your list. `Enter` on an
  empty item ends the list. With `Shift` it is only a new line.
- **Brackets and quotes** close themselves in code, and the partner of the one beside the caret lights up.
- **`Ctrl+/`** turns the selected lines into comments, and back again. It is also **Edit > Comment Out or Back**.
- **Find** (`Ctrl+F`) marks every place it finds and says where you are, such as "3 of 17".

- **Fold** what you are not working on: click the arrow beside a heading, a block of code or a function, or press
  `Ctrl+Shift+[` and `Ctrl+Shift+]`. **View > Fold** has **Fold All** and **Unfold All**. A search opens what it finds.
- **Bookmark** a line with `Ctrl+F2` or a click just right of its number, and go through them with `F2` and `Shift+F2`.
  **Edit > Bookmarks** has **Remove All Bookmarks**. They come back with your documents at the next start.

**Edit > Settings for Writing** (`Ctrl+,`) has the font, its size, how wide a tab is, whether the Tab
key types spaces, and a tick to turn off each of these helpers. You see every change at once. A file that already
has an indentation of its own keeps it.

**A language that MD++ doesn't know:** describe it in a small text file, in `%APPDATA%\MD++\languages`
or, for a portable copy, in `data\languages`. End its name with `.ini` and start MD++ again.

```ini
name=My Script
files=*.mys;*.myscript
like=Lua
comment=--
block=--[[ ]]
words=begin end repeat until
types=number text
```

Only `name` and `files` are needed. `like` is a language that looks alike; without it, that is C++.

## Two documents side by side

`Ctrl+\` puts the document you had open before beside this one, and takes it away again. If there is only one, MD++ asks which
to add. Click a side to work in it, or press `F6`. Drag the space between them to make one wider, and close a side with the × above
it. Each side can show its text or its page. **Scroll Both Together** ties them together.

**Compare Two Documents** colours what differs and leaves room so that equal lines stay level.

- Blue lines are changed, with the words that differ marked. Green lines are only on that side.
- `F8` and `Shift+F8` go through the differences. The bar above says how many there are, and whether only the line endings differ.
- **Take the Other Version Here** replaces the difference at the caret. It can be undone like any other change.

All of it is in **View > Two Documents**, and a right-click on a tab has **Show Beside This Document** and
**Compare with This Document**.

## Outline and word count

`Ctrl+Shift+O` shows the headings of the document in the side bar. Click one to go there; the one you are in is marked. It works in
View too.

The status bar says how many words the document has, and how many of them you selected. Click it, or use **View > Word Count**, for letters,
paragraphs and the time it takes to read. Code, addresses and marks do not count.

## Spelling

A red jagged line marks a word that Windows' dictionary doesn't know. **Right-click it** for better words, or press `F7`
to go from one to the next and pick from the same menu. There you can also add a word to your dictionary, which other
apps use too, or ignore it until you close MD++.

Code, links, tags, file names and words in capitals are left alone, and so are programs and logs. The word
you are writing is not marked before it is finished.

**Edit > Spelling** has **Check Spelling** to turn this off, and **Language of the Dictionary** to choose another one. Languages missing from that
list come with Windows' own settings, under **Language & region**. Nothing you write leaves your PC.

## Folders and finding in files

**File > Open Folder in Side Bar** shows a folder's files on the left. Click a file to open it and a folder
to unfold it. New and deleted files show up by themselves. Dropping a folder on the window works too, and MD++ remembers it.
`Ctrl+Shift+E` hides the side bar and brings it back; drag its edge to make it wider.

`Ctrl+Shift+F` finds words in every file of that folder. Results come as you type.

- Click a place to go there, or use `F4` and `Shift+F4` for the next and the previous one.
- **Case**, **Word** and **Regex** work as in the find bar. The box below them takes kinds of file, such as `*.md; *.txt`.
- Text you have not saved yet counts as it is now. Pictures and programs, files over 20 MB, hidden folders and
  folders such as `.git` and `node_modules` are left out.

Right-click a file to show it in File Explorer or copy its path.

## Tables

Type `/table Name, Price` on an empty line, or write the first two lines yourself. Then forget the `|`:

- **`Tab`** goes to the next cell and lines the columns up. After the last one it adds a row. `Shift+Tab` goes back.
- **`Enter`** goes to the row below, or adds one. In an empty last row it ends the table.
- **Format > Table**, also on a right-click in a table: **Add a Row Below**, **Add a Column to the Right**, **Delete This Row**,
  **Delete This Column**, **Column to the Left**, **Column in the Middle**, **Column to the Right**, and **Line Up the Columns**.

## Pictures

Copy a screenshot or a picture and press `Ctrl+V`, or drop a picture file on the text. The words between `[` and `]` say what it
shows, for people who cannot see it.

- In an `.mdp`, a Word or an OpenOffice document the picture goes into the document itself, so there is nothing to send along.
- Beside a `.md` file, a pasted picture becomes a file with the document's name, such as `notes-picture.png`.

A picture can have 10 MB. **File > Packed Files** lists those in the document.

## Formulas and diagrams

Both are drawn in View and on paper, as on GitHub, without a network.

- **A formula** goes between dollars: `$x^2$` in a sentence, `$$x^2$$` on a line of its own. The commands are those of TeX, such as
  `\frac{1}{2}`. Money is left alone: "$5 and $6" stays as it is. If a sentence is read as a formula by mistake, write `\$`.
- **A diagram** is a block of code called `mermaid`, with words such as `a[Order] --> b[Pack]`. Flowcharts, timelines, pies,
  sequences, plans and more work. It follows the light or dark theme.

**Easiest:** type `/diagram Order, Pack, Send` or `/formula` on an empty line, or take the lessons in **Help > Learn**.

## The command deck

The bar above the text. Click a command, or hold `Alt` and press its letter.
`Alt` and a number switches to another set. Tap `Alt` to use the arrow keys and
`Enter` instead. A command that already applies to your text is lit, and running it
again takes the formatting off.

| Set | Commands |
|---|---|
| **1 Text** | **B**old, **I**talic, **U**nderline, **S**trike, **C**ode, Lin**k** (K), Colour (**T**), Highlight (**M**), Size (**X**), Fo**n**t (N), Raised (**P**), Lowere**d** (D) |
| **2 Blocks** | Heading 1, 2, 3 (**A**, **S**, **D**), **P**aragraph, **B**ullets, **N**umbers, **T**asks, **Q**uote |
| **3 Insert** | **A**ttach file, **T**able, **C**ode block, **I**mage, **N**ote, Spoiler (**D**), Line (**R**), Drawin**g** (G), **Q**uick |
| **4 Lines** | Move **u**p, Move dow**n** (N), **D**uplicate, Delete (**X**), **J**oin, **S**ort, **I**ndent, Unindent (**W**), Upper case (**K**), **L**ower case, **T**rim ends |
| **5 File** | **N**ew, Open (**D**), **S**ave, Save **a**s, Histo**r**y (R), **P**acked files, **I**mport, E**x**port (X), To MDP (**C**) |

In View the first set is **Reading**: Edit (**D**), Find (**S**), **C**opy, Select
**a**ll, Zoom **i**n, Zoom o**u**t (U), Actual size (**R**).

**Change a letter:** right-click the command. **View > Reset Command Keys** brings
the usual ones back. `Alt` with F, E, V, O and H opens the menus.

## MDP extras

MDP is short for Markdown Plus: Markdown, and everything it leaves out, in one text
file. [What is an .mdp file?](../README.md#what-is-mdp) builds one step by step.

- **Colour, highlight, size, font:** select words, then use set 1.
- **Pack a file inside:** set 3, Attach file. **File > Packed Files** lists, saves
  out and removes them.
- **Draw:** set 3, Drawing, puts in a small animated SVG to change.
- **The version:** saving writes `<!--mdp-type mdp=1-->` at the top, so any program knows
  which version of MDP to read. View doesn't show it, and formatting leaves it alone.
- **Say what the document is:** **Format > Document Type**. With a language, such as
  INI, the file stays a working file in that language and the MDP lives in its
  comments. Formatting commands are off there, since they would break it.

The rules of the format are in [MDP_FORMAT.md](MDP_FORMAT.md).

## Mixing languages

In an MDP document you can mix what you know: `[b]BBCode[/b]`, `'''wiki'''`, Textile and
reStructuredText work next to Markdown, even on one line.

Some marks mean different things in two languages. MD++ then goes by what is around them,
and draws a **jagged yellow line** below, as if to ask "is this right?". Right-click it to
choose the language. For anything else, select it and right-click.

In long documents the yellow lines come a moment after you stop typing.

## Other formats

| To | Do this |
|---|---|
| Start a BBCode, HTML, Textile, MediaWiki, reStructuredText or RTF file | **File > New in Another Format** |
| Bring one into MDP | **File > Import into MDP**, or open it and use **Convert This File to MDP** |
| Get a copy in another format | **File > Export a Copy** |
| Change what an open document is saved as | **File > Save As**, with another file type |

MD++ lists what the other format can't hold before it saves.

### Word and OpenOffice

Open a `.docx` or `.odt` like any other file. It opens in View; `Ctrl+E` edits its words as
Markdown Plus, and saving writes them back into the same document.

- Paragraphs, list items and table cells you did not change stay exactly as Word or OpenOffice wrote
  them. Those you did change keep their spacing, indents, borders, numbering and comments. So does what
  MD++ does not show, such as comments, headers and page settings. The status bar says when there is any.
- If you add something the document can't hold, MD++ lists it before saving.
- The document's fonts, sizes, colours, highlights, tables, pictures and footnotes come along.
  Pages, columns and text boxes are not laid out as on paper.
- Not supported: the old `.doc`, documents with a password, and files over 20 MB. New documents are
  written as `.docx` and `.odt`, not as templates or files with macros.

### XML

An `.xml` file opens as text, and MD++ never changes it on its own. `Ctrl+E` shows its data as
lists and tables. **Convert This File to MDP** makes a document of that.

**Which Markdown is this?** The status bar says, with how sure MD++ is, such as
"Obsidian 97%". Click it, or use Format > Which Markdown Is This, to choose another. A file that looks like GitHub's is shown
exactly as GitHub shows it.

## History

`Ctrl+Shift+H` opens it. Pick a version to compare it with the text you have now,
then restore one part or everything. Restoring can be undone like any other change.

- Closing MD++ keeps your open documents and unsaved text. Closing a **tab** asks
  about unsaved changes. **View > Reopen Documents at Start** turns this off.
- **File > Keep History** switches it off, and **Clear History of This
  File** deletes what is there.
- Files over 20 MB have no history, colours, wrapping or View.
- It is stored in `%LOCALAPPDATA%\MD++`, or in the `data` folder of a portable copy.
  It contains text you deleted, so clear it before you give that folder to someone.

## Encodings and line endings

The status bar shows both; click them to change them. **Format > Reopen with
Encoding** reads the file again another way when letters look wrong. **Save with
Encoding** changes the file, and warns if a letter can't be stored that way.

## Look

![MD++ in the light theme](../assets/readme/app-light.png)

- **View > Theme:** like Windows, light or dark.
- **View > Theme > Glass Tint:** how much shows through. 100% is solid.
- See-through windows need Windows 11 22H2 or later with transparency effects on.
  Otherwise the window is solid.
- `Ctrl` with `+`, `-` and `0` zooms the text.
- **View > Show Whitespace** shows spaces and tabs, and **View > Command Deck** hides or
  shows the deck.

## Print

**File > Print** or `Ctrl+P` opens a preview, on white paper even in the dark theme. Choose
your printer there, or "Save as PDF".

- **View or Edit:** the switch at the top chooses between the finished page, which it starts
  with, and the text as you write it, in the editor's colours. Files without a View, such as
  programs, print as text.
- Scripts in a document do not run on paper, so what they would draw is missing.
- Pictures from the web are only there if **View > Always Load Pictures from the Web** is on.
- Files over 20 MB cannot be printed. Printing needs the WebView2 Runtime, as View does.

## Work with an AI

1. Turn on **AI > Let AI Apps Connect**.
2. **AI > How to Connect an AI App** shows the program to add. For Claude Code:
   `claude mcp add mdpp -- "C:\path\to\mdpp-mcp.exe"`
3. Ask your AI app to work in the document you have open. MD++ asks you before it
   reads or changes it. **AI > Allow AI in This Document** says yes beforehand.

Its changes are marked. **Show**, **Keep** or **Undo** each one, or all of them, and
**Pause** or **Stop** it at any time; a paused AI cannot read, change or save the document. It works only on this PC. What the AI reads
goes to the AI app you chose, under that app's own terms.

## Install, update, remove

- **Install:** [download](https://github.com/k8se10/md-plus-plus/releases/latest) the installer and run it. It needs no administrator. If Windows
  says it protected your PC, choose **More info > Run anyway**: the installer has no paid certificate. **Portable copy**
  keeps everything in one folder instead. The app's font is put in a `fonts` folder,
  free to use anywhere.
- **Open files with a double-click:** `.mdp` files open with MD++ once it is installed.
  **File > Files That Open with MD++** asks which other kinds should, such as Markdown
  or settings files, and takes any other ending you type. Untick one to give it back to
  the app it had. Where you chose an app before, Windows lets only you change that, and
  MD++ offers to open the right page of its settings. Works for a portable copy too:
  untick everything before you delete it.
- **Right-click a file > Edit with MD++** opens it ready to type in, not rendered, and
  works for several files at once. The installer adds it, and a tick in **File > Files
  That Open with MD++** adds or removes it. If Windows 11 does not let it into the first
  menu, it is under **Show more options**; MD++ says so when you tick it.
- **From a script:** `mdpp-setup.exe --quiet [--to FOLDER] [--portable] [--desktop]`.
  A quiet portable copy needs `--to`.
- **Update:** MD++ looks for a new version at the start and asks before installing it.
  **Help > Check at Every Start** turns that off, and **Help > Check for Updates** looks now.
- **Remove:** in Windows' **Installed apps**. Delete the folder of a portable copy.
  Your own documents stay.

## Shortcuts

| Keys | What they do |
|---|---|
| `Ctrl+P` | Print |
| `Alt+/` | Do anything. On a keyboard where the slash needs Shift, hold that too |
| `Ctrl+E` | View or Edit |
| `Ctrl+N`, `Ctrl+O`, `Ctrl+S` | New, open, save |
| `Ctrl+Alt+S`, `Ctrl+Shift+S` | Save as, save all |
| `Ctrl+W` | Close the tab |
| `Ctrl+Tab`, `Ctrl+Shift+Tab` | Next tab, previous tab |
| `Ctrl+F`, `Ctrl+H`, `F3`, `Shift+F3` | Find, replace, next, previous |
| `Ctrl+Shift+F`, `F4`, `Shift+F4` | Find in files, next place, previous place |
| `Ctrl+\`, `F6` | Side by side, go to the other document |
| `F8`, `Shift+F8` | Next difference, previous difference |
| `F7` | Next misspelled word |
| `Ctrl+Shift+E`, `Ctrl+Shift+O` | Side bar, outline |
| `Ctrl+G` | Go to line |
| `Ctrl+F2`, `F2`, `Shift+F2` | Set or remove a bookmark, next, previous |
| `Ctrl+Shift+[`, `Ctrl+Shift+]` | Fold here, unfold here |
| `Ctrl+/` | Comment out the selected lines, or back |
| `Ctrl+,` | Settings for writing |
| `Ctrl+B`, `Ctrl+I`, `Ctrl+U`, `Ctrl+K` | Bold, italic, underline, link |
| `Ctrl+Z`, `Ctrl+Y` | Undo, redo |
| `Ctrl+X`, `Ctrl+C`, `Ctrl+V`, `Ctrl+A` | Cut, copy, paste, select all |
| `Ctrl+Shift+H` | History |
| `Alt+Z` | Word wrap |
| `F5` | Reload from disk |

## If something is wrong

| What you see | What to try |
|---|---|
| View isn't available | It needs Microsoft's WebView2 Runtime, which Windows 11 has. Editing works without it |
| The window isn't see-through | Turn on **Transparency effects** in Windows' settings, and lower the glass tint |
| Letters look wrong | **Format > Reopen with Encoding** |
| A page is missing its game, chart or buttons | Press **Run scripts** above it |
| A formula or diagram shows as text | It has a mistake, which the line below it names. A `$` for money can stay: a formula has no space inside its dollars |
| Code has no colours, or the wrong ones | **Format > Language for Colours**. Files over 20 MB have none |

Anything else? [Open an issue](https://github.com/k8se10/md-plus-plus/issues).
