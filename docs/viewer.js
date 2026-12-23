// SPDX-License-Identifier: MIT
import { renderMdp } from "./mdp-renderer.js";

const $ = (id) => document.getElementById(id);
const tabs = [...document.querySelectorAll("[role=tab]")];
let dispose = () => {};
let request = 0;

function select(tab) {
  for (const other of tabs) {
    const active = other === tab;
    other.setAttribute("aria-selected", active);
    other.tabIndex = active ? 0 : -1;
    $(other.getAttribute("aria-controls")).hidden = !active;
  }
}
tabs.forEach((tab, i) => {
  tab.addEventListener("click", () => select(tab));
  tab.addEventListener("keydown", (event) => {
    const step = { ArrowRight: 1, ArrowLeft: -1 }[event.key];
    if (!step) return;
    const next = tabs[(i + step + tabs.length) % tabs.length];
    select(next);
    next.focus();
  });
});

function status(messages) {
  $("status").replaceChildren(...messages.map((text) => Object.assign(document.createElement("span"), { textContent: text })));
  $("status").hidden = messages.length === 0;
}

const OWN = ["showcase.mdp", "experience.mdp", "website.mdp", "settings.mdp"]; // Documents beside this page.

async function show(text, name, baseUrl, id, scripts = false, pictures = false) {
  const rendered = await renderMdp(text, { baseUrl, scripts, pictures });
  if (id !== request) return rendered.dispose();
  dispose();
  dispose = rendered.dispose;
  $("rendered").replaceChildren(rendered.fragment);
  $("source").textContent = text;
  document.title = name + " · MDP viewer";
  status(rendered.warnings);
  document.body.classList.toggle("framed", rendered.framed === true);
  if (rendered.hasScripts) {
    const button = Object.assign(document.createElement("button"), { type: "button", textContent: scripts ? "Stop scripts" : "Run scripts" });
    button.addEventListener("click", () => show(text, name, baseUrl, id, !scripts, pictures));
    const line = Object.assign(document.createElement("span"), { textContent: scripts
      ? "This document's scripts are running, sealed off from this site and the network."
      : "This document has scripts. They are off." });
    line.append(button);
    $("status").append(line);
    $("status").hidden = false;
  }
  if (rendered.hasWebPictures && !pictures && !scripts) {
    const button = Object.assign(document.createElement("button"), { type: "button", textContent: "Show pictures" });
    button.addEventListener("click", () => show(text, name, baseUrl, id, scripts, true));
    const line = Object.assign(document.createElement("span"), { textContent: "Pictures from other websites are off, as they would tell those sites that you opened this." });
    line.append(button);
    $("status").append(line);
    $("status").hidden = false;
  }
  document.getElementById(decodeURIComponent(location.hash.slice(1)))?.scrollIntoView();
}

// Only GitHub-hosted files can be opened by link, so a crafted link cannot
// make this page fetch from anywhere else.
function rawUrl(address) {
  const url = new URL(address);
  if (url.protocol === "https:" && url.hostname === "raw.githubusercontent.com") return url.origin + url.pathname;
  const match = url.protocol === "https:" && url.hostname === "github.com" &&
    /^\/([^/]+)\/([^/]+)\/(?:blob|raw)\/(.+)$/.exec(url.pathname);
  if (!match) throw new Error("not GitHub");
  return "https://raw.githubusercontent.com/" + match.slice(1).join("/");
}

async function load(address) {
  const id = ++request;
  status(["Loading…"]);
  try {
    let url;
    try {
      url = OWN.includes(address) ? new URL(address, location.href).href : address ? rawUrl(address) : new URL(OWN[0], location.href).href;
    } catch {
      return status(["Paste the link of a file on github.com."]);
    }
    const response = await fetch(url);
    if (!response.ok) return status(["GitHub could not find that file. Check the link, and that the repository is public."]);
    await show(await response.text(), decodeURIComponent(url.split("/").pop()), url, id);
  } catch (error) {
    console.error(error);
    if (id === request) status(["That file could not be loaded."]);
  }
}

$("open").addEventListener("submit", (event) => {
  event.preventDefault();
  const address = $("address").value.trim();
  if (address) location.search = new URLSearchParams({ src: address });
});
$("file").addEventListener("change", async ({ target }) => {
  const file = target.files[0];
  if (!file) return;
  const id = ++request;
  try {
    await show(await file.text(), file.name, undefined, id);
  } catch (error) {
    console.error(error);
    status(["That file could not be opened."]);
  }
});

const src = new URLSearchParams(location.search).get("src") ?? "";
$("address").value = src;
load(src);
