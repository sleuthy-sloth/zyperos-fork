// What the Board answers when its database refuses. D1's free plan has a
// limit of rows for a UTC day; past it every query, reads and writes, throws
// until 00:00 UTC (dbRefused in src/db.js). The Board refuses its own queries
// the same way before that, to leave the account some rows (src/reads.js). Nothing here reads the database:
// - a page visitors have a copy of (the list, an item, the Pack) comes back as
//   it was last shown to one, with a line that says from when it is;
// - anything else is a small page, or JSON where a program asks, with status
//   503 and Retry-After. A comment's gives its words back: going back may
//   draw the page they were written on again, which is refused too.
// A handheld's logs are kept meanwhile (src/tickets.js).
import { html, json, cookies } from "./http.js";
import { withContext } from "./ctx.js";
import { pickLang, tr, fw } from "./i18n.js";
import { timeTag } from "./when.js";
import { page } from "./pages/layout.js";
import { zyper } from "./pages/zyper.js";
import { px } from "./pages/pixel.js";
import { TICKET, isHeld } from "./tickets.js";
import { lastRemoved } from "./removed.js";
import { wordsOf } from "./comments.js";
import { midnight, PAUSED } from "./reads.js";
import { unsaved } from "./pages/parts.js";

export { midnight };
const DAY = 86400000, HOME_EVERY = 10 * 60000;

// The pages that are kept for visitors (cacheKey in src/index.js), and how long
export const CACHED = /^\/board(\/(\d+|pack))?$/;
export const cacheSeconds = env => Math.min(Number(env.PAGE_CACHE_SECONDS) || 0, 300);

// The last copy's key has no version: what changed cannot be asked when it is
// needed. The list's own copy is in R2 too, where every data centre finds it.
const isHome = url => url.pathname === "/board" && !url.search;
const homeKey = lang => `pages/board-${lang}.html`;
function lastKey(url, lang) {
  const k = new URL(url);
  k.searchParams.set("__last", "1"); k.searchParams.set("__l", lang);
  return new Request(k.toString(), { method: "GET" });
}

// Only a page drawn for someone with no Board cookie at all: nothing of a
// person, their role, their drafts or their links can be in it
const visitor = req => !Object.keys(cookies(req)).some(k => k.startsWith("zb_"));
// at: when its request began, so what is removed while it is drawn is newer.
// The page goes out whatever happens to its copy
export function keepLast(req, env, ctx, url, lang, res, at) {
  const quiet = p => ctx.waitUntil(p.catch(e => console.error("a page's copy", e.message)));
  try {
    if (!visitor(req)) return;
    // Gone for visitors (hidden, taken down): its copy goes too
    if (res.status === 404) return quiet(caches.default.delete(lastKey(url, lang)));
    if (res.status !== 200) return;
    quiet(caches.default.put(lastKey(url, lang), new Response(res.clone().body, { headers: { "content-type": HTML, "cache-control": `max-age=${DAY / 1000}`, "x-board-at": String(at) } })));
    if (isHome(url)) quiet(keepHome(env, lang, res.clone(), at));
  } catch (e) { console.error("a page's copy", e.message); }
}
const HTML = "text/html; charset=utf-8";
// The list's copy in R2: when the last one is 10 minutes old, or from before
// something was removed. The database says so, in one statement that also takes
// the turn, so R2 is asked nothing and of several draws at once one writes
async function keepHome(env, lang, res, at) {
  const text = await res.text(), key = `page_copy_${lang}`, gone = "COALESCE((SELECT CAST(x.value AS INTEGER) FROM settings x WHERE x.key = 'removed_at'), 0)";
  const mine = await env.DB.prepare(`INSERT INTO settings (key, value) SELECT ?1, ?2 WHERE CAST(?2 AS INTEGER) > ${gone}
    ON CONFLICT(key) DO UPDATE SET value = excluded.value WHERE CAST(settings.value AS INTEGER) <= CAST(?2 AS INTEGER) - ${HOME_EVERY} OR CAST(settings.value AS INTEGER) <= ${gone} RETURNING key`).bind(key, String(at)).first();
  if (!mine) return;
  try { await env.MEDIA.put(homeKey(lang), text, { httpMetadata: { contentType: HTML }, customMetadata: { at: String(at) } }); } catch (e) {
    // The next draw tries again
    await env.DB.prepare("DELETE FROM settings WHERE key = ? AND value = ?").bind(key, String(at)).run();
    throw e;
  }
}
async function lastCopy(req, env, url, lang) {
  if (!(cacheSeconds(env) > 0) || req.method !== "GET" || !CACHED.test(url.pathname)) return null;
  const near = await caches.default.match(lastKey(url, lang)), far = isHome(url) ? await env.MEDIA.get(homeKey(lang)).catch(() => null) : null;
  const a = near ? { at: Number(near.headers.get("x-board-at")), text: () => near.text() } : null;
  const b = far ? { at: Number(far.customMetadata.at), text: () => far.text() } : null;
  const last = a && b ? (b.at > a.at ? b : a) : a || b;
  // Never one from before something was removed, nor when that cannot be read
  if (!last || last.at <= Date.now() - DAY || last.at <= await lastRemoved(env)) return null;
  return { at: last.at, text: await last.text() };
}

