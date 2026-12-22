// SPDX-License-Identifier: MIT
// Renders .mdp (and ordinary Markdown) in a web page.
//
//   import { renderMdp } from "./mdp-renderer.js";
//   const { fragment, warnings } = await renderMdp(text, { baseUrl });
//   document.querySelector("#here").replaceChildren(fragment);
//
// Documents are untrusted: scripts, event handlers, forms, frames and
// page-escaping CSS never reach the returned fragment. Needs mdp-core.js.
import loadCore from "./mdp-core.js";

const TAGS = new Set(("a abbr b blockquote br caption cite code col colgroup dd del details dfn div dl dt em figcaption " +
  "figure h1 h2 h3 h4 h5 h6 hr i img ins kbd li mark ol p picture pre q rp rt ruby s samp section small source span " +
  "strike strong sub summary sup table tbody td tfoot th thead time tr tt ul var").split(" "));
const DROP_WITH_CONTENT = new Set(["script", "style", "iframe", "object", "embed", "template", "noscript", "svg", "math",
  "textarea", "select", "title", "form", "button", "audio", "video"]);
const ATTRIBUTES = new Set(["align", "alt", "colspan", "rowspan", "dir", "height", "width", "lang", "open", "start",
  "title", "valign", "datetime", "reversed", "media", "aria-label", "aria-hidden", "data-footnote-ref",
  "data-footnote-backref", "data-footnotes"]);
const STYLES = ["color", "background-color", "font-size", "font-family"];
const IMAGE_TYPES = { png: "image/png", jpg: "image/jpeg", jpeg: "image/jpeg", gif: "image/gif", webp: "image/webp",
  avif: "image/avif", svg: "image/svg+xml" };
const ASSET = "mdp-asset/";
const ID = "user-content-";
const ALERTS = { NOTE: "Note", TIP: "Tip", IMPORTANT: "Important", WARNING: "Warning", CAUTION: "Caution" };

let corePromise;
const core = () => (corePromise ??= loadCore());

function open(c, text, styled) {
  const bytes = new TextEncoder().encode(text);
  const at = c._malloc(bytes.length + 1);
  c.HEAPU8.set(bytes, at);
  c._mdp_open(at, bytes.length, styled ? 1 : 0);
  c._free(at);
  const read = (pointer, size) => c.HEAPU8.slice(pointer, pointer + size);
  const string = (pointer, size) => new TextDecoder().decode(read(pointer, size));
  const notes = string(c._mdp_notes(), c._mdp_notes_size()).split("\n").filter(Boolean);
  const assets = new Map();
  for (let i = 0; i < c._mdp_asset_count(); i++) {
    assets.set(string(c._mdp_asset_path(i), c._mdp_asset_path_size(i)),
      read(c._mdp_asset_bytes(i), c._mdp_asset_bytes_size(i)));
  }
  return {
    html: string(c._mdp_html(), c._mdp_html_size()),
    markdown: string(c._mdp_markdown(), c._mdp_markdown_size()),
    assets,
    simplified: notes.filter((n) => n[0] === "S").map((n) => n.slice(1)),
    warnings: notes.filter((n) => n[0] === "W").map((n) => n.slice(1)),
  };
}

/** Converts .mdp text to ordinary Markdown. Assets map paths to bytes. */
export async function convertMdp(text) {
  const { markdown, assets, simplified, warnings } = open(await core(), text, false);
  return { markdown, assets, simplified, warnings };
}

/**
 * Renders .mdp or Markdown text to a safe DocumentFragment.
 * baseUrl resolves relative links and images. Call dispose() once the fragment
 * is no longer shown, to release its embedded files.
 */
export async function renderMdp(text, { baseUrl } = {}) {
  const { html, assets, simplified, warnings } = open(await core(), text, true);
  const urls = [];
  const assetUrl = (path, asImage) => {
    const bytes = assets.get(path);
    if (!bytes) return null;
    // Only images keep a real type. Anything else must download, never open:
    // an HTML attachment would otherwise run with this page's privileges.
    const type = asImage ? IMAGE_TYPES[path.split(".").pop().toLowerCase()] : "application/octet-stream";
    if (!type) return null;
    const url = URL.createObjectURL(new Blob([bytes], { type }));
    urls.push(url);
    return url;
  };
  const source = new DOMParser().parseFromString(html, "text/html").body;
  const fragment = document.createDocumentFragment();
  copyChildren(source, fragment, { assetUrl, baseUrl });
  addAlerts(fragment);
  addHeadingIds(fragment);
  return { fragment, simplified, warnings, dispose: () => urls.forEach((u) => URL.revokeObjectURL(u)) };
}

