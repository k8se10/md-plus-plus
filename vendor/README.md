# vendor/

Third-party components copied into this repository and compiled in; only the
WebView2 loader is a separate DLL. Each one is
license-documented in the top-level [`LICENSE`](../LICENSE) file under
"Third-party components".

## cmark-gfm/

**Status: vendored, pinned.** GitHub's own reference GFM (GitHub Flavored
Markdown) implementation, added as a git submodule pinned to release tag
`0.29.0.gfm.13`. BSD-2-Clause — see `cmark-gfm/COPYING`.

This is MD++'s Markdown parser ([why](../docs/DECISIONS.md)) — chosen over an in-house GFM parser because CommonMark/
GFM spec compliance has a long tail of edge cases already solved here, and
correctness against the spec is directly load-bearing for MD++'s "renders
like GitHub" preview.

To pull it after cloning this repo:

```
git submodule update --init --recursive
```

## scintilla/ and lexilla/

**Status: vendored; Scintilla has two changes of ours.** In
`scintilla/win32/ScintillaWin.cxx`, `WndPaint` and `FullPaint` ask their window for a
surface to draw on (`WM_APP + 0x100`) and hand it back when done (`WM_APP + 0x101`).
`CreateRenderTarget` first offers it the graphics card's drawing context
(`WM_APP + 0x102`; asked once without one, to learn whether it is wanted).
MD++ uses this to put text on glass; without an answer nothing changes. Look for
`MD++:` and repeat it when updating. The editing component and its language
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

## webview2/

**Status: vendored, unmodified.** `WebView2.h` and the x64 `WebView2Loader.dll`
from Microsoft's WebView2 SDK 1.0.4370.26, taken from the NuGet package. The
licence is in `LICENSE.txt` and `NOTICE.txt`. The app loads the DLL when View mode
is first used, and edits without it if it is missing.

## MathJax and Mermaid

**Status: bundled, unmodified, in `docs/`**, beside the renderer that uses them. `tools/make_drawing.py` puts
`mathjax.js` and `mermaid.js` together from the npm packages, whose checksums matched those that npm publishes:

- mathjax 4.1.3: <https://registry.npmjs.org/mathjax/-/mathjax-4.1.3.tgz>
- @mathjax/mathjax-newcm-font 4.1.3: <https://registry.npmjs.org/@mathjax/mathjax-newcm-font/-/mathjax-newcm-font-4.1.3.tgz>
- @mathjax/mathjax-mhchem-font-extension 4.1.3: <https://registry.npmjs.org/@mathjax/mathjax-mhchem-font-extension/-/mathjax-mhchem-font-extension-4.1.3.tgz>
- mermaid 13.0.0: <https://registry.npmjs.org/mermaid/-/mermaid-13.0.0.tgz>

The first is `tex-svg.js` with the extensions and the parts of its font that the script names, and the arrows of chemistry, so that nothing has to load later. To update, unpack new
packages, run the script on them, and change this section, `LICENSE` and `docs/LICENSES.txt`.

## isotherm-sans/

**Status: vendored, unmodified.** Isotherm Sans 0.5, the interface font, by k8se10
from <https://github.com/k8se10/isotherm-sans>, based on Manrope. SIL Open Font
License 1.1, in `OFL.txt`; it stays under that licence whatever the app's is. UI,
Medium, Bold, Regular and Italic are compiled into the app.
