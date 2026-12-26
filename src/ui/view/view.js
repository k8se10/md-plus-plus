// The page behind View mode. The app sends {id, base, position}; this fetches
// the text, renders it and reports back.
import { drawIn, renderHtml, renderMdp } from "./mdp-renderer.js";

const app = window.chrome.webview;
const article = document.getElementById("rendered");
const status = document.getElementById("status");
let dispose = () => {};
let latest = 0;
let starting = false; // A document on its way with its scripts on.
let current = null; // What is on screen, with what the app sent for it.

const scrollable = () => Math.max(1, document.documentElement.scrollHeight - innerHeight);

function report(messages) {
  status.replaceChildren(...messages.map((text) => Object.assign(document.createElement("span"), { textContent: text })));
  status.hidden = messages.length === 0;
}

async function show(data, scripts = false, pictures = data.pictures) {
  latest = data.id;
  starting = scripts;
  try {
    const text = await (await fetch("document?" + data.id)).text();
    const rendered = await (data.html ? renderHtml : renderMdp)(text, {
      baseUrl: data.base, frames: data.frames, clear: true, scripts, pictures, position: data.position,
      onPosition: (position) => { data.position = position; app.postMessage("position:" + position); },
      onLink: (address, untrusted) => app.postMessage((untrusted ? "ask:" : "open:") + address),
    });
    if (data.id !== latest) return rendered.dispose();
    dispose();
    dispose = rendered.dispose;
    article.replaceChildren(rendered.fragment);
    report(rendered.warnings);
    document.body.classList.toggle("framed", rendered.framed === true);
    current = { data, rendered, scripts, pictures };
    starting = false;
    if (rendered.hasScripts) offerScripts(scripts);
    if (rendered.hasWebPictures && !pictures && !scripts) offerPictures();
  } catch (error) {
    if (data.id !== latest) return;
    article.replaceChildren();
    report(["This document could not be displayed. Press Ctrl+E to see its text. (" + error.message + ")"]);
  }
  if (!current?.rendered.framed) scrollTo({ top: data.position * scrollable(), behavior: "instant" });
  requestAnimationFrame(() => requestAnimationFrame(() => app.postMessage("shown:" + data.id)));
}

app.addEventListener("message", ({ data }) => show(data));

function offerScripts(running) {
  const line = Object.assign(document.createElement("span"), { textContent: running
    ? "This document's scripts are running, sealed off from your files and the network. Web pictures are off meanwhile."
    : "This document has scripts. They are off." });
  const button = Object.assign(document.createElement("button"), { type: "button", textContent: running ? "Stop scripts" : "Run scripts" });
  button.addEventListener("click", () => mdpToggleScripts());
  line.append(button);
  status.append(line);
  status.hidden = false;
}

function offerPictures() {
  const line = Object.assign(document.createElement("span"), { textContent: "Pictures from the web are off, as they would tell their websites that you opened this." });
  const button = Object.assign(document.createElement("button"), { type: "button", textContent: "Show pictures" });
  button.addEventListener("click", () => show(current.data, current.scripts, true));
  line.append(button);
  status.append(line);
  status.hidden = false;
}

// Called by the app.
globalThis.mdpTint = (percent) => { // How solid the page is on the window's glass.
  document.documentElement.style.setProperty("--tint", percent + "%");
  document.documentElement.classList.toggle("glass", percent < 100);
};
globalThis.mdpHidden = () => { // Scripts end with the view: a hidden one could keep the processor busy.
  if (starting) latest = starting = null; // Not shown when it arrives.
  else if (!current?.scripts) return;
  current?.rendered.dispose();
  current = null;
  article.replaceChildren();
};
globalThis.mdpDraw = async (id, frames) => { // Of a page for the printer: gives it back with its formulas and diagrams, for paper.
  const whole = new DOMParser().parseFromString(await (await fetch("drawing?" + id)).text(), "text/html"); // Inert.
  await drawIn(whole.body, { frames });
  for (const dark of whole.querySelectorAll(".mdp-diagram source")) dark.remove();
  app.postMessage("drawn:" + id + ":<!doctype html>" + whole.documentElement.outerHTML);
};
globalThis.mdpToggleScripts = () => { if (current?.rendered.hasScripts) show(current.data, !current.scripts, current.pictures); };
globalThis.mdpSelectAll = () => {
  if (current?.rendered.framed) current.rendered.send({ selectAll: true });
  else getSelection().selectAllChildren(article);
};
globalThis.mdpCopy = async () => {
  if (current?.rendered.framed) app.postMessage("copied:" + await current.rendered.selection());
  else document.execCommand("copy");
};
globalThis.mdpHeading = (heading, occurrence) => {
  if (current?.rendered.framed) return current.rendered.send({ heading, occurrence });
  const plain = (text) => text.replace(/[^\p{L}\p{N}]/gu, "");
  const found = [...article.querySelectorAll("h1,h2,h3,h4,h5,h6")].filter((each) => plain(each.textContent) === plain(heading));
  (found[occurrence] ?? found[0])?.scrollIntoView({ block: "start" });
};

let queued = false;
addEventListener("scroll", () => {
  if (queued || current?.rendered.framed) return;
  queued = true;
  requestAnimationFrame(() => {
    queued = false;
    app.postMessage("position:" + scrollY / scrollable());
  });
});

app.postMessage("ready");
