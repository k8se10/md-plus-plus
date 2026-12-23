# src/setup/

The installer and the uninstaller: one program, `main.cpp`, built twice.

- `mdpp-setup.exe` carries the app's files inside itself, as a zip made by
  `tools/make_payload.cmake`. `mdpp-uninstall.exe` is the same without them.
- **Install:** for this user, in `%LOCALAPPDATA%\Programs\MD++`, so no
  administrator is asked for.
- **Portable copy:** everything in one folder, nothing in the registry. A `data`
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
