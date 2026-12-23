// The two live pictures on the project's README, drawn as an item's link
// picture is (src/card.js: SVG, made a PNG with resvg and the launcher's
// Lexend), in the launcher's two themes, Beard (light) and Salt & Pepper
// (dark), transparent outside their rounded corners:
//
//   /board/readme.png, /board/readme-dark.png (1280 x 700): the five open
//     ideas with the most votes, and what is on its way to a release
//   /board/readme-community.png, /board/readme-community-dark.png
//     (1280 x 230): card images written, people on Discord, GitHub stars
//     and contributors
//   /board/readme-community-<cards|discord|stars|contributors>(-dark).png
//     (305 x 230): one of those tiles alone, so each is its own link
//
// The community's numbers come from GitHub (the cards written, counted from
// its releases, and the stars and contributors) and Discord. The timer asks
// for them once an hour (refreshCommunity) and
// keeps them in settings, so a picture never waits on another service; a
// number not known yet is a dash. Each PNG is kept in storage (MEDIA,
// readme/*.png) with a hash of what it shows and drawn again only when that
// changes. GitHub shows the pictures through its image proxy, which asks
// again after an hour (Cache-Control).
import { json } from "./http.js";
import lexend from "./gen/fonts/lexend.ttf";
import lexendSemi from "./gen/fonts/lexend-semibold.ttf";
import { ZYPER } from "./gen/zyper.js";
import { THEMES, STEP_ART, COMMUNITY_ART } from "./gen/readme-art.js";
import { svgPng } from "./card.js";
import { glyphPath } from "./pages/pixel.js";
import { KIND } from "./pages/parts.js";
import { now, allVotes, keptVotes, getSetting, putSetting, dbRefused } from "./db.js";
import { lastRemoved } from "./removed.js";
import { memberCount } from "./discord.js";
import { repoCounts, cardImageDownloads } from "./github.js";

// The pictures' design: a new one draws every kept picture again
const DESIGN = 1;
const HOUR = 3600000;

// ---- Text: people's words, measured with the font itself ----

// Each glyph's advance in Lexend, read from the font (its Unicode map,
// format 4, and hmtx), so a line is cut where it really ends
function advances(data) {
  const v = ArrayBuffer.isView(data) ? new DataView(data.buffer, data.byteOffset, data.byteLength) : new DataView(data), t = {};
  for (let i = 0, n = v.getUint16(4); i < n; i++) {
    const o = 12 + i * 16;
    t[String.fromCharCode(v.getUint8(o), v.getUint8(o + 1), v.getUint8(o + 2), v.getUint8(o + 3))] = v.getUint32(o + 8);
  }
  const em = v.getUint16(t.head + 18), long = v.getUint16(t.hhea + 34);
  let map = 0;
  for (let i = 0, n = v.getUint16(t.cmap + 2); i < n; i++) {
    const o = t.cmap + 4 + i * 8;
    if (v.getUint16(o) === 3 && v.getUint16(o + 2) === 1 && v.getUint16(t.cmap + v.getUint32(o + 4)) === 4) map = t.cmap + v.getUint32(o + 4);
  }
  const segs = map ? v.getUint16(map + 6) / 2 : 0, ends = map + 14, starts = ends + 2 * segs + 2, deltas = starts + 2 * segs, ranges = deltas + 2 * segs;
  const glyph = c => {
    for (let i = 0; i < segs && c <= 0xffff; i++) {
      if (c > v.getUint16(ends + 2 * i)) continue;
      const start = v.getUint16(starts + 2 * i), ro = v.getUint16(ranges + 2 * i);
      if (c < start) return 0;
      if (!ro) return (c + v.getInt16(deltas + 2 * i)) & 0xffff;
      const g = v.getUint16(ranges + 2 * i + ro + 2 * (c - start));
      return g ? (g + v.getInt16(deltas + 2 * i)) & 0xffff : 0;
    }
    return 0;
  };
  const known = new Map();
  return (text, size) => {
    let w = 0;
    for (const ch of text) {
      const c = ch.codePointAt(0);
      let a = known.get(c);
      if (a === undefined) known.set(c, a = v.getUint16(t.hmtx + 4 * Math.min(glyph(c), long - 1)));
      w += a;
    }
    return w * size / em;
  };
}
let fonts;
const measure = (text, size, weight = 400) => {
  fonts = fonts || { 400: advances(lexend), 600: advances(lexendSemi) };
  return fonts[weight >= 600 ? 600 : 400](text, size);
};

