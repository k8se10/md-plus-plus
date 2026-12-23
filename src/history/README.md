# src/history/

Keeps every version of a document, so work survives a crash and an old part can be
restored by itself. Nothing here needs a window.

- `log`: one append-only file for each document. An edit is stored as "replace this
  range", and every record has a checksum, so a damaged or half-written end never
  harms what came before it. The layout is at the top of `log.h`.
- `recorder`: writes the log while a document is open. A small `.unsaved` file beside a
  log says that it holds work no file has, so the start never reads every log.
- `diff`: which lines two versions share. The History window restores one part with it.

The logs are in local app data, or beside a portable copy, and never in the document.
Files over 20 MB are not recorded. `tests/history_test.cpp` covers damaged logs too.
