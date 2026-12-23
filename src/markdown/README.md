# src/markdown/

`gfm` is the only code that talks to the parser, [`cmark-gfm`](../../vendor/README.md). MIT,
and uses nothing from Windows.

- `MapCode` finds code blocks and code spans, so that nothing changes what is inside them.
- `RenderUnsafeHtml` turns GitHub Flavored Markdown into HTML. HTML in the document passes
  through, so **never show the result directly**: `docs/mdp-renderer.js` makes it safe.

Pages look like GitHub's through `docs/viewer.css`. The parser must pass its own
CommonMark and GitHub test suites, and one of hostile input, built with our settings
([tests](../../tests/README.md)).
