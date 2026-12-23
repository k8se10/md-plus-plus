# mdp-renderer

Shows [MDP (Markdown Plus)](https://github.com/k8se10/md-plus-plus/blob/master/docs/MDP_FORMAT.md)
and GitHub Flavored Markdown. MIT, with nothing else to install.

In Node.js, for servers and static sites:

```js
import { renderToHtml } from "mdp-renderer";
const { html, warnings } = await renderToHtml(text, { baseUrl: "https://example.com/docs/" });
```

The HTML is safe to put in a page. Add `mdp-renderer/viewer.css` and the class
`document` around it for the looks.

In a browser, documents with styles, forms or scripts work too, sealed in a frame:

```js
import { renderMdp } from "mdp-renderer";
const { fragment, hasScripts } = await renderMdp(text); // Pass { scripts: true } once the reader agrees.
document.querySelector("#here").replaceChildren(fragment);
```

Serve `mdp-frame.html` and `mdp-frame-run.html` beside the script, or pass their folder's
address as `frames`. [More about both](https://github.com/k8se10/md-plus-plus/blob/master/src/web/README.md).
