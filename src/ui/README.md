# src/ui/

The Win32 app: windows, menus, dialogs and View mode. No parsing here.

- `key_bubble`: the glass bubble that flies to the deck while Alt is held.
- `tour`: a walkthrough that lights up one real control at a time, with a card and a
  timed script. `main_window_tour` is what it shows, in a tab of its own that goes
  when it ends. A new version adds its steps to `MainWindow::NewsSteps`; they come
  once, at the first start after the update. A card can offer choices that lead to other steps:
  `WordSteps`, `NotepadSteps`, `WebSteps` and `OnlyHereSteps` share the helpers in `TourKit`.
- `app.ico` and `document.ico` are made from `assets/icon-source.png` by
  `tools/make_icons.py`.
- `menu_style`: draws pop-up menus in the app's font and colours.
- `title_bar`: icon, menus, document name and window buttons in one row of our
  own. Windows still handles moving, snapping and resizing. The window has no
  `WS_SYSMENU`: with it, Windows draws its buttons on the glass behind ours. So
  the window menu is ours too.
- `main_window_update`: asks about new versions; `src/update` does the work.
- `main_window`: tabs, commands, loading and saving, import and export.
- `main_window_code` chooses the colours of a file, shows what a search finds, and opens `settings_window`
  ("Writing Settings").
- `side_bar`: a folder's files, and a search through all of them (`editor/file_search`, on a thread of its own). It
  opens nothing itself; `main_window_side` does. Its lists are standard ones, drawn by us. `Close` must run before
  `WM_QUIT` is posted: `PeekMessage` takes that one whatever it is asked for.
- `main_window_words`: the outline in the side bar, and the count of words. `editor/folding` finds the headings and
  `editor/prose` counts.
- `main_window_spelling`: when to check, and the menu with better words. `editor/spell_checker` does the work.
- `main_window_panes`: two documents side by side. Each pane has an editor and a browser of its own. `editor_`, `web_` and
  `Current()` always mean the active one, so the rest of the app need not know. `SwitchPane` swaps them without a trace, for work
  in the other pane; `ActivatePane` does it for the user. No document is ever in both. `editor/compare` finds what differs, and
  `EditorView::ShowCompared` shows it, with empty annotations as room.
- `command_layers`: the table of layers and commands, and which key runs each.
- `command_deck`: the hotbar that shows the active layer. `picker` is the pop-up
  for commands that need a choice.
- `command_finder` is the Do Anything box (Alt+/) and `command_search` decides what fits the
  typed words. `MainWindow::Findables` lists what it can reach.
- `quick_commands`: "table 3x4 in HTML" and the like. It reads the words and writes the element, with
  the converters doing the other languages. The "/" list and Do Anything only show what it understood.
- `icons`: our own icons, as shapes on a 24 by 24 grid.
- `theme`: every colour. Add colours there, not in the controls. `painter` has
  the drawing helpers and fonts.
- `glass`: transparency. Everything is drawn on a solid colour as before, and the
  last step in `Painter` (or `EditorView::SetGlass` for the editor) turns that
  colour into tinted glass over Windows' own blur. So draw through `Painter`: plain
  GDI leaves holes in the glass. `KeepSolid` is for standard text boxes.
- `field`: the look of every standard text box and list, in dialogs, the find bar and Do Anything.
  The room around the text is the control's own border, so Windows still does the rest.
- `lesson_panel` and `main_window_learn`: lessons, with the text and its page side by side. What is
  taught and how it is checked is in `src/learn`.
- `print_window`: Ctrl+P. `src/convert/print_page` makes the page, and the browser shows its preview.
  The page's policy lets no script of a document run; only one line of ours does, which says when the
  preview has closed. Each preview has a number, as changing between View and Edit closes one too.
- `tab_strip`, `status_bar`: standard Windows controls with their painting
  replaced, so they keep their accessibility. `mode_switch` is the View / Edit
  switch.
- Dark menus use an undocumented Windows setting, looked up at run time in
  `theme.cpp`. Without it they are just light.
- `background`: work that takes long, on a thread of its own. `Meanwhile` waits for it with
  the window answering and a box that can cancel. The work owns a copy of the text and never
  touches the window; its result comes back as a message or from `Meanwhile`, and is dropped
  if something else is shown by then. Nobody waits for it when the app closes.
- `web_view` and `view/`: View mode. The page and the renderer from `docs/` are
  compiled into the app and served to WebView2 at a made-up address. Documents
  are untrusted: full HTML shows in a sealed frame with a process of its own, its
  scripts run only when the user says so (never through an AI), and links open
  outside the app. See `src/web/README.md`.
- `history_window`, `attachments_window`, `import_export`, `dialog`: dialogs,
  built in code.
- `session`: which documents were open. Unsaved text is not in it but in each
  document's history log. `editor/file_watcher` notices changes by other programs.
- `settings`: recent files, window position and options. `MDPP_DATA_DIR` moves
  all app data elsewhere; the tests use it.

`src/main.cpp` starts the app, or hands its files to a window that is already
open. `--new-window` prevents that.
