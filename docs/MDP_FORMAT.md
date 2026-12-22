# MDP format, version 1 (draft)

This specification is under the MIT License. Anyone may implement it.

An `.mdp` file is UTF-8 text: GitHub Flavored Markdown, a few additions, and an
optional data block at the end. Any Markdown file is already a valid `.mdp`.
`mdp2md` turns an `.mdp` into ordinary Markdown for GitHub and other tools.

## Things that are already Markdown

Use the forms GitHub accepts; they need no conversion: `<ins>` for underline,
`<sub>`, `<sup>`, `<details>` for spoilers, `> [!NOTE]` alerts,
`<div align="center">`, HTML tables for merged cells, `<dl>`, footnotes, maths.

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
