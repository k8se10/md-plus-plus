# tests/

```
cmake -B build -S . -DBUILD_TESTING=ON
cmake --build build --config Release
python tests/apart.py ctest --test-dir build -C Release --output-on-failure
```

Needs Python 3, and takes about seven minutes. To run only one, add `-R name`.

**Go on working meanwhile.** `apart.py` runs a command on a hidden desktop of its own: its windows are
real, but they cannot be seen, take the focus or get your keys. It gives way to other programs and uses
half of the processors. The clipboard is still yours, so a test must never copy anything. **`app` drives the real app** and always goes there
by itself; it needs someone signed in. `app_test.py ... --show` runs it in view, on another screen than the
main one if there is one.

| Test | Covers |
|---|---|
| `app` | The real app: files, encodings, View, history, formats, the deck, the walkthrough, a 100 MB file |
| `web_renderer` | The renderer in Microsoft Edge (Chrome on Linux), with and without its worker, and documents that try to break out of their frame |
| `setup`, `update` | Installing, removing and updating, in a scratch folder and without a network |
| `mixed` | Languages mixed into MDP: what is found, guessed and chosen, with 30,000 random documents |
| `library`, `npm_package` | The MDP library's safe HTML against thousands of attacks, from C, from many threads, and in Node.js |
| `formats` | The converters, both ways, with whole documents (`fixtures/import`) and random and repeated input |
| `office` | Word and OpenOffice files: reading, saving into them, and thousands of damaged ones. `make_office_fixtures.py` writes the examples |
| `markdown_variants` | Telling Obsidian, Pandoc and others apart, and leaving GitHub's alone |
| `mdp_to_markdown`, `mdp2md_cli` | MDP to Markdown: the whole GitHub spec, mangled files, unsafe paths |
| `document_type` | Type lines, and files in other languages |
| `text_file` | Encodings, and saving without losing anything |
| `file_search` | Finding in files: encodings, regex, what is left out, damaged letters |
| `clipboard` | Pictures from the clipboard, in a window station of its own, whose clipboard is not the user's |
| `tables` | Editing tables by their cells: rows, columns, wide letters, and that no words are lost |
| `math` | Formulas in Markdown: what is one, what is money, and that nothing in them is read as Markdown |
| `compare` | Two texts beside each other: what differs, and that equal lines are level |
| `prose` | What the spell checker gets to see, and Windows' own checker |
| `history` | The log, with one bad bit in 400 places, newer logs, renamed documents, and comparing versions |
| `markdown_edits`, `markup_colors` | Formatting commands, and colours while editing |
| `typing` | What `Enter` adds, indentation, comments, folding, and that every programming language gets its colours |
| `change_set`, `mcp` | An AI and a user editing together, and how much an AI has to read |
| `command_search`, `glass`, `editor_component` | Do Anything, drawing on glass, Scintilla with every bundled language |
| `guide` | The guide and README against the app's menus, keys and command deck |
| `count_mdp` | Counting public MDP files: copies, outages, edits and deletions |
| `gfm_spec`, `gfm_extensions`, `gfm_regressions`, `gfm_pathological` | The Markdown parser's own suites |

## On Linux or macOS

The MDP core and the Markdown kinds need no Windows. `core/` builds their suites with
clang: address and undefined-behaviour checks, coverage, and a fuzzer that tries documents
until something breaks.

```
cmake -G Ninja -B build/core -S tests/core -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DMDPP_CHECK=sanitize
cmake --build build/core && ctest --test-dir build/core --output-on-failure
```

With `-DMDPP_CHECK=fuzz`, run `fuzz_core -max_len=1500 -dict=tests/core/mdp.dict FOLDER`.

## Random input for the app's own parts

`fuzz_app.cpp` does the same on Windows for what only the app has: the converters,
encodings, the session, comparing versions, AI messages and colours. It uses MSVC's fuzzer
with address checks, and runs until something breaks.

```
cmake -B build/fuzz -S . -DBUILD_TESTING=ON -DMDPP_FUZZ=ON
cmake --build build/fuzz --config Release --target fuzz_app
build/fuzz/tests/Release/fuzz_app.exe -max_len=2048 -timeout=15 FOLDER
```

It needs the folder of `cl.exe` in `PATH`. Every suite, `app` included, can also run in a
build with `-DCMAKE_CXX_FLAGS="/fsanitize=address /EHsc"` and
`ASAN_OPTIONS=replace_str=0`; one of Lexilla's lexers copies a text onto itself, harmlessly.

## Adding tests

- Add a test to `CMakeLists.txt` here, and to this list.
- Test files with real files, not only short strings. `fixtures/` is for samples.
- `build/tests/Release/edit_menu_live.exe build/Release` tries the right-click menu with Windows
  itself. It adds the entry for a stand-in app and removes it again.
- `python tests/app_test.py build/Release/mdpp.exe FOLDER` also saves pictures of the app.
  Add the name of one of its functions to run only that.
- `python tests/freeze_test.py build/Release/mdpp.exe 1 15` finds how long the window stops
  answering in each step, with files of so many MB. Not part of the suites, since the figures
  depend on the PC.
- A passing test doesn't replace looking: after a change to the window, use the app.
