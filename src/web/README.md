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
safe to show, by rebuilding them from an allowlist; never show the core's HTML
directly.

## Using the renderer in another page

The renderer is MIT-licensed, so any site or app may use it, paid ones included.
Copy `docs/mdp-renderer.js`, `docs/mdp-core.js` and `docs/LICENSES.txt` side by
side:

```js
import { renderMdp } from "./mdp-renderer.js";
const { fragment } = await renderMdp(text);
document.querySelector("#here").replaceChildren(fragment);
```

A page with a Content-Security-Policy needs `'wasm-unsafe-eval'` in `script-src`
and `blob:` in `img-src`. Maths and Mermaid diagrams are not drawn yet; they
show as text.
