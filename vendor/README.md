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

## scintilla/ and lexilla/

**Status: vendored, unmodified.** The editing component and its language
highlighters, copied from the official release archives. The licence is in each
folder's `License.txt`.

- Scintilla 5.7.0: <https://www.scintilla.org/scintilla570.zip>
  SHA-256 `3c295e5d84694b35e5cb7094b78fad617fcc0287390935e381ec2b66d09bb32e`
- Lexilla 5.6.0: <https://www.scintilla.org/lexilla560.zip>
  SHA-256 `141f6b226e537205ae42ebbc847d912884aff7b6dc3a0b2b63a1225348ac2fb9`

These hashes were computed from our downloads; scintilla.org's download page was
not checked for published ones. Only what a Windows static build needs is kept
(no Cocoa, GTK, Qt, tests or project files). `editor.cmake` builds them. To
update, replace the folders from a new archive and change this section.