// A handheld's code in the address: the ticket of the logs it sent, also in
// the way back from the sign-in page, or on the page a form was sent from
function ticketOf(req, url) {
  const from = req.headers.get("Referer") || "";
  for (const u of [url, ...(from.startsWith(url.origin + "/") ? [new URL(from)] : [])]) {
    const t = u.searchParams.get("t") || new URLSearchParams((u.searchParams.get("return") || "").split("?")[1]).get("t");
    if (TICKET.test(t || "")) return t;
  }
  return null;
}

// The comment a refused request was to write: what postComment says of it when
// it came that far, else the words still in the request
async function commentOf(req, url, e) {
  if (e && e.comment) return e.comment;
  if (req.method !== "POST" || !/^\/board\/\d+\/comment$/.test(url.pathname) || req.bodyUsed) return null;
  return { text: wordsOf(await req.formData()), files: 0, saved: false };
}

const JSON_PATHS = /^\/board\/(?:mcp$|machine$|control-room\/stamp$|hooks\/|admin\/|api\/|oauth\/(?:token|register)$)|\.json$/;
const PICTURE = /\.(?:png|jpg|webp|mp4)$/;

// For programs, in English, as every text of the Board's for them
export const SAYS = "The Board cannot use its database until 00:00 UTC: it reached its limit for today. This request was not done. Try again after that.";

export async function softAnswer(req, env, e = null, t = Date.now()) {
  const url = new URL(req.url), lang = pickLang(req), until = midnight(t);
  const head = { "retry-after": String(Math.ceil((until - t) / 1000)), "cache-control": "no-store" };
  if (JSON_PATHS.test(url.pathname) || req.headers.get("x-zb-async") === "1") {
    return json(url.pathname === "/board/mcp" ? { jsonrpc: "2.0", id: null, error: { code: -32003, message: SAYS } }
      : url.pathname.startsWith("/board/oauth/") ? { error: "temporarily_unavailable", error_description: SAYS } : { error: SAYS }, 503, { ...head, [PAUSED]: String(until) });
  }
  if (PICTURE.test(url.pathname)) return new Response("Not now\n", { status: 503, headers: { ...head, "content-type": "text/plain; charset=utf-8", "x-board": "1" } });
  // The page's frame draws no person and no count: the database knows them
  return withContext({ person: null, lang, path: req.method === "GET" ? url.pathname + url.search : "/board" }, async () => {
    const time = timeTag(until), last = await lastCopy(req, env, url, lang).catch(() => null);
    if (last) {
      const line = html`<div class="notice last" role="status">${px("warn")}<div>${tr("This page is not current: it is from {from}. The Board shows changes again after {time}.", { from: timeTag(last.at), time })}</div></div>`;
      return new Response(last.text.replace(/<main class="[^"]*">/, m => m + line), { headers: { "content-type": HTML, "content-language": lang, "cache-control": "no-store", "x-board": "1", "x-board-cache": "last" } });
    }
    const comment = await commentOf(req, url, e).catch(() => null);
    const ticket = ticketOf(req, url), held = ticket ? await isHeld(env, ticket, until).catch(() => null) : null;
    return page({ title: tr("Not now"), status: 503, headers: head, board: false, body: html`<div class="lone">${zyper("tilt")}<h1>${tr("Not now")}</h1>
<p class="sub">${tr("The Board cannot use its database until {time}: it reached its limit for today.", { time })}</p>
<p>${comment && comment.saved ? comment.files ? tr("Your comment was saved. Not all of its files may be: look after that, and add what is missing.") : tr("Your comment was saved.") : req.method === "GET" ? tr("Nothing was lost. Open this page again after that.") : tr("What you just did was not saved: do it again after that. Nothing else was lost.")}</p>${comment && !comment.saved ? unsaved(comment.text) : ""}
${held === null ? "" : held ? html`<p class="sub"><b>${tr("The logs from your handheld are kept for 2 days. The link you opened works again after {time}.", { time })}</b></p>`
      : html`<p class="sub"><b>${tr("The logs from your handheld wait one hour at most. After {time}, send them again with {report} on the handheld.", { time, report: fw("report.row") })}</b></p>`}</div>` });
  });
}