// A person's words as one line: no control characters (an SVG cannot carry
// them), no half of a character, one space between words
export const clean = s => String(s ?? "").replace(/[\u0000-\u001f\u007f-\u009f\ufffe\uffff]/g, " ")
  .replace(/[\ud800-\udbff](?![\udc00-\udfff])|(?<![\ud800-\udbff])[\udc00-\udfff]/g, "").replace(/\s+/g, " ").trim();
const esc = s => String(s).replace(/[&<>"']/g, c => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));

// At most n lines of at most max px. A word longer than a line is cut where
// the line ends; what does not fit ends in an ellipsis.
export function fitLines(text, size, max, n, weight = 400) {
  const fits = s => measure(s, size, weight) <= max, lines = [];
  let line = "";
  for (let word of clean(text).split(" ").filter(Boolean)) {
    if (fits(line ? `${line} ${word}` : word)) { line = line ? `${line} ${word}` : word; continue; }
    if (line) lines.push(line);
    while (!fits(word)) {
      const cs = [...word];
      let k = cs.length - 1;
      while (k > 1 && !fits(cs.slice(0, k).join(""))) k--;
      lines.push(cs.slice(0, k).join(""));
      word = cs.slice(k).join("");
    }
    line = word;
  }
  if (line) lines.push(line);
  if (lines.length <= n) return lines;
  const out = lines.slice(0, n);
  let last = out[n - 1];
  while (last && !fits(last + "…")) last = last.includes(" ") ? last.replace(/\s*\S+$/, "") : [...last].slice(0, -1).join("");
  out[n - 1] = last.replace(/[\s,;:.·-]+$/, "") + "…";
  return out;
}

// 1,234 as 1.2k, as the README's Downloads badge writes it
export function short(n) {
  if (n === null || n === undefined || n === "" || !Number.isFinite(Number(n))) return null;
  n = Math.max(0, Math.floor(Number(n)));
  if (n < 1000) return String(n);
  if (n < 10000) return `${Math.round(n / 100) / 10}k`;
  return `${Math.floor(n / 1000)}k`;
}

async function hash(s) {
  const d = await crypto.subtle.digest("SHA-256", new TextEncoder().encode(s));
  return [...new Uint8Array(d).slice(0, 8)].map(b => b.toString(16).padStart(2, "0")).join("");
}

// The last one drawn, when the database refuses. titles: it has items' titles,
// so not one from before something was removed (src/removed.js)
async function pictureOf(env, ctx, name, svg, titles = false) {
  let s;
  try { s = await svg(); } catch (e) {
    const kept = dbRefused(e) && await env.MEDIA.get(`readme/${name}.png`).catch(() => null);
    if (!kept || (titles && kept.uploaded.getTime() <= await lastRemoved(env).catch(() => Infinity))) throw e;
    return new Response(kept.body, { headers: PNG_HEAD });
  }
  return picture(env, ctx, name, s);
}
const PNG_HEAD = { "content-type": "image/png", "cache-control": "public, max-age=3600" };

// Served from storage while it shows the same; drawn again when it does not.
// An hour in GitHub's image proxy (and a browser) at most.
async function picture(env, ctx, name, svg) {
  const key = `readme/${name}.png`, v = await hash(`${DESIGN}\u0001${svg}`);
  const head = PNG_HEAD, kept = await env.MEDIA.get(key);
  if (kept && kept.customMetadata && kept.customMetadata.v === v) return new Response(kept.body, { headers: head });
  let png;
  try { png = await svgPng(svg); } catch (e) {
    // Never a broken picture on the README: the last one drawn, if any
    if (kept) return new Response(kept.body, { headers: head });
    throw e;
  }
  const put = env.MEDIA.put(key, png, { httpMetadata: { contentType: "image/png" }, customMetadata: { v } });
  if (ctx && ctx.waitUntil) ctx.waitUntil(put); else await put;
  return new Response(png, { headers: head });
}

// ---- "On the ZyperOS Board now" ----

// When an item came to the step it is in: its first event in that step
// since the last one in another (or its last change, for one with none)
const STEP_AT = `COALESCE((SELECT MIN(e.created_at) FROM events e WHERE e.request_id = r.id AND e.step = r.status
    AND e.created_at >= COALESCE((SELECT MAX(x.created_at) FROM events x WHERE x.request_id = r.id AND x.step IS NOT r.status), 0)), r.updated_at)`;

// What the picture shows, from the public items only, as the Board's own
// list shows them: the five accepted or in-progress ideas with the most
// votes; up to four items in progress or ready to test, the newest step
// first; then the latest released ones, while there is room
export async function boardNow(db, votes = null) {
  const all = async (sql, ...b) => (await db.prepare(sql).bind(...b).all()).results, n = votes || await allVotes(db);
  // The most voted first, some at a time: most of them are ideas on the board
  const byVotes = Object.entries(n).map(([id, v]) => [Number(id), v]).sort((a, b) => b[1] - a[1] || b[0] - a[0]);
  const IDEA = "r.kind = 'idea' AND r.status IN ('accepted', 'progress')", wanted = [];
  for (let i = 0; i < byVotes.length && wanted.length < 5; i += 20) {
    const some = byVotes.slice(i, i + 20), got = new Map((await all(`SELECT r.id, r.title, r.handheld FROM requests r WHERE r.id IN (${some.map(x => x[0]).join(",")}) AND ${IDEA}`)).map(r => [r.id, r]));
    for (const [id, v] of some) if (got.has(id)) wanted.push({ ...got.get(id), votes: v });
  }
  // Nobody voted for the rest: the newest
  if (wanted.length < 5) wanted.push(...(await all(`SELECT r.id, r.title, r.handheld FROM requests r WHERE ${IDEA} ORDER BY r.id DESC`)).filter(r => !n[r.id]).slice(0, 5).map(r => ({ ...r, votes: 0 })));
  const [going, released] = await Promise.all([
    all(`SELECT r.id, r.kind, r.title, r.status, r.ready_in, r.released_in, ${STEP_AT} AS step_at FROM requests r
      WHERE r.status IN ('progress', 'ready') ORDER BY step_at DESC, r.id DESC LIMIT 4`),
    all(`SELECT r.id, r.kind, r.title, r.status, r.ready_in, r.released_in, ${STEP_AT} AS step_at FROM requests r
      WHERE r.status = 'released' ORDER BY step_at DESC, r.id DESC LIMIT 5`),
  ]);
  return { wanted: wanted.slice(0, 5), going, released };
}

const W = 1280, H = 700;
// The two columns, and the room for their tiles
const LEFT = { x: 52, w: 638, text: 142 }, RIGHT = { x: 718, w: 510, text: 796 };
const TOP = 175, BOTTOM = 625, GAP = 12;
const TITLE = 21, LINE = 26, META = 15;
const tileH = (lines, min = 0) => Math.max(min, 50 + 24 * lines);
const VOTE_TILE = 76;
// The head of the Board's vote arrow (design/pixel/glyphs/up.txt): its top four rows
const UP = glyphPath("up").d.split(/(?=M)/).filter(p => Number(p.match(/^M\d+ (\d+)/)[1]) < 4).join("");

function stepLine(r) {
  const kind = KIND[r.kind] || "Post";
  if (r.status === "released") return r.released_in ? `Released in ${r.released_in}` : "Released";
  if (r.status === "ready") return `${kind} · Ready to test${r.ready_in ? ` in ${r.ready_in}` : ""}`;
  return `${kind} · In progress`;
}
const ART = { progress: STEP_ART.progress, ready: STEP_ART.test, released: STEP_ART.released };

// The tiles of each column, laid out: a title has two lines while there is
// room, and one (with an ellipsis) when there is not
export function layout(data) {
  const lmax = LEFT.x + LEFT.w - 16 - LEFT.text, rmax = RIGHT.x + RIGHT.w - 16 - RIGHT.text;
  const left = data.wanted.map((r, i) => ({ first: i === 0, votes: short(r.votes || 0), title: r.title,
    lines: fitLines(r.title, TITLE, lmax, 2), meta: fitLines(`Idea · ${r.handheld || "Every handheld"}`, META, lmax, 1)[0] || "" }));
  const total = tiles => tiles.reduce((s, x) => s + x.h, 0) + GAP * Math.max(0, tiles.length - 1);
  for (const x of left) x.h = tileH(x.lines.length, VOTE_TILE);
  for (let i = left.length - 1; i >= 0 && total(left) > BOTTOM - TOP; i--) {
    if (left[i].lines.length > 1) { left[i].lines = fitLines(left[i].title, TITLE, lmax, 1); left[i].h = tileH(1, VOTE_TILE); }
  }
  const right = [];
  const add = (r, must) => {
    for (const n of [2, 1]) {
      const lines = fitLines(r.title, TITLE, rmax, n), h = tileH(lines.length);
      const tile = { lines, h, art: ART[r.status], meta: fitLines(stepLine(r), META, rmax, 1)[0] || "" };
      if (must || total([...right, tile]) <= BOTTOM - TOP) { right.push(tile); return true; }
    }
    return false;
  };
  // Four tiles of two lines always fit
  for (const r of data.going.slice(0, 4)) add(r, true);
  for (const r of data.released) if (!add(r, false)) break;
  let y = TOP;
  for (const x of left) { x.y = y; y += x.h + GAP; }
  y = TOP;
  for (const x of right) { x.y = y; y += x.h + GAP; }
  return { left, right };
}

// A tile's title lines and the line under them, centred in it
function words(x, y, h, lines, meta, c) {
  const b = y + Math.round((h - (38 + LINE * (lines.length - 1))) / 2) + 16;
  return `<text font-size="${TITLE}" fill="${c.text}">${lines.map((l, i) => `<tspan x="${x}" y="${b + i * LINE}">${esc(l)}</tspan>`).join("")}</text>
<text x="${x}" y="${b + LINE * (lines.length - 1) + 22}" font-size="${META}" fill="${c["text-dim"]}">${esc(meta)}</text>`;
}
const empty = (col, text, c) => `<rect x="${col.x}" y="${TOP}" width="${col.w}" height="76" rx="16" fill="${c.surface}"/>
<text x="${col.x + 24}" y="${TOP + 45}" font-size="${TITLE}" fill="${c["text-dim"]}">${esc(text)}</text>`;

export function boardNowSvg(data, theme = "light") {
  const c = THEMES[theme] || THEMES.light, { left, right } = layout(data);
  const pill = "Updated as you look", pw = Math.ceil(measure(pill, 18, 600)) + 40;
  const lt = left.map(x => {
    const bx = LEFT.x + 16, by = x.y + Math.round((x.h - 52) / 2);
    return `<rect x="${LEFT.x}" y="${x.y}" width="${LEFT.w}" height="${x.h}" rx="16" fill="${c.surface}"/>
<rect x="${bx}" y="${by}" width="58" height="52" rx="12" fill="${x.first ? c.accent : c.raised}"/>
<path transform="translate(${bx + 22} ${by + 8}) scale(2)" fill="${x.first ? c["on-accent"] : c.text}" shape-rendering="crispEdges" d="${UP}"/>
<text x="${bx + 29}" y="${by + 41}" text-anchor="middle" font-size="${Math.min(21, Math.floor(21 * 48 / measure(x.votes, 21, 600)))}" font-weight="600" fill="${x.first ? c["on-accent"] : c.text}">${esc(x.votes)}</text>
${words(LEFT.text, x.y, x.h, x.lines, x.meta, c)}`;
  }).join("\n");
  const rt = right.map(x => `<rect x="${RIGHT.x}" y="${x.y}" width="${RIGHT.w}" height="${x.h}" rx="16" fill="${c.surface}"/>
<image x="${RIGHT.x + 16 + Math.floor((45 - x.art.w) / 2)}" y="${x.y + Math.floor((x.h - x.art.h) / 2)}" width="${x.art.w}" height="${x.art.h}" image-rendering="optimizeSpeed" href="${x.art.href}"/>
${words(RIGHT.text, x.y, x.h, x.lines, x.meta, c)}`).join("\n");
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${W}" height="${H}" viewBox="0 0 ${W} ${H}">
<g font-family="Lexend">
<rect width="${W}" height="${H}" rx="28" fill="${c.ground}"/>
<g transform="translate(56 46) scale(2)" shape-rendering="crispEdges">${ZYPER.paths}</g>
<text x="134" y="89" font-size="38" font-weight="600" fill="${c.text}">On the ZyperOS Board now</text>
<rect x="${1228 - pw + 1}" y="57" width="${pw - 2}" height="36" rx="18" fill="${c.surface}" stroke="${c.edge}" stroke-width="2"/>
<text x="${1228 - pw / 2}" y="81" text-anchor="middle" font-size="18" font-weight="600" fill="${c["text-soft"]}">${pill}</text>
<text x="56" y="155" font-size="20" font-weight="600" fill="${c["text-dim"]}">Most wanted</text>
<text x="722" y="155" font-size="20" font-weight="600" fill="${c["text-dim"]}">On its way</text>
${left.length ? lt : empty(LEFT, "No ideas on the Board yet", c)}
${right.length ? rt : empty(RIGHT, "Nothing on its way yet", c)}
<text x="52" y="665" font-size="19" fill="${c["text-dim"]}"><tspan font-weight="600" fill="${c["accent-ink"]}">zyperos.com/board</tspan> · post a bug or an idea, vote, follow it</text>
<text x="1228" y="665" text-anchor="end" font-size="19" fill="${c["text-dim"]}">Vote for what comes next</text>
</g>
</svg>`;
}

// What the picture shows, kept for both themes: GitHub asks for each many times
// an hour, and to find it is a read of every item's votes and steps. It is
// found again when an item changed (each step, a title, a hidden or taken down
// item sets updated_at; a translated title is a new edit), and after 15
// minutes: until then a vote may be missing, in a picture that GitHub keeps
// for an hour
const NOW = "readme_board", NOW_FORM = 1, NOW_MS = 15 * 60000;
export async function boardNowKept(env, t = now()) {
  const r = await env.DB.prepare("SELECT (SELECT MAX(updated_at) FROM requests) AS u, (SELECT MAX(id) FROM edits) AS e, (SELECT value FROM settings WHERE key = ?) AS value").bind(NOW).first();
  const v = `${NOW_FORM}.${r.u}.${r.e}`;
  let kept = null;
  try { kept = JSON.parse(r.value); } catch {}
  if (kept && kept.v === v && t - kept.at < NOW_MS && t >= kept.at) return kept.data;
  // The mark is from before the read: a change that comes meanwhile is found next time
  const data = await boardNow(env.DB, await keptVotes(env, t));
  await putSetting(env.DB, NOW, JSON.stringify({ v, at: t, data }));
  return data;
}
export async function boardNowImage(env, ctx, theme) {
  return pictureOf(env, ctx, `board-${theme}`, async () => boardNowSvg(await boardNowKept(env), theme), true);
}

// ---- The community's numbers ----

// What the timer kept: { cards, discord, stars, contributors, at }
export async function communityNumbers(db) {
  try { const v = JSON.parse(await getSetting(db, "community")); return v && typeof v === "object" ? v : {}; } catch (e) {
    // No answer is not no numbers: they would be drawn, and kept, as dashes
    if (dbRefused(e)) throw e;
    return {};
  }
}

// The card images written (src/github.js counts them from GitHub's releases
// on this same timer), as "3.5k". They were read from a file a GitHub Actions
// schedule wrote each hour, which GitHub ran about 2.5 times a day
// (2026-12-01 to 12-21, gaps up to 26 h): it delays scheduled runs under load
// and drops some.
async function cardsWritten(env) {
  const n = await cardImageDownloads(env);
  return n === null ? null : short(n);
}

// Once an hour, on the Board's timer (at: the tick's time). A number that
// does not come keeps the one before; Discord's is a dash without a server.
export async function refreshCommunity(env, at = Date.now()) {
  const t = Number(at), kept = await communityNumbers(env.DB);
  if (Number.isFinite(kept.at) && t >= kept.at && t - kept.at < HOUR) return false;
  const [cards, discord, gh] = await Promise.all([cardsWritten(env), memberCount(env), repoCounts(env)]);
  const or = (v, old) => v ?? old ?? null;
  await putSetting(env.DB, "community", JSON.stringify({
    cards: or(cards, kept.cards),
    discord: env.DISCORD_GUILD_ID && env.DISCORD_TOKEN ? or(discord, kept.discord) : null,
    stars: or(gh.stars, kept.stars),
    contributors: or(gh.contributors, kept.contributors),
    at: t,
  }));
  return true;
}

// Each tile: its icon in a column of its own on the left, the number and its
// label beside it. The icons are the site's pixel icons (4 px a cell),
// placed on whole pixels so every cell stays square
const CW = 1280, CH = 230, TILE = 305, TGAP = 20, ART_X = 20, ART_W = 80, TEXT_X = ART_X + ART_W + 18;
function tileArt(thing, x) {
  const a = COMMUNITY_ART[thing];
  return `<image x="${x + ART_X + Math.round((ART_W - a.w) / 2)}" y="${Math.round((CH - a.h) / 2)}" width="${a.w}" height="${a.h}" image-rendering="optimizeSpeed" href="${a.href}"/>`;
}
// One tile alone (only: a key of COMMUNITY_TILES) is the README's own picture
// for that card, so each card is its own link there
export const COMMUNITY_TILES = ["cards", "discord", "stars", "contributors"];
export function communitySvg(n, theme = "light", only = null) {
  const c = THEMES[theme] || THEMES.light;
  const all = [[typeof n.cards === "string" ? n.cards : short(n.cards), "Cards written", "sd"],
    [short(n.discord), "On Discord", "discord"], [short(n.stars), "GitHub stars", "star"],
    [short(n.contributors), "Contributors", "paw"]];
  const tiles = only ? [all[COMMUNITY_TILES.indexOf(only)]] : all, w = only ? TILE : CW;
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${w}" height="${CH}" viewBox="0 0 ${w} ${CH}">
<g font-family="Lexend">
${tiles.map(([value, label, thing], i) => {
    const x = i * (TILE + TGAP), [, main, k] = String(value || "–").match(/^(.*?)(k?)$/);
    // A number wider than its room is drawn smaller
    const width = measure(main, 76, 600) + (k ? 4 + measure(k, 38, 600) : 0), s = Math.min(1, (TILE - TEXT_X - 22) / width);
    return `<rect x="${x + 1}" y="1" width="${TILE - 2}" height="${CH - 2}" rx="23" fill="${c.surface}" stroke="${c.edge}" stroke-width="2"/>
${tileArt(thing, x)}
<text x="${x + TEXT_X}" y="120" font-size="${(76 * s).toFixed(1)}" font-weight="600" fill="${value ? c.text : c["text-dim"]}">${esc(main)}${k ? `<tspan dx="${(4 * s).toFixed(1)}" font-size="${(38 * s).toFixed(1)}" fill="${c["accent-ink"]}">${k}</tspan>` : ""}</text>
<text x="${x + TEXT_X + 2}" y="158" font-size="20" fill="${c["text-soft"]}">${label}</text>`;
  }).join("\n")}
</g>
</svg>`;
}

// The same numbers as data, for zyperos.com's home page (the same site): the
// buttons under its title and its own row of them. What the timer kept, an
// hour's cache, as the pictures; a number never counted is null.
export async function communityJson(env) {
  const n = await communityNumbers(env.DB);
  const pick = k => n[k] ?? null;
  return json({ cards: pick("cards"), discord: pick("discord"), stars: pick("stars"), contributors: pick("contributors"), at: pick("at") },
    200, { "cache-control": "public, max-age=3600" });
}

export async function communityImage(env, ctx, theme, only = null) {
  return pictureOf(env, ctx, only ? `community-${only}-${theme}` : `community-${theme}`,
    async () => communitySvg(await communityNumbers(env.DB), theme, only));
}
