# Markdown Plus (MDP) v1

This specification is under the MIT License. Anyone may implement it.

MDP is short for Markdown Plus. An `.mdp` file is UTF-8 text, with or without a byte order mark: GitHub Flavored
Markdown, a few additions, and an optional data block at the end. Any Markdown file is already a valid `.mdp`.
`mdp2md` turns an `.mdp` into ordinary Markdown for GitHub and other tools.

## Versions

The format has its own version number, separate from any program's. MD++ Version 5
may still use Markdown Plus v1, and Markdown Plus v2 may arrive between two editors.

- Versions are whole numbers, written as in "Markdown Plus v1". The number goes up when documents can say something
  new, not when a program or this text improves.
- A document states the version it is written in, on its first line (below). A
  program that saves an `.mdp` adds it if it is missing, and never lowers it.
- A document without one is read as version 1, so any Markdown file still is an `.mdp`.
- A reader that meets a newer version says so.
- A valid document stays valid in every later version.
- A reader leaves out what it does not know, and still shows the words.
- The number after `mdp-data` belongs to the layout of the data block alone.

| Version | Status | Brings |
|---|---|---|
| 1 | Final, 2026-12-24 | Everything on this page |

Final means that what a version 1 document says will not change. This page may still be
made clearer, and mistakes in it corrected.

## Things that are already Markdown

Use the forms GitHub accepts; they need no conversion: `<ins>` for underline,
`<sub>`, `<sup>`, `<details>` for spoilers, `> [!NOTE]` alerts,
`<div align="center">`, HTML tables for merged cells, `<dl>`, footnotes, maths.

## Document type

The first line says which version of MDP the document is written in, and may say
what the document is:

```
<!--mdp-type webpage mdp=1-->
```

`<!--mdp-type mdp=1-->` gives the version alone. The line is about the document, so
converting leaves it out. Programs keep attributes they do not know.

Use `text`, `mixed`, `webpage`, `config`, `data`, `script` or `code`; other names
are allowed. The type describes the document and does not change how it is read.
Lines that a language wants first (`#!`, `<?xml`, `<!DOCTYPE`, `@echo off`, an
encoding comment) and blank lines may come before it, within the first four lines.

### Files in another language

With `lang`, the file **is** a file in that language, so its programs can use it as
it is, and the MDP is in its comments. The type line is in a comment too:

```
; <!--mdp-type config lang=ini mdp=1-->
; # Server settings
;
; Restart after **any** change.

[network]
port=8080
;port=9090
```

- A comment on a line of its own, starting at the beginning of the line and with
  a space after its mark, is MDP text. So is a mark with nothing after it, as an
  empty line. `;port=9090` has no space: it is a setting that is switched off.
- Everything else is shown as code in that language, comments after code included.
- With `lang=html` the file is a page and shown as full HTML.
- With `lang=xml` (or `svg`, `xhtml`) a `<!-- comment -->` alone on its line is MDP text.
- In CSS and in languages a reader does not know, everything but the type line is code.
- Such a file has no data block: it would not be valid in the other language.
- JSON has no comments, so it cannot carry a type line. JSONC and JSON5 can.
- A type line works in a file of any name, `settings.ini` included.

## Full HTML

A document may use any HTML, including `<style>`, forms, inline SVG and
`<script>`; `website.mdp` is a whole site in one file. As in Markdown, a blank
line inside an HTML element starts Markdown again, except inside `<style>`,
`<script>`, `<pre>` and `<textarea>`.

Documents are untrusted, so a program that shows them must:

- show such a document apart from itself, with no access to its own pages,
  storage or files, or leave out what it cannot isolate;
- run scripts only after the reader agrees, and again for each opening;
- give running scripts no network access;
- not load pictures, video, sound or styles from other sites until the reader agrees,
  in documents without full HTML too: loading one tells its site who opened the
  document. Files on the document's own site may load;
- never show embedded pages (`<iframe>`, `<object>`, `<embed>`), only links to them.

Other Markdown tools leave most of this out, GitHub included.

## Styling

```
Normal, <!--mdp color=red size=20-->large red<!--/mdp--> and normal again.
```

| Key | Value |
|---|---|
| `color`, `background` | A CSS colour name, or `#` and hexadecimal digits as in CSS |
| `size` | A whole number from 6 to 200, in CSS pixels |
| `font` | The name of a font, up to 100 bytes: letters of any script, digits, spaces and `-_.+`. A reader without that font uses its own |
| `markup` | A language, see *Mixed languages* |

- A key or value that is not in this table has no effect; the words still show.
- A `background` around everything in a table cell is the colour of the cell.
- A viewer may show a colour lighter or darker where it could hardly be seen on its page.
- An opening mark is `<!--mdp key=value key="two words"-->` on one line. The
  closing mark is `<!--/mdp-->`. Marks nest.
