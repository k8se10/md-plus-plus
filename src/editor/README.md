# src/editor/

- `editor_view`: the only code that talks to Scintilla. One view, and one
  Scintilla document per tab. Files packed in an `.mdp` are hidden lines at the end;
  searching, formatting and the caret stop before them.
- `text_file`: encoding detection, exact round trips and safe saving. Saving
  writes a temporary file, copies the old file's permissions and streams to it,
  then renames once. `ReplaceFile` is not used: if the app is killed during it,
  the file can be missing.
- `markdown_edits`: what the formatting commands do to text. Needs no window.
- `markup_colors`: colours for the markup formats, and the colours people give
  their words. Needs no window. Only text near the screen is coloured.
