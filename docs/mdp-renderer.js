// SPDX-License-Identifier: MIT
// Renders .mdp (and ordinary Markdown) in a web page.
//
//   import { renderMdp } from "./mdp-renderer.js";
//   const { fragment, warnings } = await renderMdp(text, { baseUrl });
//   document.querySelector("#here").replaceChildren(fragment);
//
// Documents are untrusted. Ordinary ones are rebuilt from an allowlist. One that
// uses more of HTML (styles, forms, SVG, scripts...) is shown whole in a sealed
// frame, which cannot reach this page, its storage or its cookies. Its scripts run
// only if you pass { scripts: true }, and then nothing loads from the network.
// Pictures from other sites wait for { pictures: true }: loading one tells its site
// that the document was opened. hasWebPictures in the result says there are some.
// Without a browser, renderToHtml(text) gives the ordinary part as a string.
// Needs mdp-core.js, and mdp-frame.html and mdp-frame-run.html for full HTML.
import loadCore from "./mdp-core.js";

const TAGS = new Set(("a abbr b blockquote br caption cite code col colgroup dd del details dfn div dl dt em figcaption " +
  "figure h1 h2 h3 h4 h5 h6 hr i img ins kbd li mark ol p picture pre q rp rt ruby s samp section small source span " +
  "strike strong sub summary sup table tbody td tfoot th thead time tr tt ul var").split(" "));
const DROP_WITH_CONTENT = new Set(["script", "style", "iframe", "object", "embed", "template", "noscript", "svg", "math",
  "textarea", "select", "title", "form", "button", "audio", "video"]);
const FULL_HTML = "script,style,iframe,frame,object,embed,noscript,svg,math,textarea,select,form,button,audio,video,canvas," +
  "dialog,fieldset,meter,progress,output,marquee,map,input:not([type=checkbox])";
const ATTRIBUTES = new Set(["align", "alt", "colspan", "rowspan", "dir", "height", "width", "lang", "open", "start",
  "title", "valign", "datetime", "reversed", "media", "aria-label", "aria-hidden", "data-footnote-ref",
  "data-footnote-backref", "data-footnotes"]);
const STYLES = ["color", "background-color", "font-size", "font-family"];
const UNSAFE_VALUE = /url|image|var|\\/i;
const IMAGE_TYPES = { png: "image/png", jpg: "image/jpeg", jpeg: "image/jpeg", gif: "image/gif", webp: "image/webp",
  avif: "image/avif", svg: "image/svg+xml" };
const ASSET = "mdp-asset/";
const ID = "user-content-";
const ALERTS = { NOTE: "Note", TIP: "Tip", IMPORTANT: "Important", WARNING: "Warning", CAUTION: "Caution" };

let corePromise;
const core = () => (corePromise ??= loadCore());

// Whether an address is a picture or the like on another site than the document's.
function elsewhere(value, baseUrl) {
  const url = URL.parse(value, baseUrl ?? document.baseURI);
  return Boolean(url) && /^https?:$/.test(url.protocol) && url.origin !== URL.parse(baseUrl ?? document.baseURI)?.origin;
}

