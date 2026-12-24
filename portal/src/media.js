// Pictures on a request: JPEG, PNG or WebP (told by their first bytes, not
// their names), 3 a request, 5 MB each, kept in R2. Videos: MP4 or MOV,
// 25 MB, one on a request and one in a comment (the browser makes them
// small first, but the server checks them all the same).
import { award } from "./bones.js";
import { answered, lastLogsAsk } from "./asks.js";
import { cleanJpeg, cleanPng, cleanWebp, archiveProblem, deviceTreeProblem } from "./scrub.js";
import { html, redirect, done } from "./http.js";
import { now, requestById, addEvent, dbRefused } from "./db.js";
import { notify } from "./notify.js";
import { currentPerson, randomToken, sha256 } from "./auth/session.js";
import { withContext } from "./ctx.js";
import { canSee, follow } from "./requests.js";
import { page, notFound } from "./pages/layout.js";
import { px } from "./pages/pixel.js";
import { tr, en, fw } from "./i18n.js";

const MAX = 5 * 1024 * 1024, PER = 3;
// An item has room for LOGS log files, so one post cannot fill the storage.
// When its reporter is asked for logs again, it has room for LOGS more from
// then on, LOGS_MOST in all: 50 of the largest are 500 MB, a twentieth of the
// 10 GB that R2's free plan keeps, and most logs are far smaller. A person's
// day (below) is the limit on how fast. Their slots, 100 and on, stay under
// a comment's (1000)
const LOG_MAX = 10 * 1024 * 1024, LOGS = 10, LOGS_MOST = 50, LOG_SLOT = 100;
// A day's uploads for one person, across requests (maintainers have none)
const DAY_BYTES = 60 * 1024 * 1024, DAY_FILES = 30;
// count: how many files this upload adds (several logs at once)
export async function dayFull(env, p, size, count = 1) {
  if (p.roles.has("maint")) return false;
  const d = await env.DB.prepare("SELECT COUNT(*) AS n, COALESCE(SUM(size), 0) AS b FROM media WHERE person_id = ? AND created_at > ?").bind(p.id, now() - 86400000).first();
  return d.n + count > DAY_FILES || d.b + size > DAY_BYTES;
}
// The same limit inside the INSERT, so uploads sent at once cannot pass it
export const DAY_SQL = " AND (SELECT COUNT(*) FROM media WHERE person_id = ? AND created_at > ?) < ? AND (SELECT COALESCE(SUM(size), 0) FROM media WHERE person_id = ? AND created_at > ?) + ? <= ?";
export const dayBinds = (p, size) => { const m = p.roles.has("maint"), since = now() - 86400000; return [p.id, since, m ? 1e9 : DAY_FILES, p.id, since, size, m ? 1e15 : DAY_BYTES]; };
const VIDEO_MAX = 25 * 1024 * 1024, VIDEO_SLOT = 50;
const CLEAN = { jpg: cleanJpeg, png: cleanPng, webp: cleanWebp };
// Served for an hour at a time (see serve)
function kindOf(b) {
  if (b[0] === 0xff && b[1] === 0xd8 && b[2] === 0xff) return ["image/jpeg", "jpg"];
  if (b[0] === 0x89 && b[1] === 0x50 && b[2] === 0x4e && b[3] === 0x47 && b[4] === 0x0d && b[5] === 0x0a && b[6] === 0x1a && b[7] === 0x0a) return ["image/png", "png"];
  if (String.fromCharCode(...b.slice(0, 4)) === "RIFF" && String.fromCharCode(...b.slice(8, 12)) === "WEBP") return ["image/webp", "webp"];
  return null;
}

