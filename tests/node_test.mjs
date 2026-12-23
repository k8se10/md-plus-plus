// The npm package in Node.js, where no browser helps. Usage: node node_test.mjs PACKAGE_FOLDER
import assert from "node:assert/strict";
import { existsSync, readFileSync } from "node:fs";
import { join, resolve } from "node:path";
import { pathToFileURL } from "node:url";

const folder = resolve(process.argv[2]), settings = JSON.parse(readFileSync(join(folder, "package.json"), "utf8"));
for (const file of settings.files) assert.ok(existsSync(join(folder, file)), file);
const { convertMdp, renderToHtml } = await import(pathToFileURL(join(folder, settings.exports["."].default)).href);

const made = await renderToHtml("# Hi\n\n<script>x()</script>\n\n[a](b.md) ![](https://o.org/x.png)\n\n```mdp-bbcode\n[b]c[/b]\n```\n", { baseUrl: "https://e.com/d/" });
assert.match(made.html, /<h1 id="user-content-hi">Hi<\/h1>/);
assert.match(made.html, /href="https:\/\/e\.com\/d\/b\.md"/);
assert.match(made.html, /<strong>c<\/strong>/);
assert.ok(!made.html.includes("script") && !made.html.includes("o.org") && made.usesFullHtml && made.hasWebPictures);

const showcase = readFileSync(new URL("../docs/showcase.mdp", import.meta.url), "utf8");
const shown = await renderToHtml(showcase, { assetPrefix: "files/" });
assert.equal(shown.warnings.length, 0);
assert.equal(shown.version, 1);
assert.ok(shown.assets.size === 3 && [...shown.assets.keys()].every((path) => shown.html.includes("files/" + path)));
assert.ok((await convertMdp(showcase)).markdown.length > 1000);
const long = await renderToHtml("Many words. ".repeat(200000)); // Its memory grows on the way.
assert.ok(long.html.length > 2000000);
console.log("NODE TESTS PASSED");
