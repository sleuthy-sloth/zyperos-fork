// Each public item's link picture (og:image), 1200 x 630 as the Board's own
// card: its kind, title, votes, its step on the way to a release, its address
// and Zyper. Drawn as SVG, made a PNG with resvg and the launcher's Lexend,
// and kept in storage (MEDIA, cards/<id>.png) with the state it shows, so it
// is drawn again only when the item changes. The address carries that state
// (?v=), so an app that keeps a picture for an address fetches the new one.
import { Resvg, initWasm } from "@resvg/resvg-wasm";
import wasm from "@resvg/resvg-wasm/index_bg.wasm";
import lexend from "./gen/fonts/lexend.ttf";
import lexendSemi from "./gen/fonts/lexend-semibold.ttf";
import { ZYPER } from "./gen/zyper.js";
import { glyphPath } from "./pages/pixel.js";
import { STATUS, STEPS } from "./pages/parts.js";
import { requestById } from "./db.js";
import { notFound } from "./pages/layout.js";

export const PUBLIC = ["accepted", "progress", "ready", "released"];
const KIND = { bug: "Bug", idea: "Idea" };

// The state the picture shows, as ten hex digits (two FNV-1a hashes)
function fnv(s, h) {
  for (let i = 0; i < s.length; i++) { h ^= s.charCodeAt(i); h = Math.imul(h, 16777619) >>> 0; }
  return h.toString(16).padStart(8, "0");
}
// The card's design: a new one redraws every kept card
const DESIGN = 2;
export function cardVersion(r) {
  const s = [DESIGN, r.kind, r.title, r.status, r.handheld || "", r.votes || 0, r.ready_in || "", r.released_in || ""].join("\u0001");
  return (fnv(s, 2166136261) + fnv(s, 3141592653)).slice(0, 10);
}
export const cardUrl = (env, r) => `${env.ORIGIN || "https://zyperos.com"}/board/${r.id}/card.png?v=${cardVersion(r)}`;

const esc = s => String(s).replace(/[&<>"]/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;" }[c]));

// Lexend SemiBold's advance, roughly, in ems: enough to wrap a title
function width(text, size) {
  let w = 0;
  for (const c of text) {
    w += /[iljtfr'.,:;!|]/.test(c) ? 0.3 : /[mwMW]/.test(c) ? 0.86 : /[A-Z0-9]/.test(c) ? 0.66 : c === " " ? 0.27 : 0.57;
  }
  return w * size;
}
function wrap(title, size, max, lines) {
  const out = [];
  let line = "";
  for (const word of title.split(/\s+/)) {
    const next = line ? `${line} ${word}` : word;
    if (width(next, size) <= max || !line) line = next;
    else { out.push(line); line = word; }
  }
  if (line) out.push(line);
  if (out.length <= lines) return out;
  const cut = out.slice(0, lines);
  while (width(cut[lines - 1] + "…", size) > max) cut[lines - 1] = cut[lines - 1].replace(/\s*\S+$/, "");
  cut[lines - 1] += "…";
  return cut;
}

export function cardSvg(r) {
  const kind = glyphPath(r.kind === "bug" ? "bug" : "idea"), up = glyphPath("up");
  const size = width(r.title, 60) > 920 * 3 ? 50 : 60;
  const lines = wrap(r.title, size, 920, size === 60 ? 3 : 4);
  const title = lines.map((l, i) => `<tspan x="72" y="${248 + i * size * 1.14}">${esc(l)}</tspan>`).join("");
  const votes = String(r.votes || 0), pill = 74 + votes.length * 17;
  const cur = STEPS.indexOf(r.status);
  const segs = STEPS.map((_, i) => `<rect x="${pill + 100 + i * 62}" y="552" width="56" height="12" rx="6" fill="${i <= cur ? "#476b00" : "#cfcdc2"}"/>`).join("");
  const meta = `${KIND[r.kind] || "Post"} · ${r.handheld || "Every handheld"} · #${r.id}`;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="1200" height="630" viewBox="0 0 1200 630">
<rect width="1200" height="630" fill="#e6e4da"/>
<rect x="72" y="64" width="96" height="96" rx="24" fill="#bef23c"/>
<path transform="translate(87 79) scale(6)" fill="#1a1c1a" shape-rendering="crispEdges" d="${kind.d}"/>
<text x="196" y="122" font-family="Lexend" font-weight="600" font-size="26" fill="#3d403e">${esc(meta)}</text>
<text font-family="Lexend" font-weight="600" font-size="${size}" fill="#1a1c1a">${title}</text>
<rect x="72" y="510" width="${pill}" height="56" rx="16" fill="#bef23c"/>
<path transform="translate(90 524) scale(4)" fill="#1a1c1a" shape-rendering="crispEdges" d="${up.d}"/>
<text x="128" y="548" font-family="Lexend" font-weight="600" font-size="26" fill="#1a1c1a">${votes}</text>
<text x="${pill + 100}" y="538" font-family="Lexend" font-weight="600" font-size="22" fill="#3d403e">${esc(STATUS[r.status] || "")}</text>
${segs}
<text x="1128" y="548" text-anchor="end" font-family="Lexend" font-weight="600" font-size="26" fill="#476b00">zyperos.com/board/${r.id}</text>
<g transform="translate(990 52) scale(5)" shape-rendering="crispEdges">${ZYPER.paths}</g>
</svg>`;
}

// An SVG drawn in Lexend, as a PNG (the README's pictures too: src/readme.js)
let ready;
export async function svgPng(svg) {
  ready = ready || initWasm(wasm);
  await ready;
  const resvg = new Resvg(svg, { font: { fontBuffers: [new Uint8Array(lexend), new Uint8Array(lexendSemi)], loadSystemFonts: false, defaultFontFamily: "Lexend" } });
  try { return resvg.render().asPng(); } finally { resvg.free(); }
}
export const cardPng = r => svgPng(cardSvg(r));

export async function cardImage(req, env, ctx, id) {
  const r = await requestById(env.DB, id), key = `cards/${id}.png`;
  // Hidden, closed, merged or taken down: no card, and its kept copy goes
  if (!r || !PUBLIC.includes(r.status)) {
    await env.MEDIA.delete(key);
    return notFound();
  }
  const v = cardVersion(r);
  // An hour at most in a browser: a card taken down does not linger there
  const head = { "content-type": "image/png", "cache-control": "public, max-age=3600" };
  const kept = await env.MEDIA.get(key);
  if (kept && kept.customMetadata && kept.customMetadata.v === v) return new Response(kept.body, { headers: head });
  const png = await cardPng(r);
  const put = env.MEDIA.put(key, png, { httpMetadata: { contentType: "image/png" }, customMetadata: { v } });
  if (ctx && ctx.waitUntil) ctx.waitUntil(put); else await put;
  return new Response(png, { headers: head });
}
