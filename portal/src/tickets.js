// Logs from a handheld's Report a Bug, sent with Wi-Fi on and no sign-in:
// the Download logs file (.tar.gz) and nothing else, read through the same
// checks as any log; 10 an hour and 40 a day from one address (testers on
// one Wi-Fi share it); 500 waiting at
// most. The answer is a ticket the QR code carries; the report sent with it
// takes the logs as the reporter's own, once, within the hour. File
// Transfer's page sends the same file from a computer, for a handheld with no
// way out of its own (Report a Bug saved it on the card): the page is the
// handheld's own address, so the answers carry CORS, for any origin, as
// nothing here rests on a cookie or on who asks.
import { now, addEvent, dbRefused } from "./db.js";
import { en } from "./i18n.js";
import { randomToken, sha256 } from "./auth/session.js";
import { archiveProblem } from "./scrub.js";
import { DAY_SQL, dayBinds } from "./media.js";

const MAX = 10 * 1024 * 1024, HOUR = 3600000, PER_HOUR = 10, PER_DAY = 40, WAITING = 500;
const ALPHABET = "abcdefghjkmnpqrstuvwxyz23456789";
export const TICKET = /^[a-z2-9]{10}$/;
const CORS = { "access-control-allow-origin": "*", "access-control-allow-methods": "POST", "access-control-allow-headers": "content-type", "access-control-max-age": "86400" };
const text = (status, body) => new Response(body + "\n", { status, headers: { "content-type": "text/plain; charset=utf-8", "x-board": "1", ...CORS } });

const tooMany = () => text(429, "Too many logs from here. Try again later."), busy = () => text(503, "The Board is busy. Try again later.");

// A browser's question before File Transfer's page posts the logs
export function ticketsPreflight() {
  return new Response(null, { status: 204, headers: { "x-board": "1", ...CORS } });
}

export async function postTicket(req, env) {
  const len = Number(req.headers.get("content-length") || 0);
  if (len > MAX) return text(413, "Logs can be 10 MB at most.");
  const ip = await sha256("ticket:" + (req.headers.get("CF-Connecting-IP") || "unknown"));
  const t0 = now();
  // The database refuses for the rest of the day (src/soft.js): the logs are kept beside it
  let refuses = false;
  // Neither the database nor R2: not kept, and the handheld says "not sent"
  const noR2 = e => { console.error("kept logs", e.message); return busy(); };
  const orRefuses = e => { if (!dbRefused(e)) throw e; refuses = true; };
  // A cheap count first, so an address over its limits costs no reading (the INSERT below is the real check)
  const c = await env.DB.prepare(`SELECT (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?1 AND created_at > ?2) AS hour,
    (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?1 AND created_at > ?3) AS day, (SELECT COUNT(*) FROM tickets WHERE request_id IS NULL AND report_id IS NULL) AS waiting`)
    .bind(ip, t0 - HOUR, t0 - 24 * HOUR).first().catch(orRefuses);
  if (refuses) { const full = await heldFull(env, ip).catch(noR2); if (full) return full; }
  else if (c.hour >= PER_HOUR || c.day >= PER_DAY) return tooMany();
  else if (c.waiting >= WAITING) return busy();
  // The bytes as they come, stopping past 10 MB whatever the request says its length is
  const bytes = await readCapped(req);
  if (!bytes) return text(413, "Logs can be 10 MB at most.");
  if (bytes[0] !== 0x1f || bytes[1] !== 0x8b) return text(400, "Send the Download logs file (.tar.gz).");
  const bad = await archiveProblem(bytes, "zyperos-logs.tar.gz");
  if (bad) return text(400, bad);
  const id = Array.from(crypto.getRandomValues(new Uint8Array(10)), b => ALPHABET[b % ALPHABET.length]).join("");
  const key = `t/${id}-${randomToken(8)}.tar.gz`;
  const t = now();
  if (refuses) return hold(env, { id, key, size: bytes.length, ip, at: t }, bytes).catch(noR2);
  // The limits and the ticket in one statement, so logs sent at once cannot pass them
  const took = await env.DB.prepare(`INSERT INTO tickets (id, key, size, ip_hash, created_at) SELECT ?1, ?2, ?3, ?4, ?5
    WHERE (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?4 AND created_at > ?6) < ?7 AND (SELECT COUNT(*) FROM tickets WHERE ip_hash = ?4 AND created_at > ?8) < ?9
    AND (SELECT COUNT(*) FROM tickets WHERE request_id IS NULL AND report_id IS NULL) < ?10`).bind(id, key, bytes.length, ip, t, t - HOUR, PER_HOUR, t - 24 * HOUR, PER_DAY, WAITING).run().catch(orRefuses);
  if (refuses) return hold(env, { id, key, size: bytes.length, ip, at: t }, bytes).catch(noR2);
  if (!took.meta.changes) {
    const w = await env.DB.prepare("SELECT COUNT(*) AS n FROM tickets WHERE request_id IS NULL AND report_id IS NULL").first();
    return w.n >= WAITING ? busy() : tooMany();
  }
  try { await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: "application/octet-stream" } }); }
  catch { await env.DB.prepare("DELETE FROM tickets WHERE id = ?").bind(id).run(); return text(500, "The logs did not save. Try again."); }
  return text(201, id);
}

