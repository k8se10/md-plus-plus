# tests/

**Status: not yet populated.**

Per `CLAUDE.md`/`AGENTS.md` §8:

- Markdown parsing/rendering (`src/markdown/`) and the format converters
  (`src/convert/`) are the areas best suited to real automated tests —
  write them as those modules gain real implementation. Cover normal input
  and the CommonMark/GFM spec's own published edge cases.
- `fixtures/` should hold **real-world `.md` files**, not just synthetic
  small strings — different encodings (UTF-8 with/without BOM, UTF-16,
  legacy codepages), sizes, and line-ending styles, for exercising
  `src/editor/`'s file I/O correctness.
- Manual verification (a real running UI) is reserved for what genuinely
  requires it — editor core, file I/O, and rendering changes still need
  live re-testing per §8, automated tests here don't replace that.

No test runner is wired into `CMakeLists.txt` yet — add one (CTest, or
whatever fits) alongside the first real test, not preemptively.
