# src/web/

The MDP library (`src/library`) compiled to WebAssembly, behind `docs/mdp-renderer.js`.

`docs/mdp-core.js` is **generated** and committed, so the web page and anyone
using the renderer need no build step. Rebuild it after changing `src/mdp`,
`src/markdown`, `src/markup`, `src/library` or `src/convert/mdp_to_markdown` (Emscripten and Ninja needed):

```
cmake -G Ninja -B build/web -S . -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_TOOLCHAIN_FILE=<emsdk>/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake
cmake --build build/web
cp build/web/mdp-core.js docs/
build/Release/mdp2md docs/showcase.mdp --force
```

`docs/mdp-worker.js` runs it in a Web Worker, so a long document does not hold up the
page. Where a worker is not possible (Node.js, a page's policy, a renderer from another
site) the same code runs on the page.

Two of its functions give HTML. `mdp_html` is safe to show. `mdp_unsafe_html` lets
everything through, and `docs/mdp-renderer.js` is what makes that safe in a page.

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

## Without a browser

`renderToHtml(text)` gives safe HTML as a string, in Node.js too. Styles, forms and
scripts are left out there.

## Using the renderer in another page

The renderer is MIT-licensed, so any site or app may use it, paid ones included.
Copy `mdp-renderer.js`, `mdp-worker.js`, `mdp-core.js`, `mdp-frame.html`, `mdp-frame-run.html`,
`viewer.css` and `LICENSES.txt` from `docs/` side by side:

```js
import { renderMdp } from "./mdp-renderer.js";
const { fragment, hasScripts } = await renderMdp(text); // Pass { scripts: true } once the reader agrees.
document.querySelector("#here").replaceChildren(fragment);
```

A page with a Content-Security-Policy needs `'wasm-unsafe-eval'` in `script-src`, its own site in `worker-src` if it has that,
`blob:` in `img-src`, and the frame files' address in `frame-src`. Maths and Mermaid diagrams are not drawn yet; they
show as text.