// While the database refuses, a ticket is a small JSON object in R2,
// held/<ticket>, beside its logs under their usual key; heldby/<address,
// hashed>/<ticket> counts an address's. So the limits need no database.
// It gets its row when somebody opens its link (askTicket) or sends the report
// with it, so its hour starts then, up to HELD_MS later: a player who comes
// back the next morning is not too late.
const HELD = "held/", BY = "heldby/", HELD_IP = 5, HELD_MAX = 100;
export const HELD_MS = 48 * HOUR;
const markersOf = m => [HELD + m.id, `${BY}${m.ip}/${m.id}`];
const listed = async (env, prefix) => (await env.MEDIA.list({ prefix })).objects;
const heldOf = async (env, ticket) => { const o = await env.MEDIA.get(HELD + ticket); return o ? o.json() : null; };
// Kept now, and still at the time t
export const isHeld = async (env, ticket, t) => { const m = await heldOf(env, ticket); return !!m && m.at + HELD_MS > t; };
// mine: 1 when this one's own markers are among them already
async function heldFull(env, ip, mine = 0) {
  if ((await listed(env, `${BY}${ip}/`)).length >= HELD_IP + mine) return tooMany();
  return (await listed(env, HELD)).length >= HELD_MAX + mine ? busy() : null;
}
// The markers first, then the count: of logs sent at once, none passes a limit
async function hold(env, m, bytes) {
  const [marker, by] = markersOf(m);
  await env.MEDIA.put(marker, JSON.stringify(m), { httpMetadata: { contentType: "application/json" } });
  await env.MEDIA.put(by, "");
  const full = await heldFull(env, m.ip, 1);
  if (full) { await env.MEDIA.delete([marker, by]); return full; }
  try { await env.MEDIA.put(m.key, bytes, { httpMetadata: { contentType: "application/octet-stream" } }); }
  catch { await env.MEDIA.delete([marker, by]); return text(500, "The logs did not save. Try again."); }
  return text(201, m.id);
}
const hasRow = async (env, ticket) => !!(await env.DB.prepare("SELECT 1 FROM tickets WHERE id = ?").bind(ticket).first());
// A kept ticket's row, made now. Two at once make one, and the markers go only
// when it is there. False when none is kept
export async function takeHeld(env, ticket) {
  const m = await heldOf(env, ticket).catch(e => { console.error("kept logs", e.message); return null; });
  if (!m || m.at + HELD_MS <= now()) return false;
  await env.DB.prepare("INSERT OR IGNORE INTO tickets (id, key, size, ip_hash, created_at) VALUES (?, ?, ?, ?, ?)").bind(m.id, m.key, m.size, m.ip, now()).run();
  if (!(await hasRow(env, ticket))) return false;
  // Left behind, they go in two days (dropHeld)
  await env.MEDIA.delete(markersOf(m)).catch(e => console.error("kept logs", e.message));
  return true;
}
// A link with a ticket asks for its row first, and makes a kept one's. When the
// database refuses, the page that says so (src/soft.js) comes now, not after
// the report is written
export async function askTicket(env, ticket) {
  if (TICKET.test(ticket || "") && !(await hasRow(env, ticket))) await takeHeld(env, ticket);
}
// The timer: what nobody came for in HELD_MS goes, its logs before its markers,
// so a run that failed is done again. With a row, the logs are the row's
export async function dropHeld(env, t = now()) {
  const old = async prefix => (await listed(env, prefix)).filter(o => o.uploaded.getTime() < t - HELD_MS).map(o => o.key);
  for (const marker of await old(HELD)) {
    const m = await heldOf(env, marker.slice(HELD.length));
    if (!m) continue;
    if (!(await hasRow(env, m.id))) await env.MEDIA.delete(m.key);
    await env.MEDIA.delete(markersOf(m));
  }
  // An address's marker with no ticket's (a step that ended halfway)
  const alone = await old(BY);
  if (alone.length) await env.MEDIA.delete(alone);
}

