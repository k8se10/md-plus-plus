# src/setup/

The installer and the uninstaller: one program, `main.cpp`, built twice.

- `mdpp-setup.exe` carries the app's files inside itself, as a zip made by
  `tools/make_payload.cmake`. `mdpp-uninstall.exe` is the same without them.
- **Install:** for this user, in `%LOCALAPPDATA%\Programs\MD++`, so no
  administrator is asked for.
- **File types** (`file_types`): installing takes `.mdp` and only offers MD++ for the
  others. The app's own window (`src/ui/file_types_window`) asks which of those it should
  open. What a type was before is kept in the registry and put back. Windows guards
  an app that the user chose themselves (`UserChoice`); MD++ never works around that,
  and opens Windows' settings instead.
- **Right-click menu** (`edit_menu`, [`src/shell`](../shell/README.md)): "Edit with MD++",
  added by the first install and by a tick in the same window. In Windows 11's first
  menu where Windows allows it, else under "Show more options".
- **Portable copy:** everything in one folder, nothing in the registry unless the user
  chooses file types or the right-click menu. A `data`
  folder beside `mdpp.exe` is what makes a copy portable
  (`platform::PortableFolder`).
- **Prerequisites:** the C++ runtime is built in. WebView2, which Windows 11 has,
  is fetched from Microsoft if missing, and only run if Microsoft signed it.
  Without it the app still edits.
- **Removal** deletes only the files named in `files.txt`, so anything the user put
  there stays. A program cannot delete itself, so a copy in the temporary folder
  does the work, and Windows' command line deletes that a few seconds later.
- Files are put in place with the updater's all-or-nothing step
  (`update::PutInPlace`).

It also puts the interface font, Isotherm Sans, in a `fonts` folder for the user.

Without questions: `--quiet [--to FOLDER] [--portable] [--desktop]`. A quiet
portable copy needs `--to`.

`install` has no window and is tested by `tests/setup_test.cpp` in a scratch folder
and registry key.
