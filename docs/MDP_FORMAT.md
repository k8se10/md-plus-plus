# MDP format, version 1 (draft)

This specification is under the MIT License. Anyone may implement it.

MDP is short for Markdown Plus. An `.mdp` file is UTF-8 text: GitHub Flavored
Markdown, a few additions, and an optional data block at the end. Any Markdown file is already a valid `.mdp`.
`mdp2md` turns an `.mdp` into ordinary Markdown for GitHub and other tools.

## Versions

The format has its own version number, separate from any program's. MD++ Version 5
may still use MDP version 1, and a new MDP version may arrive between two editors.

- Versions are whole numbers. The number goes up when documents can say something
  new, not when a program or this text improves.
- A valid document stays valid in every later version.
- A reader leaves out what it does not know, and still shows the words.
- The number after `mdp-data` belongs to the layout of the data block alone.

| Version | Status | Brings |
|---|---|---|
| 1 | Draft; may change until it is final | Everything on this page |

## Things that are already Markdown

Use the forms GitHub accepts; they need no conversion: `<ins>` for underline,
`<sub>`, `<sup>`, `<details>` for spoilers, `> [!NOTE]` alerts,
`<div align="center">`, HTML tables for merged cells, `<dl>`, footnotes, maths.

## Document type

The first line may say what the document is:

```
<!--mdp-type webpage-->
```

Use `text`, `mixed`, `webpage`, `config`, `data`, `script` or `code`; other names
are allowed. The type describes the document and does not change how it is read.
Lines that a language wants first (`#!`, `<?xml`, `<!DOCTYPE`, `@echo off`, an
encoding comment) and blank lines may come before it, within the first four lines.

### Files in another language

With `lang`, the file **is** a file in that language, so its programs can use it as
it is, and the MDP is in its comments. The type line is in a comment too:

```
; <!--mdp-type config lang=ini-->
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
- never show embedded pages (`<iframe>`, `<object>`, `<embed>`), only links to them.

Other Markdown tools leave most of this out, GitHub included.

## Styling

```
Normal, <!--mdp color=red size=20-->large red<!--/mdp--> and normal again.
```

- An opening mark is `<!--mdp key=value key="two words"-->` on one line. The
  closing mark is `<!--/mdp-->`. Marks nest.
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

## Attachments

Refer to an attachment with `mdp:` and its path, in a link, an image, a
reference definition, or an HTML `src`, `href` or `poster` attribute:

```
![Logo](mdp:images/logo.png)
```

Spaces and parentheses in the path must be percent-encoded in the reference.

## Data block

The last thing in the file, starting and ending at the beginning of a line:

```
<!--mdp-data 1
file path="images/logo.png" size=68 sha256=<64 hex digits> encoding=base64
iVBORw0KGgo...
end
-->
```

- Each record is a header line, base64 lines, then `end`.
- `path` is relative with `/` separators. Absolute paths, `..`, characters
  Windows forbids and reserved device names are rejected, as are paths that
  differ only by letter case.
- `size` and `sha256` describe the decoded bytes. A record that does not match
  is skipped with a warning. Damage here never stops the text from opening.
- Unknown record types are skipped with a warning.