async function readCapped(req) {
  if (!req.body) return new Uint8Array(0);
  const reader = req.body.getReader(), parts = [];
  let n = 0;
  for (;;) {
    const { value, done } = await reader.read();
    if (done) break;
    n += value.length;
    if (n > MAX) { try { await reader.cancel(); } catch {} return null; }
    parts.push(value);
  }
  const out = new Uint8Array(n); let o = 0;
  for (const p of parts) { out.set(p, o); o += p.length; }
  return out;
}

// The new report takes the ticket's logs: claimed in one statement, so twice is never
// The code on the handheld's screen is the claim: whoever scans it within the
// hour, once. 10 characters (about 50 bits) cannot be guessed; the logs'
// names of networks and accounts are already masked on the handheld.
export async function claimTicket(env, ticket, requestId, person) {
  if (!TICKET.test(String(ticket || ""))) return false;
  const personId = person.id;
  const take = () => env.DB.prepare("UPDATE tickets SET request_id = ? WHERE id = ? AND request_id IS NULL AND report_id IS NULL AND created_at > ? RETURNING key, size")
    .bind(requestId, ticket, now() - HOUR).first();
  const row = await take() || (await takeHeld(env, ticket) ? await take() : null);
  if (!row) return false;
  const undo = () => env.DB.prepare("UPDATE tickets SET request_id = NULL WHERE id = ?").bind(ticket).run();
  const o = await env.MEDIA.get(row.key);
  if (!o) { await undo(); return false; }
  const key = `l/${requestId}/${randomToken(12)}-zyperos-logs.tar.gz`;
  await env.MEDIA.put(key, await o.arrayBuffer(), { httpMetadata: { contentType: "application/octet-stream" } });
  // The claimer's day of uploads in the same INSERT, so reports sent at once cannot pass it
  const took = await env.DB.prepare(`INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at)
    SELECT ?, ?, ?, 'application/octet-stream', ?, 100, 'log', 'zyperos-logs.tar.gz', ? WHERE 1${DAY_SQL}`)
    .bind(key, requestId, personId, row.size, now(), ...dayBinds(person, row.size)).run();
  if (!took.meta.changes) { await env.MEDIA.delete(key); await undo(); return false; }
  await env.MEDIA.delete(row.key);
  await addEvent(env.DB, requestId, en("Logs came from the handheld"), personId);
  return true;
}

// Daily: tickets nobody claimed within the hour go, with their logs
export async function expireTickets(env, t = now()) {
  const old = (await env.DB.prepare("SELECT id, key FROM tickets WHERE request_id IS NULL AND report_id IS NULL AND created_at < ?").bind(t - HOUR).all()).results;
  for (const r of old) { await env.MEDIA.delete(r.key); await env.DB.prepare("DELETE FROM tickets WHERE id = ?").bind(r.id).run(); }
}