// ---- Videos ----------------------------------------------------------------
// An MP4 or MOV starts with its ftyp box
const isMp4 = b => b.length >= 12 && String.fromCharCode(b[4], b[5], b[6], b[7]) === "ftyp";
export const isVideo = async f => isMp4(new Uint8Array(await f.slice(0, 12).arrayBuffer()));
// Boxes where a phone writes about the video (its place, its name, the
// time): each becomes a "free" box of the same size with nothing in it, so
// every offset in the file stays right. Looked for at the top, in moov and
// in each trak. Each track's kind is read from trak > mdia > hdlr: data
// tracks (a camera's GPS) keep their samples in mdat, so the caller refuses
// any track that is not picture or sound. Null when the boxes do not add up
// or there is no moov.
const DROP = new Set(["udta", "meta", "uuid", "XMP_"]);
export function readMp4(src) {
  const b = new Uint8Array(src), dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
  let moov = false, track = null;
  const tracks = [];
  const walk = (start, end, depth) => {
    for (let i = start; i < end;) {
      if (end - i < 8) return false;
      let size = dv.getUint32(i), head = 8;
      const type = String.fromCharCode(b[i + 4], b[i + 5], b[i + 6], b[i + 7]);
      if (size === 1) { if (end - i < 16) return false; size = dv.getUint32(i + 8) * 2 ** 32 + dv.getUint32(i + 12); head = 16; }
      else if (size === 0) size = end - i;
      if (size < head || i + size > end) return false;
      if (depth === 0 && type === "moov") moov = true;
      if (depth === 3) { if (type === "hdlr" && size >= head + 12) track.kind = String.fromCharCode(...b.subarray(i + head + 8, i + head + 12)); }
      else if (DROP.has(type)) { b.set([0x66, 0x72, 0x65, 0x65], i + 4); b.fill(0, i + head, i + size); }
      else if (depth === 0 && type === "moov") { if (!walk(i + head, i + size, 1)) return false; }
      else if (depth === 1 && type === "trak") { track = { kind: null }; tracks.push(track); if (!walk(i + head, i + size, 2)) return false; }
      else if (depth === 2 && type === "mdia") { if (!walk(i + head, i + size, 3)) return false; }
      i += size;
    }
    return true;
  };
  return isMp4(b) && walk(0, b.length, 0) && moov ? { bytes: b, tracks: tracks.map(t => t.kind) } : null;
}
export const scrubMp4 = src => { const r = readMp4(src); return r ? r.bytes : null; };
export async function checkVideo(f) {
  if (!f || typeof f === "string" || !f.size) return { error: tr("Pick a video first.") };
  if (f.size > VIDEO_MAX) return { error: tr("Videos can be 25 MB at most.") };
  if (!(await isVideo(f))) return { error: tr("Videos can be MP4 or MOV.") };
  const r = readMp4(new Uint8Array(await f.arrayBuffer()));
  if (!r) return { error: tr("That video could not be read. Try another one.") };
  if (!r.tracks.every(k => k === "vide" || k === "soun")) return { error: tr("This video has a data track the Board cannot check. Add it from the Board's page in a current browser: it makes the video smaller and leaves that track out.") };
  return { bytes: r.bytes, type: "video/mp4", ext: "mp4" };
}
// A video on the page: its first frame until it plays
// data-view: one of the page's pictures and videos, in the viewer board.js opens
export const videoTag = (key, label) => html`<video controls preload="metadata" playsinline src="${"/board/media/" + key}" aria-label="${label}" data-view></video>`;

// One picture a person sent: its kind by its first bytes, its metadata gone
export async function checkPicture(f) {
  if (!f || typeof f === "string" || !f.size) return { error: tr("Pick a picture first.") };
  if (f.size > MAX) return { error: tr("Pictures can be 5 MB at most.") };
  const k = kindOf(new Uint8Array(await f.slice(0, 16).arrayBuffer()));
  if (!k) return { error: tr("Pictures can be JPEG, PNG or WebP.") };
  const bytes = CLEAN[k[1]](new Uint8Array(await f.arrayBuffer()));
  return bytes ? { bytes, type: k[0], ext: k[1] } : { error: tr("That picture could not be read. Try another one.") };
}
// A comment's pictures, checked first (checkPicture), kept under the request
export async function storeCommentPictures(env, p, requestId, commentId, pics) {
  for (const x of pics) {
    const key = `r/${requestId}/c${randomToken(12)}.${x.ext}`;
    let took;
    try {
      took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, kind, comment_id, created_at)
        SELECT ?, ?, ?, ?, ?, 1000 + (SELECT COUNT(*) FROM media WHERE request_id = ? AND kind = 'comment'), 'comment', ?, ? WHERE 1${DAY_SQL}`)
        .bind(key, requestId, p.id, x.type, x.bytes.length, requestId, commentId, now(), ...dayBinds(p, x.bytes.length)).run();
    } catch (e) { if (dbRefused(e)) throw e; took = { meta: { changes: 0 } }; }
    if (!took.meta.changes) return false;
    try { await env.MEDIA.put(key, x.bytes, { httpMetadata: { contentType: x.type } }); }
    catch { await env.DB.prepare("DELETE FROM media WHERE key = ?").bind(key).run(); return false; }
  }
  return true;
}

export async function upload(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  const r = await requestById(env.DB, id, p.id);
  if (!r || r.person_id !== p.id || p.blocked || ["closed", "merged", "hidden", "draft"].includes(r.status)) return page({ title: tr("Pictures"), status: 403, body: html`<h1>${tr("Only the person who posted it can add pictures")}</h1><p><a href="${`/board/${id}`}">${tr("Back")}</a></p>` });
  const no = msg => page({ title: tr("Pictures"), status: 400, body: html`<h1>${msg}</h1><p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` });
  let f;
  try { f = (await req.formData()).get("file"); } catch { return no(tr("That file did not arrive. Try again.")); }
  if (!f || typeof f === "string") return no(tr("Pick a picture first."));
  if (f.size && await isVideo(f)) return uploadVideo(env, ctx, p, r, f, no);
  if (f.size > MAX) return no(tr("Pictures can be 5 MB at most."));
  const k = kindOf(new Uint8Array(await f.slice(0, 16).arrayBuffer()));
  if (!k) return no(tr("Pictures can be JPEG, PNG or WebP."));
  if (await dayFull(env, p, f.size)) return page({ title: tr("Pictures"), status: 429, body: html`<h1>${tr("That is a day's uploads")}</h1><p class="sub">${tr("You can add more tomorrow.")}</p><p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` });
  // What the phone hid in it (the place, the phone, the time) goes before it is kept
  const bytes = CLEAN[k[1]](new Uint8Array(await f.arrayBuffer()));
  if (!bytes) return no(tr("That picture could not be read. Try another one."));
  const key = `r/${id}/${randomToken(12)}.${k[1]}`;
  // Take one of the 3 places in one statement, so uploads at once cannot pass the limit
  let took;
  try {
    took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, created_at)
      SELECT ?, ?, ?, ?, ?, (SELECT COUNT(*) FROM media WHERE request_id = ? AND kind = 'picture'), ? WHERE (SELECT COUNT(*) FROM media WHERE request_id = ? AND kind = 'picture') < ?${DAY_SQL}`)
      .bind(key, id, p.id, k[0], bytes.length, id, now(), id, PER, ...dayBinds(p, bytes.length)).run();
  } catch (e) { if (dbRefused(e)) throw e; took = { meta: { changes: 0 } }; }
  if (!took.meta.changes) return await dayFull(env, p, bytes.length) ? page({ title: tr("Pictures"), status: 429, body: html`<h1>${tr("That is a day's uploads")}</h1><p class="sub">${tr("You can add more tomorrow.")}</p><p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` }) : no(tr("A request can have 3 pictures."));
  try { await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: k[0] } }); }
  catch { await env.DB.prepare("DELETE FROM media WHERE key = ?").bind(key).run(); return no(tr("That picture did not save. Try again.")); }
  // A picture can be what was asked (asks.js)
  await answered(env, ctx, r, p);
  return done(`/board/${id}`, "picture");
}

