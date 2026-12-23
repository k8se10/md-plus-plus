# tests/

```
cmake -B build -S . -DBUILD_TESTING=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Needs Python 3, and takes about four minutes. **`app` opens and drives the real app**, so
it needs a signed-in desktop, and it is best to leave the PC alone meanwhile. To run
only one, add `-R name`.

| Test | Covers |
|---|---|
| `app` | The real app: files, encodings, View, history, formats, the deck, the walkthrough, a 100 MB file |
| `web_renderer` | The renderer in Microsoft Edge, and documents that try to break out of their frame |
| `setup`, `update` | Installing, removing and updating, in a scratch folder and without a network |
| `mixed` | Languages mixed into MDP: what is found, guessed and chosen, with 30,000 random documents |
| `library`, `npm_package` | The MDP library's safe HTML against thousands of attacks, from C, from many threads, and in Node.js |
| `formats` | The converters, both ways, with whole documents (`fixtures/import`) and random and repeated input |
| `markdown_variants` | Telling Obsidian, Pandoc and others apart, and leaving GitHub's alone |
| `mdp_to_markdown`, `mdp2md_cli` | MDP to Markdown: the whole GitHub spec, mangled files, unsafe paths |
| `document_type` | Type lines, and files in other languages |
| `text_file` | Encodings, and saving without losing anything |
| `history` | The log, with one bad bit in 400 places, newer logs, renamed documents, and comparing versions |
| `markdown_edits`, `markup_colors` | Formatting commands, and colours while editing |
| `change_set`, `mcp` | An AI and a user editing together, and how much an AI has to read |
| `command_search`, `glass`, `editor_component` | Ctrl+P, drawing on glass, Scintilla with every bundled language |
| `count_mdp` | Counting public MDP files: copies, outages, edits and deletions |
| `gfm_spec`, `gfm_extensions`, `gfm_regressions`, `gfm_pathological` | The Markdown parser's own suites |

- Add a test to `CMakeLists.txt` here, and to this list.
- Test files with real files, not only short strings. `fixtures/` is for samples.
- `python tests/app_test.py build/Release/mdpp.exe FOLDER` also saves pictures of the app.
  Add the name of one of its functions to run only that.
- A passing test doesn't replace looking: after a change to the window, use the app.
