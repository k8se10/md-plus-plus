# vendor/

Third-party components vendored directly into this repository (statically
linked or compiled in — not dynamically loaded at runtime). Each one is
license-documented in the top-level [`LICENSE`](../LICENSE) file under
"Third-party components".

## cmark-gfm/

**Status: vendored, pinned.** GitHub's own reference GFM (GitHub Flavored
Markdown) implementation, added as a git submodule pinned to release tag
`0.29.0.gfm.13`. BSD-2-Clause — see `cmark-gfm/COPYING`.

This is MD++'s Markdown parser (locked decision, see `CLAUDE.md`/`AGENTS.md`
§ PROJECT OVERVIEW) — chosen over an in-house GFM parser because CommonMark/
GFM spec compliance has a long tail of edge cases already solved here, and
correctness against the spec is directly load-bearing for MD++'s "renders
like GitHub" preview.

To pull it after cloning this repo:

```
git submodule update --init --recursive
```

## scintilla/

**Status: not yet vendored.** MD++'s editing component (locked decision, see
`CLAUDE.md`/`AGENTS.md` § PROJECT OVERVIEW and §2) will live here. Not added
yet because Scintilla's canonical distribution is a Mercurial repository
(scintilla.org), not a single obviously-official Git/GitHub source — rather
than guess at an unofficial mirror for something vendored into a public repo,
the exact source/version/vendoring mechanism needs to be confirmed
deliberately before it's added. See the open item still flagged in
`CLAUDE.md` §2.

Once resolved, this section (and `LICENSE`) should be updated with the real
source, version pinned, and Scintilla's own license text copied in exactly
the way `cmark-gfm/` is documented above.