// One video on a request: its own place (slot), so a second cannot take it
async function uploadVideo(env, ctx, p, r, f, no) {
  const id = r.id;
  const v = await checkVideo(f);
  if (v.error) return no(v.error);
  const full = () => page({ title: tr("Videos"), status: 429, body: html`<h1>${tr("That is a day's uploads")}</h1><p class="sub">${tr("You can add more tomorrow.")}</p><p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` });
  if (await dayFull(env, p, v.bytes.length)) return full();
  const key = `r/${id}/${randomToken(12)}.mp4`;
  let took;
  try {
    took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at)
      SELECT ?, ?, ?, ?, ?, ?, 'video', ? WHERE NOT EXISTS (SELECT 1 FROM media WHERE request_id = ? AND kind = 'video')${DAY_SQL}`)
      .bind(key, id, p.id, v.type, v.bytes.length, VIDEO_SLOT, now(), id, ...dayBinds(p, v.bytes.length)).run();
  } catch (e) { if (dbRefused(e)) throw e; took = { meta: { changes: 0 } }; }
  if (!took.meta.changes) return await dayFull(env, p, v.bytes.length) ? full() : no(tr("A request can have 1 video."));
  try { await env.MEDIA.put(key, v.bytes, { httpMetadata: { contentType: v.type } }); }
  catch { await env.DB.prepare("DELETE FROM media WHERE key = ?").bind(key).run(); return no(tr("That video did not save. Try again.")); }
  await answered(env, ctx, r, p);
  return done(`/board/${id}`, "video");
}

// A video in parts (Range): Safari needs it to play, every browser to seek.
// One range of bytes; any other Range is ignored and the whole file is sent.
async function serveVideo(req, env, key, headers) {
  const h = await env.MEDIA.head(key);
  if (!h) return notFound();
  const size = h.size, base = { ...headers, "accept-ranges": "bytes" };
  const m = /^bytes=(\d*)-(\d*)$/.exec((req.headers.get("range") || "").trim());
  // A range that ends before it starts is no range (RFC 9110): the whole file
  if (m && (m[1] || m[2]) && !(m[1] !== "" && m[2] !== "" && Number(m[2]) < Number(m[1]))) {
    let start, end;
    if (m[1] === "") { start = size - Math.min(Number(m[2]), size); end = size - 1; }
    else { start = Number(m[1]); end = m[2] === "" ? size - 1 : Math.min(Number(m[2]), size - 1); }
    if (start >= size) return new Response(null, { status: 416, headers: { ...base, "content-range": `bytes */${size}` } });
    const o = await env.MEDIA.get(key, { range: { offset: start, length: end - start + 1 } });
    if (!o) return notFound();
    return new Response(o.body, { status: 206, headers: { ...base, "content-range": `bytes ${start}-${end}/${size}`, "content-length": String(end - start + 1) } });
  }
  const o = await env.MEDIA.get(key);
  if (!o) return notFound();
  return new Response(o.body, { headers: { ...base, "content-length": String(size) } });
}

export async function serve(req, env, key) {
  const m = await env.DB.prepare("SELECT request_id, type, kind, name, person_id, comment_id FROM media WHERE key = ?").bind(key).first();
  if (!m) return notFound();
  // A comment's picture goes with its comment: hidden, or its author blocked, it is gone
  // Its log is the item's, under Logs, and stays there
  if (m.comment_id && m.kind !== "log" && !(await env.DB.prepare("SELECT 1 FROM comments c JOIN people pe ON pe.id = c.person_id WHERE c.id = ? AND c.hidden = 0 AND pe.blocked = 0").bind(m.comment_id).first())) return notFound();
  const p = await currentPerson(req, env) || (m.kind === "log" ? await linkPerson(req, env, key) : null);
  const r = await requestById(env.DB, m.request_id);
  if (!canSee(r, p)) return notFound();
  if (m.kind === "log") {
    // A merged report's logs are read by whoever reads the item it joined
    const at = r && ["merged", "new"].includes(r.status) && r.merged_into ? r.merged_into : m.request_id;
    if (!p || !(p.id === m.person_id || await readsLogs(env, at, p))) {
      const why = await logsWhyNot(env, at, p);
      return why ? page({ title: tr("Logs"), status: 403, person: p, body: html`<h1>${tr("Not yet")}</h1><p class="sub">${why}</p><p><a href="${`/board/${at}#logs`}">${tr("Back to the request")}</a></p>` }) : notFound();
    }
    const o = await env.MEDIA.get(key);
    if (!o) return notFound();
    // Who downloaded it, for the one who sent it
    if (p.id !== m.person_id) await env.DB.prepare("INSERT INTO log_reads (key, person_id, at) VALUES (?, ?, ?) ON CONFLICT(key, person_id) DO UPDATE SET at = excluded.at").bind(key, p.id, now()).run();
    return new Response(o.body, { headers: { "content-type": "application/octet-stream", "content-disposition": `attachment; filename="${m.name}"`,
      "x-content-type-options": "nosniff", "cache-control": "private, no-store", "x-board": "1" } });
  }
  const open = r.status !== "hidden" && r.status !== "draft" && r.status !== "new";
  const headers = { "content-type": m.type, "x-board": "1", "x-content-type-options": "nosniff",
    // An hour at most, so a picture a maintainer hides goes away soon
    "cache-control": open ? "public, max-age=3600, must-revalidate" : "private, no-store" };
  if (m.type.startsWith("video/")) return serveVideo(req, env, key, headers);
  const o = await env.MEDIA.get(key);
  if (!o) return notFound();
  return new Response(o.body, { headers });
}

// A coding tool's links to an item's logs (log_links in src/mcp/tools.js):
// each opens one file for the person who asked, with no website sign-in, for
// LINK_MS. Only the token's hash is kept.
export const LINK_MS = 10 * 60 * 1000;
export async function logLinks(env, p, rows) {
  const until = now() + LINK_MS;
  await env.DB.prepare("DELETE FROM log_links WHERE expires_at <= ?").bind(now()).run();
  const out = [];
  for (const m of rows) {
    const t = randomToken();
    await env.DB.prepare("INSERT INTO log_links (token_hash, key, person_id, expires_at) VALUES (?, ?, ?, ?)").bind(await sha256(t), m.key, p.id, until).run();
    out.push({ name: m.name, size: m.size, added: new Date(m.created_at).toISOString(), url: `${env.ORIGIN}/board/media/${m.key}?t=${t}` });
  }
  return { logs: out, expires_at: new Date(until).toISOString() };
}
// The person a link was made for, while it lasts and only for its own file;
// serve() then checks their rights as it does for a signed-in person
async function linkPerson(req, env, key) {
  const t = new URL(req.url).searchParams.get("t");
  if (!t || t.length > 100) return null;
  const l = await env.DB.prepare("SELECT person_id FROM log_links WHERE token_hash = ? AND key = ? AND expires_at > ?").bind(await sha256(t), key, now()).first();
  return l ? withContext({ actAs: l.person_id }, () => currentPerson(new Request(env.ORIGIN + "/board"), env)) : null;
}

// An item's files: its own, and those of reports merged into it (they show
// here, "from #N"). Which those are is found once for a page: it is a read of every merged item
const joined = new WeakMap();
export const joinedTo = (env, r) => { if (!joined.has(r)) joined.set(r, env.DB.prepare("SELECT id, status FROM requests WHERE merged_into = ? AND status IN ('merged', 'new')").bind(r.id).all().then(x => x.results)); return joined.get(r); };
const withThem = async (env, r, steps) => { const ids = [r.id, ...(await joinedTo(env, r)).filter(x => steps.includes(x.status)).map(x => x.id)]; return `m.request_id IN (${ids.join(",")})`; };
// Logs are private (only the item's log readers): a post waiting to join shows its logs there at once
export async function mediaBlock(env, r, p) {
  const rows = (await env.DB.prepare(`SELECT m.key, m.request_id, m.kind FROM media m WHERE ${await withThem(env, r, ["merged"])} AND m.kind IN ('picture', 'video') ORDER BY m.created_at`).all()).results;
  const pics = rows.filter(x => x.kind === "picture"), vids = rows.filter(x => x.kind === "video");
  const own = n => rows.filter(x => x.kind === n && x.request_id === r.id).length;
  const mine = p && r.person_id === p.id && (own("picture") < PER || !own("video")) && !["closed", "merged", "hidden"].includes(r.status);
  if (!rows.length && !mine) return "";
  return html`${pics.length ? html`<div class="pics">${pics.map(x => html`<a href="${"/board/media/" + x.key}" data-view><img src="${"/board/media/" + x.key}" alt="${x.request_id === r.id ? tr("A picture from the reporter") : tr("A picture from #{id}", { id: x.request_id })}" title="${x.request_id === r.id ? "" : tr("from #{id}", { id: x.request_id })}" loading="lazy"></a>`)}</div>` : ""}
${vids.length ? html`<div class="vids">${vids.map(x => videoTag(x.key, x.request_id === r.id ? tr("A video from the reporter") : tr("A video from #{id}", { id: x.request_id })))}</div>` : ""}
${mine ? html`<form method="post" action="${`/board/${r.id}/media`}" enctype="multipart/form-data" class="row2" data-media><label class="filebtn" for="pic">${tr("Add a picture or a video")}</label><input id="pic" class="sr" type="file" name="file" accept="image/jpeg,image/png,image/webp,video/mp4,video/quicktime,video/webm" required><span class="small" data-vstate>${tr("Up to 3 pictures and 1 video")}</span><button type="button" class="btn quiet small" data-vcancel hidden>${tr("Cancel")}</button><button class="btn">${tr("Upload")}</button></form>` : ""}`;
}

// ---- Logs -----------------------------------------------------------------
// An item's logs, on a bug or an idea: File Transfer's Download logs file (.tar.gz), a .zip, a text
// log such as zyperos-setup.txt, or the board's device tree (.dtb, .dtbo) a
// developer asked for, or a new handheld needs. Added any time by anyone
// signed in, here or with a comment (src/comments.js), who then follows the
// item; seen only by whoever added each and the item's developers, and always
// as a download.
const DTB = /\.dtbo?$/i;
// A text log by its name; what it holds is looked at after its padding is off
const TEXT = /\.(txt|log)$/i;
// What a file picker offers for logs
export const LOG_ACCEPT = ".gz,.tgz,.zip,.txt,.log,.dtb,.dtbo,application/gzip,application/zip,text/plain";
const LOG_NAME = /\.(zip|t?gz|txt|log|dtbo?)$/i;
// U-Boot and some tools fill a log's last block with zero bytes: they are not
// of the log, and are not kept
const unpadded = b => { let n = b.length; while (n && !b[n - 1]) n--; return n === b.length ? b : b.subarray(0, n); };
function logKind(b, name) {
  if (b[0] === 0x1f && b[1] === 0x8b) return true;
  if (b[0] === 0x50 && b[1] === 0x4b && b[2] === 0x03 && b[3] === 0x04) return true;
  if (TEXT.test(name) && !b.slice(0, 8192).includes(0)) return true;
  return false;
}
// What a file picked with a comment is: "log", "video", "picture", or null. A
// log's name is enough, so what its sender takes for private is never shown as
// a picture; an archive is a log whatever its name
export async function fileKind(f) {
  if (LOG_NAME.test(f.name)) return "log";
  if (await isVideo(f)) return "video";
  const b = new Uint8Array(await f.slice(0, 16).arrayBuffer());
  return kindOf(b) ? "picture" : logKind(b, "") ? "log" : null;
}
const cleanName = n => String(n || "log").split(/[\\/]/).pop().replace(/[^A-Za-z0-9._-]+/g, "-").replace(/^[-.]+/, "").slice(0, 80) || "log";
// Logs hold a person's own details: they open only for whoever added them,
// maintainers, and the developers on the request's approved claim whose
// GitHub account is 30 days old or whom a maintainer let in
const LOG_DAYS = 30, DAY = 86400000;
const githubDays = p => p.github_created_at ? Math.floor((now() - p.github_created_at) / DAY) : 0;
const logsOpenTo = p => p.roles.has("maint") || !!p.logs_ok || githubDays(p) >= LOG_DAYS;
// Why a developer on the claim cannot read them yet, or "" when they can (or are not on it)
export async function logsWhyNot(env, requestId, p) {
  if (!p || p.blocked || p.roles.has("maint")) return "";
  const c = await env.DB.prepare("SELECT c.approved FROM claim_people cp JOIN claims c ON c.request_id = cp.request_id WHERE cp.request_id = ? AND cp.person_id = ?").bind(requestId, p.id).first();
  if (!c) return "";
  if (!c.approved) return tr("The logs open once a maintainer approves your claim.");
  if (!logsOpenTo(p)) { const d = githubDays(p); return tr("Logs open for developers whose GitHub account is {days} days old, or once a maintainer lets you in. Yours is {n} days old.", { days: LOG_DAYS, n: d }); }
  return "";
}
export async function readsLogs(env, requestId, p) {
  if (!p || p.blocked) return false;
  if (p.roles.has("maint")) return true;
  if (!logsOpenTo(p)) return false;
  return !!(await env.DB.prepare("SELECT 1 FROM claim_people cp JOIN claims c ON c.request_id = cp.request_id WHERE cp.request_id = ? AND cp.person_id = ? AND c.approved = 1").bind(requestId, p.id).first());
}
// A maintainer lets a developer read logs before their GitHub account is 30 days old
export async function allowLogs(req, env, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const who = Number((await req.formData()).get("person"));
  if (Number.isInteger(who) && who > 0) await env.DB.prepare("UPDATE people SET logs_ok = 1 WHERE id = ?").bind(who).run();
  return done(`/board/${id}#logs`, "saved");
}

// The item's log files: how many it has, and how many it can have now
export async function logRoom(env, id) {
  const asked = await lastLogsAsk(env, id);
  const r = await env.DB.prepare("SELECT COUNT(*) AS have, COALESCE(SUM(created_at <= ?), 0) AS before FROM media WHERE request_id = ? AND kind = 'log'").bind(asked || 0, id).first();
  const limit = Math.min(LOGS_MOST, r.before + LOGS);
  return { have: r.have, limit, left: Math.max(0, limit - r.have) };
}
// Why there is no place for these files, and what to do about it
function noRoom({ limit, left }, picked) {
  if (left && picked > 1) return tr("There is room for {n} more log files here, and you picked {picked}. Put them in one .zip: it counts as one file.", { n: left, picked });
  if (limit >= LOGS_MOST) return tr("This item has {max} log files, the most it can have. Write a comment, and a maintainer says where to send more.", { max: LOGS_MOST });
  return tr("This item has no room for more log files. Write a comment, and ask a maintainer to ask you for your logs again: that makes room for {n} more.", { n: LOGS });
}

// The checks of log files, each before any is kept, so a bad one keeps none:
// each one's size, the item's places left, the day's files and bytes with
// what comes beside them (more), then what is in each. { stop: [status, why] }
// or { ready, room }
export async function checkLogs(env, p, id, files, more = { count: 0, size: 0 }) {
  const which = (f, why) => files.length > 1 ? tr("{file}: {why}", { file: cleanName(f.name), why }) : why, stop = (status, why) => ({ stop: [status, why] });
  const big = files.find(f => f.size > LOG_MAX);
  if (big) return stop(400, which(big, tr("A log file can be 10 MB at most.")));
  const room = await logRoom(env, id);
  if (files.length > room.left) return stop(400, noRoom(room, files.length));
  if (await dayFull(env, p, files.reduce((n, f) => n + f.size, more.size), files.length + more.count)) return stop(429, tr("That is a day's uploads. You can add more tomorrow."));
  const ready = [];
  for (const f of files) {
    const name = cleanName(f.name);
    let bytes = new Uint8Array(await f.arrayBuffer());
    // An archive keeps every byte, whatever it is named
    if (TEXT.test(name) && !logKind(bytes, "")) bytes = unpadded(bytes);
    // A name that says device tree must be one; any other is a log by its first bytes
    const bad = DTB.test(name) ? deviceTreeProblem(bytes)
      : !bytes.length ? tr("This file is empty: it holds only zero bytes. Save the log again and send that.")
      : TEXT.test(name) && !logKind(bytes, name) ? tr("This file is not plain text: it has zero bytes in it. Save it as text (UTF-8), or put it in a .zip.")
      : !logKind(bytes, name) ? tr("Logs can be File Transfer's Download logs file (.tar.gz), a .zip, a .txt or .log file, or a device tree (.dtb, .dtbo).")
      : await archiveProblem(bytes, name);
    if (bad) return stop(400, which(f, bad));
    ready.push({ name, bytes });
  }
  return { ready, room };
}
// Keeps checked logs, of a comment when one is given. Who added one follows
// the item from then on, as its reporter hears of it anyway. kept: how many;
// stop: why the rest were not
export async function keepLogs(env, ctx, p, r, { ready, room }, commentId = null) {
  const id = r.id;
  let kept = 0, stop = null;
  for (const { name, bytes } of ready) {
    const key = `l/${id}/${randomToken(12)}-${name}`;
    let took;
    try {
      took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, comment_id, created_at)
        SELECT ?, ?, ?, 'application/octet-stream', ?, ? + (SELECT COUNT(*) FROM media WHERE request_id = ? AND kind = 'log'), 'log', ?, ?, ?
        WHERE (SELECT COUNT(*) FROM media WHERE request_id = ? AND kind = 'log') < ?${DAY_SQL}`).bind(key, id, p.id, bytes.length, LOG_SLOT, id, name, commentId, now(), id, room.limit, ...dayBinds(p, bytes.length)).run();
    } catch (e) { if (dbRefused(e)) throw e; took = { meta: { changes: 0 } }; }
    if (!took.meta.changes) { stop = await dayFull(env, p, bytes.length) ? [429, tr("That is a day's uploads. You can add more tomorrow.")] : [400, noRoom(await logRoom(env, id), 1)]; break; }
    try { await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: "application/octet-stream" } }); }
    catch { await env.DB.prepare("DELETE FROM media WHERE key = ?").bind(key).run(); stop = [400, tr("That file did not save. Try again.")]; break; }
    kept++;
  }
  // The ones kept: one update for them all, joined with this person's last
  // ones on the post (src/notify.js)
  if (kept) {
    if (r.person_id !== p.id && !r.followed) await follow(env.DB, id, p.id).run();
    const said = n => n === 1 ? en("{name} added logs to #{id}.", { name: p.name, id }) : en("{name} added {n} log files to #{id}.", { name: p.name, n, id });
    await notify(env, ctx, id, said(kept), { to: "claimers", actor: p.id, join: { key: `logs:${p.id}`, add: kept, text: said } });
  }
  return { kept, stop };
}

export async function addLog(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  const r = await requestById(env.DB, id, p.id);
  const no = (status, msg) => page({ title: tr("Logs"), status, body: html`<h1>${msg}</h1><p><a href="${`/board/${id}#logs`}">${tr("Back to the request")}</a></p>` });
  if (!canSee(r, p) || ["closed", "merged", "hidden", "draft"].includes(r.status)) return no(403, tr("This request takes no logs now."));
  if (p.blocked) return no(403, tr("You cannot add logs here."));
  // One file or several at once (a crash's logs come in a few), up to the places left
  let files;
  try { files = (await req.formData()).getAll("file").filter(x => typeof x !== "string" && x.size); } catch { return no(400, tr("That file did not arrive. Try again.")); }
  if (!files.length) return no(400, tr("Pick your log file first."));
  const ok = await checkLogs(env, p, id, files);
  if (ok.stop) return no(...ok.stop);
  const { kept, stop } = await keepLogs(env, ctx, p, r, ok);
  if (kept) await answered(env, ctx, r, p);
  if (stop) return no(...stop);
  return done(`/board/${id}#logs`, "logs");
}

// Where each handheld keeps its logs on the card
// Each handheld's folder on the card (.userdata/<it>/logs), for the item
// page's steps and ZyperBot's asks
export const LOG_DIR = { "GKD Pixel 2": "pixel2", "TrimUI Brick": "brick", "TrimUI Smart Pro": "smartpro", "R36S": "r36s" };
const HOW = hh => html`<details class="how"><summary>${tr("How to get your logs")}</summary><ol>
<li>${tr("On the handheld, open {path} (or {usb} with the cable in).", { path: html`<b>MENU &gt; ${fw("sysmenu.xfer_wifi")}</b>`, usb: html`<b>${fw("sysmenu.xfer_cable")}</b>` })}</li>
<li>${tr("Open the address it shows in a browser on your computer or phone.")}</li>
<li>${tr("Click {dl} (behind {more} on a phone). You get one {file} file. Names of networks, headsets and accounts are hidden in it.", { dl: html`<b>${fw("web.help.download")}</b>`, more: html`<b>⋯</b>`, file: html`<code>.tar.gz</code>` })}</li>
<li>${tr("Add that file here.")}</li></ol>
<p class="small"><b>${tr("No Wi-Fi?")}</b> ${tr("{report} saves the logs on the card as {file}, in its top folder. Add that file here.", { report: html`<b>MENU &gt; ${fw("sysmenu.about")} &gt; ${fw("report.row")}</b>`, file: html`<code>zyperos-logs.tar.gz</code>` })}</p>
<p class="small"><b>${tr("Screen black?")}</b> ${tr("Turn the handheld off and put its card in a computer. Make a .zip of the folder {folder} and add it here.", { folder: LOG_DIR[hh] ? html`<code>${`.userdata/${LOG_DIR[hh]}/logs`}</code>` : tr("{logs} in the card's {userdata} folder", { logs: html`<code>logs</code>`, userdata: html`<code>.userdata</code>` }) })}</p>
<p class="small">${tr("If the handheld restarted by itself, write the code from {menu} in a comment. If the first start stopped, add {file} from the card's boot drive.", { menu: html`<b>MENU &gt; ${fw("sysmenu.about")} &gt; ${fw("lastboot.row")}</b>`, file: html`<code>zyperos-setup.txt</code>` })}</p>
<p class="small"><b>${tr("A developer asked for your handheld's device tree?")}</b> ${tr("Add the {file} file from the boot drive of the card it came with, as it is, or in a .zip with your logs.", { file: html`<code>.dtb</code>` })}</p></details>`;

// A maintainer's mark: these logs helped find the cause; their sender earns 10
export async function logsHelped(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint")) return notFound();
  const key = String((await req.formData()).get("key") || "");
  const m = await env.DB.prepare("SELECT person_id FROM media WHERE key = ? AND request_id = ? AND kind = 'log'").bind(key, id).first();
  if (m && m.person_id !== p.id) await award(env, m.person_id, "logs_helped", `media:${key}`, 10, { ctx });
  return done(`/board/${id}#logs`, "saved");
}

export async function logsBlock(env, r, p) {
  const rows = (await env.DB.prepare(`SELECT m.key, m.name, m.size, m.person_id, m.created_at, m.request_id, pe.name AS who FROM media m JOIN people pe ON pe.id = m.person_id
    WHERE ${await withThem(env, r, ["merged", "new"])} AND m.kind = 'log' ORDER BY m.created_at`).all()).results;
  const open = !["closed", "merged", "hidden", "draft", "released"].includes(r.status);
  // An idea's files are seldom logs (a new handheld's .dtb), so its button says files
  const add = r.kind === "bug" ? tr("Add logs") : tr("Add files");
  const canAdd = open && !!p && !p.blocked, room = canAdd ? await logRoom(env, r.id) : null;
  const reads = await readsLogs(env, r.id, p);
  const sees = x => p && (reads || x.person_id === p.id);
  const why = rows.length ? await logsWhyNot(env, r.id, p) : "";
  // Who downloaded each log, for its sender and maintainers
  const mine = rows.filter(x => p && (x.person_id === p.id || p.roles.has("maint")));
  const readers = {};
  if (mine.length) for (const x of (await env.DB.prepare(`SELECT lr.key, pe.name FROM log_reads lr JOIN people pe ON pe.id = lr.person_id WHERE lr.key IN (${mine.map(() => "?").join(",")}) ORDER BY lr.at`).bind(...mine.map(x => x.key)).all()).results) (readers[x.key] = readers[x.key] || []).push(x.name);
  // A maintainer sees who on the claim waits for the 30 days, and lets them in
  const waiting = p && p.roles.has("maint") && rows.length ? (await env.DB.prepare(`SELECT pe.id, pe.name, pe.github_created_at FROM claim_people cp JOIN people pe ON pe.id = cp.person_id
    WHERE cp.request_id = ? AND pe.logs_ok = 0 AND (pe.github_created_at IS NULL OR pe.github_created_at > ?)`).bind(r.id, now() - LOG_DAYS * DAY).all()).results : [];
  const kb = n => n < 1024 * 1024 ? `${Math.max(1, Math.round(n / 1024))} KB` : `${(n / 1048576).toFixed(1)} MB`;
  const count = tr("{n} log files", { n: rows.length });
  return html`<section class="logs" id="logs" aria-label="${tr("Logs")}"><h2 class="sr">${tr("Logs")}</h2>
${rows.length ? html`<p class="small">${count}. ${tr("Only whoever added each one, the developers working on it and maintainers can open them.")}</p>
<ul class="loglist">${rows.filter(sees).map(x => html`<li><a href="${"/board/media/" + x.key}" download>${x.name}</a> <span class="small">${kb(x.size)} · ${x.who}${x.request_id !== r.id ? ` · ${tr("from #{id}", { id: x.request_id })}` : ""}${readers[x.key] ? ` · ${tr("Downloaded by {names}", { names: readers[x.key].join(", ") })}` : ""}</span>${p && p.roles.has("maint") && x.person_id !== p.id ? html` <form method="post" action="${`/board/${r.id}/logs/helped`}" class="inline"><input type="hidden" name="key" value="${x.key}"><button class="btn small quiet" title="${tr("Its sender earns 10 bones")}">${tr("They helped")}</button></form>` : ""}</li>`)}</ul>` : r.kind === "bug" ? html`<p class="small">${tr("No logs yet.")}</p>` : ""}
${why ? html`<div class="notice" role="status">${px("warn")}<div>${why}</div></div>` : ""}
${waiting.map(w => html`<form method="post" action="${`/board/${r.id}/logs/allow`}" class="inline"><input type="hidden" name="person" value="${w.id}"><span class="small">${tr("{name}'s GitHub account is {n} days old.", { name: w.name, n: githubDays(w) })} </span><button class="btn small">${tr("Let {name} read logs", { name: w.name })}</button></form>`)}
${!p && open ? html`<details class="addlogs"><summary>${add}</summary>${HOW(r.handheld)}<a class="btn" href="${"/board/signin?return=" + encodeURIComponent(`/board/${r.id}#logs`)}">${r.kind === "bug" ? tr("Sign in to add your logs") : tr("Sign in to add your files")}</a></details>` : ""}
${canAdd && !room.left ? html`<p class="small">${noRoom(room, 1)}</p>` : ""}
${canAdd && room.left ? html`<details class="addlogs"><summary>${add}</summary>${HOW(r.handheld)}<p class="small">${tr("There is room for {n} more log files here. A .zip counts as one.", { n: room.left })}</p><form method="post" action="${`/board/${r.id}/logs`}" enctype="multipart/form-data" class="row2"><label class="filebtn" for="logf">${tr("Add a log or .dtb file")}</label><input id="logf" class="sr" type="file" name="file" accept="${LOG_ACCEPT}" multiple required><button class="btn">${tr("Upload")}</button></form></details>` : ""}
</section>`;
}
