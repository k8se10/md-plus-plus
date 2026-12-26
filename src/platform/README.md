# src/platform/

Small Windows helpers for the other folders: handles that close themselves, UTF-8 and
UTF-16, error texts and the clipboard.

It also decides where the app keeps its data, and nothing else may:

| | Settings | History, updates, View's own files |
|---|---|---|
| Installed | `%APPDATA%\MD++` | `%LOCALAPPDATA%\MD++` |
| Portable, with a `data` folder beside the app | `data` | `data` |
| Tests | `MDPP_DATA_DIR` | `MDPP_DATA_DIR` |

`spelling` is Windows' spell checker, and `clipboard_picture` makes picture files of what is on the clipboard.
