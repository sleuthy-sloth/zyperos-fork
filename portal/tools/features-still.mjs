// node tools/features-still.mjs OUT.html [PULLS.json]: the Control Room's Features panel
// alone, drawn from the repository's own docs/feature-matrix.json with no
// Board behind it, for tools/check-features-table.py (make check-features-table).
// The panel's markup is src/features.js's, in the page's own wrappers.
import { readFileSync, writeFileSync } from "node:fs";
import { register } from "node:module";
// The Worker's bundler reads a .json import as data; node asks for the attribute
register("data:text/javascript," + encodeURIComponent('export async function load(url, ctx, next) { return next(url, url.endsWith(".json") ? { ...ctx, importAttributes: { type: "json" } } : ctx); }'));
const { model } = await import("../src/features.js");
const { view } = await import("../public/board/features.mjs");
const file = JSON.parse(readFileSync(new URL("../../docs/feature-matrix.json", import.meta.url), "utf8"));
const final = JSON.parse(readFileSync(new URL("../../site/release.json", import.meta.url), "utf8")).latest;
// The open pull requests, as the Board would know them: a file of [{ n, draft }], for a picture. None for the check
const pulls = process.argv[3] ? JSON.parse(readFileSync(process.argv[3], "utf8")) : [];
const m = model(file, { pulls, items: [], said: [], final, version: "", by: { tests: { f: { rc: null } } }, newestMerge: 1 });
writeFileSync(process.argv[2], `<!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>Features</title>
<link rel="icon" href="data:,"><link rel="stylesheet" href="/board/board.css"><link rel="stylesheet" href="/board/features.css"><script type="module" src="/board/features.mjs"></script>
<body><main class="wrap wide"><div class="cr" id="cr"><section class="panel feats" id="features"><div class="fhd"><h2>Features</h2></div>
<div class="fbody">${view(m, { show: "open", h: "", row: "", cell: "", folds: [] })}</div>
<script type="application/json" id="features-data">${JSON.stringify(m).replace(/</g, "\\u003c")}</script></section></div></main></body></html>`);
