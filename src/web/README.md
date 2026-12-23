# src/web/

The MDP core compiled to WebAssembly, behind `docs/mdp-renderer.js`.

`docs/mdp-core.js` is **generated** and committed, so the web page and anyone
using the renderer need no build step. Rebuild it after changing `src/mdp`,
`src/markdown`, `src/convert` or this directory (Emscripten and Ninja needed):

```
cmake -G Ninja -B build/web -S . -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=<emsdk>/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake
cmake --build build/web
cp build/web/mdp-core.js docs/
build/Release/mdp2md docs/showcase.mdp --force
```

The core lets raw HTML through. `docs/mdp-renderer.js` is what makes documents
safe to show; never show the core's HTML directly.

- An ordinary document is rebuilt from an allowlist, in the page.
- One that uses more of HTML is shown whole in a sandboxed frame with an opaque
  origin (`docs/mdp-frame.html`). Its scripts are off.
- With `{ scripts: true }` it gets `docs/mdp-frame-run.html`: scripts run, and the
  network is closed. The policy blocks loading and the document sits one frame
  further in, whose parent forbids it to navigate. Two things no policy covers are
  taken away by the frame's own script: WebRTC, and `<link>` elements, whose
  connection hints could carry text out in a server's name. Trusted Types keep
  both from coming back through HTML text.

`tests/web_renderer_test.html` attacks the frame and listens for anything that gets
out. The script in both frame files must stay the same, and its hash in
`mdp-frame.html` must match. Not covered: a script can still use up processor time.
Pass `frames`, the address of the two frame files on **another site**, to keep an
endless script from freezing your page too; MD++ does.

## Using the renderer in another page

The renderer is MIT-licensed, so any site or app may use it, paid ones included.
Copy `mdp-renderer.js`, `mdp-core.js`, `mdp-frame.html`, `mdp-frame-run.html`,
`viewer.css` and `LICENSES.txt` from `docs/` side by side:

```js
import { renderMdp } from "./mdp-renderer.js";
const { fragment, hasScripts } = await renderMdp(text); // Pass { scripts: true } once the reader agrees.
document.querySelector("#here").replaceChildren(fragment);
```

A page with a Content-Security-Policy needs `'wasm-unsafe-eval'` in `script-src`,
`blob:` in `img-src`, and the frame files' address in `frame-src`. Maths and Mermaid diagrams are not drawn yet; they
show as text.