// Builds new nodes from an allowlist instead of deleting bad ones in place.
// Iterative, so deeply nested input cannot overflow the stack.
function copyChildren(from, to, context) {
  const work = [[from, to]];
  while (work.length) {
    const [source, target] = work.pop();
    for (const node of source.childNodes) {
      if (node.nodeType === Node.TEXT_NODE) {
        target.append(node.data);
      } else if (node.nodeType === Node.ELEMENT_NODE) {
        const tag = node.localName;
        if (tag === "input" && node.type === "checkbox") {
          const box = document.createElement("input");
          Object.assign(box, { type: "checkbox", disabled: true, checked: node.hasAttribute("checked") });
          target.append(box);
        } else if (TAGS.has(tag)) {
          const copy = copyElement(node, tag, context);
          target.append(copy);
          work.push([node, copy]);
        } else if (!DROP_WITH_CONTENT.has(tag)) {
          const place = document.createElement("span");
          target.append(place);
          work.push([node, place]);
        }
      }
    }
  }
}

function copyElement(node, tag, { assetUrl, baseUrl }) {
  const copy = document.createElement(tag);
  for (const { name, value } of node.attributes) {
    if (ATTRIBUTES.has(name)) copy.setAttribute(name, value);
  }
  for (const name of STYLES) {
    const value = node.style.getPropertyValue(name);
    if (value && !/url|image|var|\\/i.test(value)) copy.style.setProperty(name, value);
  }
  if (node.id) copy.id = ID + node.id;
  const language = tag === "code" && /(?:^|\s)(language-[\w+#.-]+)/.exec(node.className);
  if (language) copy.className = language[1];

  const resolve = (value, asImage) => {
    if (value.startsWith(ASSET)) {
      try {
        return assetUrl(decodeURIComponent(value.slice(ASSET.length).split(/[?#]/)[0]), asImage);
      } catch {
        return null;
      }
    }
    try {
      const url = new URL(value, baseUrl ?? document.baseURI);
      return ["https:", "http:", ...(asImage ? [] : ["mailto:"])].includes(url.protocol) ? url.href : null;
    } catch {
      return null;
    }
  };
  if (tag === "a" && node.hasAttribute("href")) {
    const value = node.getAttribute("href");
    if (value.startsWith("#")) {
      copy.setAttribute("href", "#" + ID + value.slice(1));
    } else {
      const url = resolve(value, false);
      if (url) copy.href = url;
      if (url && value.startsWith(ASSET)) copy.download = decodeURIComponent(value.split(/[?#]/)[0].split("/").pop());
      else copy.rel = "nofollow noopener noreferrer";
    }
  }
  if (tag === "img" && node.hasAttribute("src")) {
    const url = resolve(node.getAttribute("src"), true);
    if (url) copy.src = url;
    copy.referrerPolicy = "no-referrer";
  }
  if (tag === "source" && node.hasAttribute("srcset") && !/[\s,]/.test(node.getAttribute("srcset"))) {
    const url = resolve(node.getAttribute("srcset"), true);
    if (url) copy.srcset = url;
  }
  return copy;
}

function addAlerts(root) {
  for (const quote of root.querySelectorAll("blockquote")) {
    const first = quote.firstElementChild;
    const text = first?.localName === "p" ? first.firstChild : null;
    if (text?.nodeType !== Node.TEXT_NODE) continue;
    const match = /^\[!(\w+)\]\s*?(?:\n|$)/.exec(text.data);
    const kind = match && match[1].toUpperCase();
    if (!kind || !Object.hasOwn(ALERTS, kind)) continue;
    text.data = text.data.slice(match[0].length);
    if (!first.textContent.trim() && !first.querySelector("img")) first.remove();
    const box = document.createElement("div");
    box.className = "alert alert-" + kind.toLowerCase();
    const title = document.createElement("p");
    title.className = "alert-title";
    title.textContent = ALERTS[kind];
    box.append(title, ...quote.childNodes);
    quote.replaceWith(box);
  }
}

function addHeadingIds(root) {
  const used = new Map();
  for (const heading of root.querySelectorAll("h1,h2,h3,h4,h5,h6")) {
    if (heading.id) continue;
    const slug = heading.textContent.trim().toLowerCase().replace(/[^\p{L}\p{M}\p{N}\p{Pc}\- ]/gu, "").replace(/ /g, "-");
    const count = used.get(slug) ?? 0;
    used.set(slug, count + 1);
    heading.id = ID + slug + (count ? "-" + count : "");
  }
}