- A style covers everything between its marks: the rest of the paragraph, and any
  headings, paragraphs, list items and table cells after it. Without a closing mark
  it runs to the end of the document. Code blocks keep their own look.
- Marks are removed **before** the Markdown is parsed, so a line may start with
  one. A mark alone on its line acts as a blank line. Where removing a mark
  would join two runs of `` ` ``, `*`, `_` or `~`, an empty comment is left.
- Marks inside code blocks and code spans are ordinary text.
- A mark cannot contain a backtick, a line break, `<` or `-->`.
- Markdown cannot express these styles, so conversion removes the marks, keeps
  the text and reports which properties were dropped.

## Drawings

A fenced block whose first word is `mdp-svg` is drawn in place:

````
```mdp-svg name=banner alt="A spinning logo" width=100%
<svg viewBox="0 0 10 10">...</svg>
```
````

`name`, `alt` and `width` are optional. Conversion writes `banner.svg` and
links it as an image, adding the SVG namespace if it is missing. CSS and SMIL
animation inside the SVG is kept.

## Other markup languages

A fenced block can hold text in another markup language, which is shown as if it had
been written in Markdown:

````
```mdp-bbcode
[b]Better Rivers[/b] by [url=https://example.com]Anna[/url]
```
````

| First word of the fence | Language |
|---|---|
| `mdp-bbcode` | BBCode |
| `mdp-textile` | Textile |
| `mdp-wiki`, `mdp-mediawiki` | MediaWiki |
| `mdp-rst` | reStructuredText |
| `mdp-xml` | XML |

HTML, CSS and SVG need no block: they work anywhere, as in Markdown.

XML is data more often than text. A list of like elements is shown as a table, and anything
else as a list of names and values. Entities that a document defines for itself are not
expanded, and nothing it points to is loaded.

This is for whole passages. A few words need no block either; see *Mixed languages*.

- The block becomes MDP before anything else is read, so a style around it applies to
  it, and `mdp:` addresses work in it.
- It may stand in a list or a quote. Inside, only its own language counts: `**` in
  BBCode is two stars.
- Its footnotes are its own; the same number elsewhere is another footnote.
- The result is as untrusted as the rest of the document.
- Elsewhere, and in a program that does not know the language, it is a code block that
  can still be read.

## Mixed languages

In a document that states its version, the other languages also work in the middle of the
text, even several on one line:

```
[b]Forum bold[/b], '''wiki bold''', "a Textile link":https://example.com
```

Marks that belong to one language only are read as that language. What was written
inside them is still MDP. Nothing counts in code, in raw HTML blocks or after a
backslash.

**Conflicts.** Some marks mean different things: `*word*` is italic in Markdown and bold in
Textile, and lines that start with `# ` are titles in Markdown and a numbered list in
Textile and MediaWiki. The nearest mark that belongs to one language only decides:

1. on the same line,
2. else in the same paragraph,
3. else in the paragraph before or after,
4. else, the language with the most such marks in the document, if it has more than Markdown.

Without any, it is Markdown. A single `# ` line is always a title. An editor should show
where it guessed, and let the writer settle it.

**Settling it.** A mark says which language its text is in, and then only that language
counts there:

```
<!--mdp markup=textile-->*bold*<!--/mdp-->
```

The languages are `markdown`, `bbcode`, `textile`, `wiki` and `rst`. Around whole lines, such
as a list, the two marks stand on lines of their own.

## Attachments

Refer to an attachment with `mdp:` and its path, in a link, an image, a
reference definition, or an HTML `src`, `href` or `poster` attribute:

```
![Logo](mdp:images/logo.png)
```

Spaces and parentheses in the path must be percent-encoded in the reference.

## Data block

Normally the last thing in the file, starting and ending at the beginning of a line:

```
<!--mdp-data 1
file path="images/logo.png" size=68 sha256=<64 hex digits> encoding=base64
iVBORw0KGgo...
end
-->
```

- Each record is a header line, base64 lines, then `end`.
- `path` is relative with `/` separators, and at most 200 bytes long. Absolute paths, `..`, characters
  Windows forbids and reserved device names are rejected, as are paths that
  differ only by letter case.
- `size` and `sha256` describe the decoded bytes. A record that does not match
  is skipped with a warning. Damage here never stops the text from opening.
- Unknown record types are skipped with a warning.
- **Text after the block belongs to the document**, as if the block were not there.
  Other programs add a line at the end of a file without knowing about the block, and
  that must cost neither the line nor an attachment. A program that writes the block
  puts it last again.
- There may be more than one block, after a merge for example. Read them all; a file
  that is there twice with the same content is one file.
- **Conflict marks** that Git left inside a block (`<<<<<<<`, `=======`, `>>>>>>>`)
  are skipped with a warning, and the records on both sides are read. If they hold
  different files under one path, the first is used, with a warning.
- A record without its `end` costs that record only.
- A block shown as an example inside a code fence is text.
