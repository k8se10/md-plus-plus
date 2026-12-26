# src/editor/

- `editor_view`: the only code that talks to Scintilla. One view for each
  side of the window, and one Scintilla document per tab. Files packed in an `.mdp` are hidden lines at the end;
  searching, formatting and the caret stop before them.
- `gpu_surface`, `gpu_*.hlsl`: the editor's text on glass, drawn and tinted by the graphics
  card and shown with DirectComposition. `EditorView` does the same on the processor when
  there is no card, after five lost ones, over remote desktop, or with `gpu=0` in
  `settings.ini`. The shader and `TintPixels` in `ui/glass.cpp` must stay the same;
  `glass_test` compares them for every colour, and `graphics` in `app_test.py` compares
  pictures of the real app. With solid colours Scintilla draws straight to the window,
  also with the card.
- `text_file`: encoding detection, exact round trips and safe saving. Saving
  writes a temporary file, copies the old file's permissions and streams to it,
  then renames once. `ReplaceFile` is not used: if the app is killed during it,
  the file can be missing.
- `markdown_edits`: what the formatting commands do to text. Needs no window.
- `languages`: programming languages: their files, words and comment marks, which Lexilla lexer colours them, and
  what each of its styles looks like. A new one belongs in its table. `AddLanguage` reads the user's own.
- `compare`: which lines and words of two texts differ, from `history/diff`, and where to leave room.
- `file_search`: words in all text files of a folder. Plain searches agree with Scintilla's about case and whole
  words. Needs no window.
- `prose` and `spell_checker`: what in a document is meant to be read, and Windows' spell checker on a thread of its
  own. It gets the whole text with spaces for all that is not prose, and remembers each line, so only new ones are checked.
- `folding`: where Markdown, MediaWiki and Textile fold; Lexilla does the programs. What is folded is kept with
  the tab, since Scintilla forgets it whenever a document is shown or even made. Packed files are hidden lines
  outside every fold, and `HideMarked` hides them again after anything that shows lines.
- `tables`: Markdown tables by their cells. The lines of one in and out, with the columns lined up.
- `typing`: what `Enter` adds, how a text is indented, and comments. Needs no window.
- `markup_colors`: colours for the markup formats, and the colours people give
  their words. Needs no window. Only text near the screen is coloured.
