// SPDX-License-Identifier: MIT
// Runs the MDP core for mdp-renderer.js, which starts this file as a Web Worker, so a
// long document does not hold up the page. Where that cannot be, as in Node.js, the
// renderer calls run() itself.

export const NAME = "mdp-worker";

let corePromise;
const core = () => (corePromise ??= import("./mdp-core.js").then((module) => module.default()));

// Each takes what it wants from an open document. "read" makes text of a result, and
// "give" lends the core a string.
const KINDS = {
  markdown: (c, handle, read, size, give) => ({ markdown: read(c._mdp_markdown(handle, give("document.assets"), size)) }),
  html: (c, handle, read, size, give, { baseUrl, assetPrefix, pictures }) => ({
    html: read(c._mdp_html(handle, give(baseUrl), give(assetPrefix), pictures ? 1 : 0, size)),
    usesFullHtml: c._mdp_uses_full_html(handle) === 1,
    hasWebPictures: c._mdp_has_web_pictures(handle) === 1,
  }),
  unsafeHtml: (c, handle, read, size) => ({ html: read(c._mdp_unsafe_html(handle, size)) }),
};

/** Opens the text, takes what the job's kind says, and adds what the document says about itself. */
export async function run(job) {
  const c = await core();
  const bytes = new TextEncoder().encode(job.text), kept = [];
  const give = (value) => {
    if (value === undefined) return 0;
    const string = typeof value === "string" ? new TextEncoder().encode(value) : value, at = c._malloc(string.length + 1);
    if (!at) throw new Error("Not enough memory for this document");
    c.HEAPU8.set(string, at);
    c.HEAPU8[at + string.length] = 0;
    kept.push(at);
    return at;
  };
  let handle = 0;
  try {
    const size = give(new Uint8Array(4));
    handle = c._mdp_open(give(bytes), bytes.length);
    if (!handle) throw new Error("Not enough memory for this document");
    const taken = (at) => c.HEAPU8.slice(at, at + new DataView(c.HEAPU8.buffer).getUint32(size, true));
    const words = (at) => new TextDecoder().decode(c.HEAPU8.subarray(at, c.HEAPU8.indexOf(0, at)));
    const result = KINDS[job.kind](c, handle, (at) => new TextDecoder().decode(taken(at)), size, give, job);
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
  } catch (error) {
    if (error instanceof WebAssembly.RuntimeError) corePromise = undefined, handle = 0, kept.length = 0; // It ended itself. The next document gets a new one.
    throw error;
  } finally {
    if (handle) c._mdp_close(handle);
    kept.forEach((at) => c._free(at));
  }
}

// Only as the renderer's own worker: a page may also use the renderer in a worker of its own.
if (typeof document === "undefined" && globalThis.name === NAME && typeof postMessage === "function") {
  addEventListener("message", async ({ data: { id, job } }) => {
    try {
      const result = await run(job);
      postMessage({ id, result }, [...result.assets.values()].map((bytes) => bytes.buffer));
    } catch (error) {
      postMessage({ id, error: String(error?.message ?? error) });
    }
  });
  postMessage({ ready: true });
}
