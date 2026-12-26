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
// Formulas ($x$, $$x$$) and ```mermaid blocks are drawn. The libraries that do it run in a
// sealed frame too, and only load when a document has some.
// Without a browser, renderToHtml(text) gives the ordinary part as a string.
// Needs mdp-worker.js and mdp-core.js, and mdp-frame.html and mdp-frame-run.html for full HTML,
// and mdp-draw.html, mathjax.js and mermaid.js for drawing; without those, the text shows.
import { NAME, run } from "./mdp-worker.js";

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
// A font called Curlz or Varela is only a name: without a bracket nothing in it can load or compute.
const unsafeStyle = (name, value) => (name === "font-family" ? /[(\\]/ : UNSAFE_VALUE).test(value);
const IMAGE_TYPES = { png: "image/png", jpg: "image/jpeg", jpeg: "image/jpeg", gif: "image/gif", webp: "image/webp",
  avif: "image/avif", svg: "image/svg+xml" };
const ASSET = "mdp-asset/";
const ID = "user-content-";
const ALERTS = { NOTE: "Note", TIP: "Tip", IMPORTANT: "Important", WARNING: "Warning", CAUTION: "Caution" };

// Reading a document is work for a Web Worker, so a long one does not hold up the page.
// Without one (Node.js, or a page whose policy forbids it) it is done here instead.
const PATIENCE = 10_000; // Milliseconds for the worker to start.
let worker; // null: there cannot be one.
let lastJob = 0;
const jobs = new Map();

function startWorker() {
  if (typeof document === "undefined" || typeof Worker === "undefined") return null;
  try {
    const started = new Worker(new URL("./mdp-worker.js", import.meta.url), { type: "module", name: NAME });
    const giveUp = () => {
      clearTimeout(waiting);
      started.terminate();
      worker = null;
      for (const { job, done } of jobs.values()) done(run(job));
      jobs.clear();
    };
    const waiting = setTimeout(giveUp, PATIENCE);
    started.addEventListener("message", ({ data }) => {
      if (data.ready) return clearTimeout(waiting);
      const { done, fail } = jobs.get(data.id);
      jobs.delete(data.id);
      if (data.result) done(data.result);
      else fail(new Error(data.error));
    });
    started.addEventListener("error", (event) => {
      event.preventDefault();
      giveUp();
    });
    return started;
  } catch { // Such as a renderer that comes from another site than the page.
    return null;
  }
}

function core(kind, text, options) {
  const job = { kind, text: String(text), ...options };
  if (worker === undefined) worker = startWorker();
  if (!worker) return run(job);
  return new Promise((done, fail) => {
    jobs.set(++lastJob, { job, done, fail });
    worker.postMessage({ id: lastJob, job });
  });
}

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

/** Converts .mdp text to ordinary Markdown. Assets map paths to bytes. */
export async function convertMdp(text) {
  const { markdown, assets, simplified, warnings } = await core("markdown", text);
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
  return core("html", text, { baseUrl, assetPrefix, pictures });
}

/**
 * Renders .mdp or Markdown text to a safe DocumentFragment. The result also has
 * type and version, as the document states them (version 0: it does not).
 * baseUrl resolves relative links and images. Call dispose() once the fragment
 * is no longer shown, to release its embedded files. pictures: true loads pictures
 * from other sites too; ask the reader first. draw: false leaves formulas and
 * diagrams as text. Where drawing takes long, they are put into the fragment later.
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
  const { baseUrl, pictures = false, draw = true } = options;
  const { html, assets, simplified, warnings, language, type, version } = await core("unsafeHtml", text);
  if (language === "html") return renderHtml(text, options); // The file is a page itself.
  const whole = new DOMParser().parseFromString(html, "text/html"); // Inert: nothing in it runs or loads.
  keepReadable(whole.body);
  if (needsFrame(whole)) {
    addAlerts(whole.body);
    addHeadingIds(whole.body, "");
    if (draw) await drawAll(whole.body, options.frames, LONGEST_WAIT); // It cannot be added later.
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
  if (draw) await drawAll(fragment, options.frames, SHORT_WAIT);
  divide(fragment);
  return { fragment, hasWebPictures: context.hasWebPictures, simplified, warnings, type, version, dispose: () => urls.forEach((u) => URL.revokeObjectURL(u)) };
}

/** Shows an HTML file in the same sealed frame. Options and result as above. */
export async function renderHtml(html, options = {}) {
  const whole = new DOMParser().parseFromString(html, "text/html");
  return { ...await sealed(whole, new Map(), options, true), simplified: [], warnings: [] };
}

// Keeps words readable on what is behind them, in the light and the dark theme. Only the
// page shown changes, never the document.
// - A highlight says nothing about its text, and most are pale: white words of a dark page
//   would vanish on them, so they become dark or white.
// - A colour that the document states stays, unless it can hardly be seen: near-black words
//   of a Word file on a dark page. Then it moves towards the usual colour of text.
// - A highlight around all of a table cell is the colour of the cell.
const PAGES = [{ page: [255, 255, 255], text: [31, 35, 40] }, { page: [13, 17, 23], text: [230, 237, 243] }]; // As in viewer.css: light, dark.
const LEAST_CONTRAST = 3, GOOD_CONTRAST = 4.5; // WCAG's for large text, and for any text.

function luminance(color) {
  const [red, green, blue] = color.map((part) => (part /= 255) <= 0.03928 ? part / 12.92 : ((part + 0.055) / 1.055) ** 2.4);
  return red * 0.2126 + green * 0.7152 + blue * 0.0722;
}
function contrast(one, other) {
  const a = luminance(one), b = luminance(other);
  return (Math.max(a, b) + 0.05) / (Math.min(a, b) + 0.05);
}
function readableOn(back, color, text) {
  if (contrast(color, back) >= LEAST_CONTRAST) return color;
  const steps = 10;
  for (let step = 1; step < steps; step++) {
    const tried = color.map((part, i) => Math.round(part + (text[i] - part) * step / steps));
    if (contrast(tried, back) >= GOOD_CONTRAST) return tried;
  }
  return text;
}

function keepReadable(body) {
  let paint;
  const known = new Map();
  const parse = (color) => { // Null if it is see-through.
    if (!known.has(color)) {
      paint ??= document.createElement("canvas").getContext("2d");
      paint.fillStyle = color;
      const parts = /^#(..)(..)(..)$/.exec(paint.fillStyle);
      known.set(color, parts && parts.slice(1).map((part) => parseInt(part, 16)));
    }
    return known.get(color);
  };
  for (const mark of body.querySelectorAll(":is(td, th) > [data-mdp][style*=background-color]:only-child")) {
    const cell = mark.parentElement;
    if (cell.textContent.trim() !== mark.textContent.trim() || cell.style.backgroundColor) continue;
    cell.style.backgroundColor = mark.style.backgroundColor;
    mark.style.removeProperty("background-color");
  }
  const css = (color) => "rgb(" + color.join(" ") + ")";
  const stated = new Map(), behind = new Map(); // Of the elements so far; outer ones come first.
  for (const element of body.querySelectorAll("[data-mdp][style], :is(td, th)[style*=background-color]")) {
    let color, back;
    for (let at = element.parentElement; at && at !== body && !(color && back); at = at.parentElement) {
      color ??= stated.get(at);
      back ??= behind.get(at);
    }
    const ownColor = element.style.color && parse(element.style.color), ownBack = element.style.backgroundColor && parse(element.style.backgroundColor);
    if (ownColor) stated.set(element, color = ownColor);
    if (ownBack) behind.set(element, back = ownBack);
    if (!ownColor && !ownBack) continue;
    if (back) {
      const text = luminance(back) > 0.26 ? PAGES[0].text : [255, 255, 255];
      const shown = color ? readableOn(back, color, text) : text;
      if (shown !== color) element.style.color = css(shown);
    } else {
      const shown = PAGES.map(({ page, text }) => readableOn(page, color, text));
      if (shown.some((each) => each !== color)) element.style.color = "light-dark(" + shown.map(css).join(", ") + ")";
    }
  }
}

function needsFrame(whole) {
  if (whole.querySelector(FULL_HTML)) return true;
  for (const element of whole.querySelectorAll("*")) {
    if (element.localName.includes("-")) return true;
    if (!element.hasAttributes()) continue;
    for (const { name } of element.attributes) if (name.startsWith("on")) return true;
    if (element.hasAttribute("style")) for (const name of element.style) {
      if (!STYLES.includes(name) || unsafeStyle(name, element.style.getPropertyValue(name))) return true;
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
  const css = page && whole.querySelector("style,[style],body[bgcolor]") ? "" : await documentStyle() + (clear ? "body{background:none;--block:light-dark(rgb(129 139 152 / .14),rgb(101 108 118 / .24))}" : ""); // clear: show what is behind the frame.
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

// --- Formulas and diagrams ---------------------------------------------------------------
// Drawn by MathJax and Mermaid in a sealed frame of their own (mdp-draw.html). What comes back
// is not trusted: a formula is built anew from a list of shapes, so that it can take the colour
// of the words around it, and a diagram becomes a picture, in which nothing can run or load.
const SHORT_WAIT = 1200, LONGEST_WAIT = 20_000; // Milliseconds for all of a document.
const ONE_WAIT = 10_000;                        // For one of them. Then the frame is given up.
const MOST_KEPT = 1000, LONGEST_TEXT = 50_000;
const SHAPES = new Set("svg g path rect line polygon polyline ellipse circle text tspan".split(" "));
const SHAPE_ATTRIBUTES = new Set(("viewBox width height d transform x y x1 y1 x2 y2 cx cy r rx ry points fill stroke stroke-width stroke-dasharray " +
  "stroke-linecap stroke-linejoin font-size font-style font-weight text-anchor preserveAspectRatio").split(" "));
const LIBRARY = { math: "mathjax.js", diagram: "mermaid.js" };
const DEFINES = /\\(?:def|let|(?:re)?new|provide|Declare)/; // Commands for the formulas below it.
const drawn = new Map(); // By what was asked for.
let drawing; // The frame, once there: a promise.
let books = 0, asked = 0;

function openDrawing(frames) {
  return new Promise((done, fail) => {
    const frame = document.createElement("iframe");
    frame.setAttribute("sandbox", "allow-scripts"); // No allow-same-origin, ever.
    frame.setAttribute("aria-hidden", "true");
    frame.tabIndex = -1;
    frame.style.cssText = "position:fixed;left:-3000px;top:0;width:1200px;height:800px;border:0;visibility:hidden"; // Laid out, as they measure words.
    frame.src = new URL("mdp-draw.html", frames ?? import.meta.url).href;
    const { port1: port, port2 } = new MessageChannel(), waiting = new Map(), sent = new Set();
    const close = () => { frame.remove(); port.close(); drawing = undefined; for (const { fail: stop } of waiting.values()) stop(new Error("It took too long")); };
    port.onmessage = ({ data }) => {
      const job = waiting.get(data?.id);
      waiting.delete(data?.id);
      if (typeof data?.svg === "string") job?.done(data.svg);
      else job?.fail(Object.assign(new Error(String(data?.mistake).slice(0, 300)), { mistake: true }));
    };
    const draw = async (kind, text, options) => {
      let code;
      if (!sent.has(kind)) {
        const file = await fetch(new URL(LIBRARY[kind], import.meta.url));
        if (!file.ok) throw new Error(LIBRARY[kind] + " is missing");
        code = await file.text();
        sent.add(kind);
      }
      const id = ++asked;
      return new Promise((good, bad) => {
        const timer = setTimeout(close, ONE_WAIT);
        const end = (what) => (value) => { clearTimeout(timer); what(value); };
        waiting.set(id, { done: end(good), fail: end(bad) });
        port.postMessage({ id, kind, text, code, ...options });
      });
    };
    frame.addEventListener("load", () => { frame.contentWindow.postMessage(null, "*", [port2]); done(draw); }, { once: true });
    frame.addEventListener("error", () => { close(); fail(new Error("mdp-draw.html is missing")); }, { once: true });
    document.body.append(frame);
  });
}

async function drawOne(kind, text, options, frames) {
  const key = options.own ? "" : kind + options.display + options.dark + text;
  if (key && drawn.has(key)) return drawn.get(key);
  const svg = await (await (drawing ??= openDrawing(frames)))(kind, text, options);
  if (drawn.size >= MOST_KEPT) drawn.delete(drawn.keys().next().value);
  if (key) drawn.set(key, svg);
  return svg;
}

function shapes(svg) {
  const root = new DOMParser().parseFromString(svg, "text/html").querySelector("svg"); // Inert.
  if (!root) return null;
  const build = (node) => {
    const copy = document.createElementNS("http://www.w3.org/2000/svg", node.localName);
    for (const { name, value } of node.attributes) if (SHAPE_ATTRIBUTES.has(name) && !/[(][^)]*[:"'#]|url|\\/i.test(value)) copy.setAttribute(name, value);
    return copy;
  };
  const made = build(root), work = [[root, made]];
  while (work.length) {
    const [from, to] = work.pop();
    for (const child of from.childNodes) {
      if (child.nodeType === Node.TEXT_NODE) {
        if (/^t(ext|span)$/.test(to.localName)) to.append(child.data);
      } else if (child.nodeType === Node.ELEMENT_NODE) {
        const known = SHAPES.has(child.localName), copy = known ? build(child) : to;
        if (known) to.append(copy);
        if (copy.localName === "text") copy.setAttribute("font-family", "Cambria Math, STIX Two Math, Latin Modern Math, serif"), copy.setAttribute("stroke", "none");
        work.push([child, copy]);
      }
    }
  }
  const lower = /vertical-align:\s*(-?[\d.]+(?:ex|em|px))/.exec(root.getAttribute("style") ?? "");
  if (lower) made.style.verticalAlign = lower[1];
  return made;
}

// A diagram for one theme, as the address of a picture. A data: address can only ever be a picture.
function pictureOf(svg) {
  const whole = new DOMParser().parseFromString(svg, "image/svg+xml"), root = whole.documentElement;
  if (root.localName !== "svg") throw new Error("It is no picture");
  const [, , width, height] = (root.getAttribute("viewBox") ?? "").split(/[\s,]+/).map(Number);
  if (width > 0 && height > 0) root.setAttribute("width", width), root.setAttribute("height", height);
  const bytes = new TextEncoder().encode(new XMLSerializer().serializeToString(whole));
  let binary = "";
  for (let i = 0; i < bytes.length; i += 0x8000) binary += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return { address: "data:image/svg+xml;base64," + btoa(binary), width: Math.round(width) || undefined };
}

/** Draws the formulas and diagrams in a page made by renderToHtml, or in part of one. */
export const drawIn = (root, { frames } = {}) => drawAll(root, frames, LONGEST_WAIT);

async function drawAll(root, frames, patience) {
  const jobs = [];
  const block = (code) => code.parentElement?.localName === "pre" ? code.parentElement : code;
  for (const place of root.querySelectorAll("span[data-math], pre > code.language-math, pre > code.language-mermaid")) {
    const code = place.localName === "code", kind = code && place.classList.contains("language-mermaid") ? "diagram" : "math";
    const display = code || place.dataset.math === "display", marks = code ? 0 : display ? 2 : 1;
    const text = place.textContent.slice(marks, place.textContent.length - marks).trim();
    if (text && text.length < LONGEST_TEXT) jobs.push({ place: block(place), kind, text, display });
  }
  if (!jobs.length || typeof document === "undefined" || !document.body) return;
  const from = ++books, own = jobs.some(({ kind, text }) => kind === "math" && DEFINES.test(text));
  const all = (async () => {
    for (const { place, kind, text, display } of jobs) {
      try {
        if (kind === "math") {
          const svg = shapes(await drawOne(kind, text, { display, from, own }, frames));
          if (!svg) continue;
          const box = place.localName === "pre" ? place.ownerDocument.createElement("span") : place;
          svg.setAttribute("role", "img");
          svg.setAttribute("aria-label", text);
          box.dataset.math = display ? "display" : "inline";
          box.replaceChildren(svg);
          if (box !== place) place.replaceWith(box);
        } else {
          const [light, dark] = [pictureOf(await drawOne(kind, text, { dark: false }, frames)), pictureOf(await drawOne(kind, text, { dark: true }, frames))];
          const page = place.ownerDocument, box = page.createElement("picture"), image = page.createElement("img"), other = page.createElement("source");
          other.setAttribute("media", "(prefers-color-scheme: dark)");
          other.setAttribute("srcset", dark.address);
          image.setAttribute("alt", "Diagram: " + text.slice(0, 1000));
          image.setAttribute("src", light.address);
          if (light.width) image.setAttribute("width", light.width);
          box.className = "mdp-diagram";
          box.append(other, image);
          place.replaceWith(box);
        }
      } catch (error) { // The text stays, and says why.
        if (!error.mistake) { console.warn(error.message); if (!/too long/.test(error.message)) return; }
        const note = place.ownerDocument.createElement(place.localName === "pre" ? "p" : "small");
        note.className = "mdp-mistake";
        note.textContent = (error.mistake ? "Not drawn: " : "") + error.message.split("\n")[0];
        place.after(note);
      }
    }
  })();
  await Promise.race([all, new Promise((done) => setTimeout(done, patience))]);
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
    if (name === "data-math" && tag === "span" && (value === "inline" || value === "display")) copy.setAttribute(name, value);
  }
  if (node.hasAttribute("style")) for (const name of STYLES) {
    const value = node.style.getPropertyValue(name);
    if (value && !unsafeStyle(name, value)) copy.style.setProperty(name, value);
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
