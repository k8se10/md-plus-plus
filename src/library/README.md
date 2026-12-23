# src/library/

MDP for any program: `mdp.h` is a small C interface to the MDP core, under the MIT
licence. It opens files in no way and uses no network.

```c
mdp_document* document = mdp_open(text, size);
size_t length;
const char* html = mdp_html(document, "https://example.com/docs/", NULL, 0, &length);
mdp_close(document);
```

- `mdp_html` is safe to put in a page. `safe_html` writes it anew from lists of allowed
  elements, attributes, styles and addresses; nothing is copied from the source as is.
  Pictures from other sites are left out unless asked for.
- Styles, forms, scripts and the like are left out too, and `mdp_uses_full_html` says so.
  Showing them needs a browser: `docs/mdp-renderer.js` seals them in a frame.
- The lists must stay the same as in `docs/mdp-renderer.js`. `tests/web_renderer_test.html`
  compares both on every document we have and on hostile ones; `tests/library_test.cpp`
  reads the output strictly after thousands of random attacks.

Build the CMake target `mdpp_core` and link it. `npm/` holds what belongs to the npm
package, which `tools/make_npm_package.py` puts together in `build/npm`. It has not been
published.