function usesWebPictures(whole, baseUrl) {
  const names = ["src", "srcset", "poster", "background", "href", "xlink:href"];
  for (const element of whole.querySelectorAll("img,source,video,audio,track,input,image,feImage,use,[background],[poster]")) {
    for (const name of names) {
      const value = element.getAttribute(name);
      if (value && !value.startsWith(ASSET) && value.split(name === "srcset" ? "," : "\n").some((each) => elsewhere(each.trim().split(/\s/)[0], baseUrl))) return true;
    }
  }
  const styles = [...whole.querySelectorAll("style")].map((each) => each.textContent).concat([...whole.querySelectorAll("[style]")].map((each) => each.getAttribute("style")));
  return styles.some((css) => [...css.matchAll(/url\(\s*["']?([^"')]+)/gi)].some((match) => elsewhere(match[1].trim(), baseUrl)));
}

// Opens the text, lets work(handle, read) take what it wants, and adds what the document says about itself.
function open(c, text, work) {
  const bytes = new TextEncoder().encode(text), kept = [];
  const give = (value) => {
    if (value === undefined) return 0;
    const string = typeof value === "string" ? new TextEncoder().encode(value) : value, at = c._malloc(string.length + 1);
    c.HEAPU8.set(string, at);
    c.HEAPU8[at + string.length] = 0;
    kept.push(at);
    return at;
  };
  const size = give(new Uint8Array(4)), handle = c._mdp_open(give(bytes), bytes.length);
  const taken = (at) => c.HEAPU8.slice(at, at + new DataView(c.HEAPU8.buffer).getUint32(size, true));
  const words = (at) => new TextDecoder().decode(c.HEAPU8.subarray(at, c.HEAPU8.indexOf(0, at)));
  try {
    if (!handle) throw new Error("Not enough memory for this document");
    const result = work(handle, (at) => new TextDecoder().decode(taken(at)), size, give);
    const notes = Array.from({ length: c._mdp_note_count(handle) }, (_, i) => [c._mdp_note_kind(handle, i), words(c._mdp_note(handle, i))]);
    return {
      ...result,
      type: words(c._mdp_type(handle)),
      language: words(c._mdp_language(handle)),
      version: c._mdp_version(handle),
      assets: new Map(Array.from({ length: c._mdp_asset_count(handle) }, (_, i) => [words(c._mdp_asset_path(handle, i)), taken(c._mdp_asset_bytes(handle, i, size))])),
      warnings: notes.filter(([kind]) => kind === 1).map(([, note]) => note),
      simplified: notes.filter(([kind]) => kind === 2).map(([, note]) => note),
    };
  } finally {
    c._mdp_close(handle);
    kept.forEach((at) => c._free(at));
  }
}

/** Converts .mdp text to ordinary Markdown. Assets map paths to bytes. */
export async function convertMdp(text) {
  const c = await core();
  const { markdown, assets, simplified, warnings } = open(c, text, (handle, read, size, give) => ({ markdown: read(c._mdp_markdown(handle, give("document.assets"), size)) }));
  return { markdown, assets, simplified, warnings };
}

/**
 * Renders .mdp or Markdown text to a string of safe HTML. Needs no browser: for
 * servers, static sites and Node. Add viewer.css for the looks.
 *   baseUrl      where the document is; relative links and pictures start from it
 *   assetPrefix  link packed files as this and their path, and serve them yourself
 *                (assets has them; send all but pictures as downloads). Without it
 *                they are inside the HTML.
 *   pictures     load pictures from other sites too
 * Styles, forms, scripts and the like are left out: usesFullHtml says that there
 * were some, and renderMdp can show them in a browser.
 */
export async function renderToHtml(text, { baseUrl, assetPrefix, pictures = false } = {}) {
  const c = await core();
  return open(c, text, (handle, read, size, give) => ({
    html: read(c._mdp_html(handle, give(baseUrl), give(assetPrefix), pictures ? 1 : 0, size)),
    usesFullHtml: c._mdp_uses_full_html(handle) === 1,
    hasWebPictures: c._mdp_has_web_pictures(handle) === 1,
  }));
}

/**
 * Renders .mdp or Markdown text to a safe DocumentFragment. The result also has
 * type and version, as the document states them (version 0: it does not).
 * baseUrl resolves relative links and images. Call dispose() once the fragment
 * is no longer shown, to release its embedded files. pictures: true loads pictures
 * from other sites too; ask the reader first.
 *
 * For a document in a sealed frame the result also has framed: true, hasScripts,
 * and send(), and these options apply:
 *   scripts     run the document's scripts; ask the reader first
 *   position    where to start, 0 to 1
 *   onPosition  called with 0 to 1 as the reader scrolls
 *   onLink      called with an address the reader clicked; by default it opens in
 *               a new tab, after a question if scripts are running
 */
export async function renderMdp(text, options = {}) {
  const { baseUrl, pictures = false } = options;
  const c = await core();
  const { html, assets, simplified, warnings, language, type, version } = open(c, text, (handle, read, size) => ({ html: read(c._mdp_unsafe_html(handle, size)) }));
  if (language === "html") return renderHtml(text, options); // The file is a page itself.
  const whole = new DOMParser().parseFromString(html, "text/html"); // Inert: nothing in it runs or loads.
  if (needsFrame(whole)) {
    addAlerts(whole.body);
    addHeadingIds(whole.body, "");
    return { ...await sealed(whole, assets, options, false), simplified, warnings, type, version };
  }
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
  const source = whole.body;
  const fragment = document.createDocumentFragment();
  const context = { assetUrl, baseUrl, pictures, hasWebPictures: false };
  copyChildren(source, fragment, context);
  addAlerts(fragment);
  addHeadingIds(fragment);
  divide(fragment);
  return { fragment, hasWebPictures: context.hasWebPictures, simplified, warnings, type, version, dispose: () => urls.forEach((u) => URL.revokeObjectURL(u)) };
}

/** Shows an HTML file in the same sealed frame. Options and result as above. */
export async function renderHtml(html, options = {}) {
  const whole = new DOMParser().parseFromString(html, "text/html");
  return { ...await sealed(whole, new Map(), options, true), simplified: [], warnings: [] };
}

function needsFrame(whole) {
  if (whole.querySelector(FULL_HTML)) return true;
  for (const element of whole.querySelectorAll("*")) {
    if (element.localName.includes("-")) return true;
    if (!element.hasAttributes()) continue;
    for (const { name } of element.attributes) if (name.startsWith("on")) return true;
    if (element.hasAttribute("style")) for (const name of element.style) {
      if (!STYLES.includes(name) || UNSAFE_VALUE.test(element.style.getPropertyValue(name))) return true;
    }
  }
  return false;
}

const hasScripts = (whole) => whole.querySelector("script") !== null || [...whole.querySelectorAll("*")].some((element) =>
  [...element.attributes].some(({ name, value }) => name.startsWith("on") || /^\s*javascript:/i.test(value)));

let stylePromise;
const documentStyle = () => (stylePromise ??= fetch(new URL("viewer.css", import.meta.url)).then((r) => (r.ok ? r.text() : ""), () => ""));

async function sealed(whole, assets, { baseUrl, frames, clear = false, scripts = false, pictures = false, position = 0, onPosition, onLink }, page) {
  const active = hasScripts(whole), run = scripts && active;
  // A page that brings its own looks keeps them.
  const css = page && whole.querySelector("style,[style],body[bgcolor]") ? "" : await documentStyle() + (clear ? "body{background:none}" : ""); // clear: show what is behind the frame.
  // Without pictures from other sites, the document's own site is still fine.
  const site = /^https?:/.test(baseUrl ?? "") ? " " + new URL(baseUrl).origin : "";
  const load = pictures || run ? "" : "data: blob:" + site;
  const frame = document.createElement("iframe");
  frame.className = "mdp-frame";
  frame.title = "Document";
  // No allow-same-origin, ever: that is what keeps it apart from this page.
  frame.setAttribute("sandbox", "allow-scripts");
  frame.referrerPolicy = "no-referrer";
  // Another site, if given one, also means another process: see src/web/README.md.
  frame.src = new URL(run ? "mdp-frame-run.html" : "mdp-frame.html", frames ?? import.meta.url).href;
  const { port1: port, port2 } = new MessageChannel();
  const openLink = onLink ?? ((address) => {
    if (!run || confirm("This document wants to open:\n\n" + address)) window.open(address, "_blank", "noopener,noreferrer");
  });
  const selections = [];
  port.onmessage = ({ data }) => { // From a document: believe nothing.
    if (typeof data?.position === "number") onPosition?.(Math.min(1, Math.max(0, data.position || 0)));
    if (typeof data?.selection === "string") selections.shift()?.(data.selection);
    if (typeof data?.link === "string" && data.link.length < 4096 && ["https:", "http:", "mailto:"].includes(URL.parse(data.link)?.protocol)) openLink(data.link, run);
    if (typeof data?.asset === "string" && assets.has(data.asset)) {
      const url = URL.createObjectURL(new Blob([assets.get(data.asset)], { type: "application/octet-stream" }));
      Object.assign(document.createElement("a"), { href: url, download: data.asset.split("/").pop() }).click();
      setTimeout(() => URL.revokeObjectURL(url), 60_000);
    }
  };
  frame.addEventListener("load", () => {
    const files = new Map([...assets].map(([path, bytes]) => [path, { bytes, type: IMAGE_TYPES[path.split(".").pop().toLowerCase()] ?? "application/octet-stream" }]));
    const html = page ? whole.documentElement.outerHTML : "<head>" + whole.head.innerHTML + "</head><body>" + whole.body.innerHTML + "</body>";
    // Its origin is opaque, so no narrower target exists.
    frame.contentWindow.postMessage({ run, load, html, css, base: baseUrl, assets: files, page, position }, "*", [port2]);
  }, { once: true });
  const fragment = document.createDocumentFragment();
  fragment.append(frame);
  return {
    fragment, framed: true, hasScripts: active, hasWebPictures: usesWebPictures(whole, baseUrl),
    send: (message) => port.postMessage(message),
    selection: () => new Promise((done) => { selections.push(done); port.postMessage({ selection: true }); }),
    dispose: () => port.close(),
  };
}

// Builds new nodes from an allowlist instead of deleting bad ones in place.
// Iterative, so deeply nested input cannot overflow the stack.
function copyChildren(from, to, context) {
  const work = [[from, to]];
  while (work.length) {
    const [source, target] = work.pop();
    for (let node = source.firstChild; node; node = node.nextSibling) {
      if (node.nodeType === Node.TEXT_NODE) {
        target.appendChild(document.createTextNode(node.data));
      } else if (node.nodeType === Node.ELEMENT_NODE) {
        const tag = node.localName;
        if (tag === "input" && node.type === "checkbox") {
          const box = document.createElement("input");
          Object.assign(box, { type: "checkbox", disabled: true, checked: node.hasAttribute("checked") });
          target.append(box);
        } else if (TAGS.has(tag)) {
          const copy = copyElement(node, tag, context);
          target.appendChild(copy);
          if (node.firstChild) work.push([node, copy]);
        } else if (!DROP_WITH_CONTENT.has(tag)) {
          const place = document.createElement("span");
          target.append(place);
          work.push([node, place]);
        }
      }
    }
  }
}

function copyElement(node, tag, context) {
  const { assetUrl, baseUrl } = context;
  const copy = document.createElement(tag);
  if (!node.hasAttributes()) return copy; // Most elements; keeps large documents fast.
  for (const { name, value } of node.attributes) {
    if (ATTRIBUTES.has(name)) copy.setAttribute(name, value);
  }
  if (node.hasAttribute("style")) for (const name of STYLES) {
    const value = node.style.getPropertyValue(name);
    if (value && !UNSAFE_VALUE.test(value)) copy.style.setProperty(name, value);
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
      if (asImage && elsewhere(value, baseUrl)) {
        context.hasWebPictures = true;
        if (!context.pictures) return null;
      }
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

// A browser lays out all of a long document before it shows any. In parts, it lays
// out what is on screen, and the rest as it comes into view.
function divide(fragment) {
  const ENOUGH = 300, PART = 60;
  if (fragment.childElementCount < ENOUGH) return;
  const children = [...fragment.childNodes];
  for (let i = 0; i < children.length;) {
    const part = document.createElement("div");
    part.className = "mdp-part";
    let height = 0;
    const end = Math.min(i + PART, children.length);
    for (; i < end; i++) {
      height += guessHeight(children[i]);
      part.append(children[i]);
    }
    part.style.contentVisibility = "auto";
    part.style.containIntrinsicSize = "auto " + Math.round(height) + "px";
    fragment.append(part);
  }
}

// Only until the part has been seen: good enough for the scroll bar.
function guessHeight(node) {
  const words = node.nodeType === Node.ELEMENT_NODE ? node.textContent.length : 0;
  switch (node.localName) {
    case undefined: return 0;
    case "table": return node.rows.length * 37 + 16;
    case "pre": return node.textContent.split("\n").length * 20 + 48;
    case "ul": case "ol": return node.querySelectorAll("li").length * 24 + Math.floor(words / 110) * 24 + 16;
    case "hr": return 50;
    default: return (/^h[1-6]$/.test(node.localName) ? 50 : 16) + Math.max(1, Math.ceil(words / 110)) * 24;
  }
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

function addHeadingIds(root, prefix = ID) {
  const used = new Map();
  for (const heading of root.querySelectorAll("h1,h2,h3,h4,h5,h6")) {
    if (heading.id) continue;
    const slug = heading.textContent.trim().toLowerCase().replace(/[^\p{L}\p{M}\p{N}\p{Pc}\- ]/gu, "").replace(/ /g, "-");
    const count = used.get(slug) ?? 0;
    used.set(slug, count + 1);
    heading.id = prefix + slug + (count ? "-" + count : "");
  }
}
