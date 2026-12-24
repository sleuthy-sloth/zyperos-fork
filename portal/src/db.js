// The Board's queries, one function each. `db` is env.DB (D1).

import { markRemoved } from "./removed.js";
import { context } from "./ctx.js";
import { refreshSeasoned } from "./trust.js";

export const now = () => Date.now();
// The tool that made a change, kept beside the history line (src/mcp/act.js)
const viaTool = () => { const v = context().via; return v ? String(v).slice(0, 40) : null; };

// Names only the Board's own accounts carry (ZyperBot, src/zyperbot.js), so
// nobody passes for it. Read without case, width or accents, with the letters
// and digits that look like Latin ones read as those; then the Latin letters
// may not come within 2 edits of a reserved name, where each other letter in
// a name that mixes Latin with another script counts as one edit (a
// look-alike the table misses still costs no more than a typo)
const LOOKS = { 0: "o", 1: "l", 2: "z", 3: "e", 5: "s", 7: "t", 8: "b",
  "а": "a", "в": "b", "е": "e", "ё": "e", "з": "z", "і": "i", "ј": "j", "к": "k", "м": "m", "н": "h", "о": "o", "р": "p", "с": "c", "ѕ": "s", "т": "t", "у": "y", "х": "x", "ь": "b", "ԛ": "q", "ԝ": "w",
  "α": "a", "β": "b", "γ": "y", "ε": "e", "ζ": "z", "η": "n", "ι": "i", "κ": "k", "ν": "v", "ο": "o", "ρ": "p", "τ": "t", "υ": "y", "χ": "x",
  "օ": "o", "ս": "u", "ց": "g", "հ": "h", "ո": "n", "ყ": "y",
  "ʙ": "b", "ʏ": "y", "ᴘ": "p", "ᴇ": "e", "ʀ": "r", "ᴛ": "t", "ᴏ": "o", "ᴢ": "z", "ɡ": "g", "ı": "i" };
// Cherokee and Lisu capitals that look like Latin ones, in both cases
for (const [c, l] of Object.entries({ "Ꭺ": "a", "Ᏼ": "b", "Ꮯ": "c", "Ꭼ": "e", "Ꮐ": "g", "Ꮋ": "h", "Ꭻ": "j", "Ꮶ": "k", "Ꮮ": "l", "Ꮇ": "m", "Ꮻ": "o", "Ꮲ": "p", "Ꭱ": "r", "Ꮪ": "s", "Ꭲ": "t", "Ꮩ": "v", "Ꮃ": "w", "Ꭹ": "y", "Ꮓ": "z",
  "ꓮ": "a", "ꓐ": "b", "ꓚ": "c", "ꓓ": "d", "ꓰ": "e", "ꓝ": "f", "ꓖ": "g", "ꓧ": "h", "ꓲ": "i", "ꓙ": "j", "ꓗ": "k", "ꓡ": "l", "ꓟ": "m", "ꓠ": "n", "ꓳ": "o", "ꓑ": "p", "ꓣ": "r", "ꓢ": "s", "ꓔ": "t", "ꓴ": "u", "ꓦ": "v", "ꓪ": "w", "ꓫ": "x", "ꓬ": "y", "ꓜ": "z" }))
  LOOKS[c] = LOOKS[c.toLowerCase()] = l;
function plain(s) {
  const letters = [...String(s || "").normalize("NFKD").replace(/\p{M}/gu, "").normalize("NFKC").toLowerCase()].map(c => LOOKS[c] || c).filter(c => /\p{L}/u.test(c));
  const latin = letters.filter(c => c >= "a" && c <= "z").join("");
  return { latin, other: latin ? letters.length - latin.length : 0 };
}
function edits(a, b) {
  let row = [...Array(b.length + 1).keys()];
  for (let i = 1; i <= a.length; i++) {
    const next = [i];
    for (let j = 1; j <= b.length; j++) next[j] = Math.min(row[j] + 1, next[j - 1] + 1, row[j - 1] + (a[i - 1] === b[j - 1] ? 0 : 1));
    row = next;
  }
  return row[b.length];
}
export const reservedName = name => { const { latin, other } = plain(name); return ["zyperbot"].some(r => edits(latin, r) - other <= 2); };
// own: the Board's own account, the one place a reserved name is given
export async function createPerson(db, { name, email = null, discordCreatedAt = null, own = false }) {
  if (!own && reservedName(name)) name = "New member";
  const r = await db.prepare("INSERT INTO people (name, email, created_at, discord_created_at) VALUES (?, ?, ?, ?) RETURNING id")
    .bind(name, email, now(), discordCreatedAt).first();
  await refreshSeasoned(db, r.id);
  return r.id;
}
export const personById = (db, id) => db.prepare("SELECT * FROM people WHERE id = ?").bind(id).first();

export const identity = (db, provider, providerId) =>
  db.prepare("SELECT person_id, login FROM identities WHERE provider = ? AND provider_id = ?").bind(provider, String(providerId)).first();
export async function addIdentity(db, provider, providerId, personId, login = null) {
  await db.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES (?, ?, ?, ?)")
    .bind(provider, String(providerId), personId, login).run();
}
export async function identitiesOf(db, personId) {
  return (await db.prepare("SELECT provider, provider_id, login FROM identities WHERE person_id = ?").bind(personId).all()).results;
}

const REQUEST_FIELDS = ["kind", "title", "body", "status", "area", "handheld", "board", "found_on", "installed", "restart", "person_id",
  "origin_provider", "origin_id", "origin_name", "origin_url", "needs_design"];
// A maintainer's own post is on the board at once; ZyperBot still looks for
// the same thing there (zyperbot-queue.js ownToCheck). Any other is New
export const firstStatus = p => p && p.roles && p.roles.has("maint") && !p.blocked ? "accepted" : "new";
export async function createRequest(db, fields) {
  const cols = REQUEST_FIELDS.filter(k => fields[k] !== undefined);
  const t = now();
  const r = await db.prepare(`INSERT INTO requests (${cols.join(", ")}, created_at, updated_at) VALUES (${cols.map(() => "?").join(", ")}, ?, ?) RETURNING id`)
    .bind(...cols.map(k => fields[k]), t, t).first();
  return r.id;
}

// An item's votes that count are kept on it (votes_n): people not blocked and
// seasoned (src/trust.js); a vote from the old Discord and GitHub threads
// counts at once, while it waits for its person (pending_interest) and after
// they sign in (imported). Triggers keep the number at every write, from the
// rule in the view vote_counts (migrations/0043), and the timer when time alone
// changes it (countSeasoned in src/trust.js)
const COUNTS = "r.votes_n AS votes";
// An item's work is in main: a pull request that fixes it is merged, and none
// that is linked to it, a part of it too, is still open or a draft. The one
// rule for every page that says "merged" or counts what is built: kept on the
// item (fixed; the view item_counts has the rule in SQL, migrations/0044), and
// over an item's own list of pull requests
export const MERGED = "r.fixed AS merged";
export const inMain = prs => prs.some(p => p.rel === "fixes" && p.state === "merged") && !prs.some(p => p.state === "open" || p.state === "draft");
export const requestById = (db, id, viewerId = 0) =>
  db.prepare(`SELECT r.*, ${COUNTS}, ${MERGED},
      EXISTS (SELECT 1 FROM votes WHERE request_id = r.id AND person_id = ?) AS voted,
      EXISTS (SELECT 1 FROM follows WHERE request_id = r.id AND person_id = ?) AS followed
    FROM requests r WHERE r.id = ?`).bind(viewerId, viewerId, id).first();

// The board's lists: a status tab, then words, a handheld and a kind to narrow it
const TABS = {
  open: "r.status IN ('accepted', 'progress', 'ready')",
  ready: "r.status = 'ready'",
  released: "r.status = 'released'",
  new: "r.status = 'new'",
};
// Top: what is in progress first, then what is merged and waits for a build
// (its status is progress too), whatever their votes, then the most voted
// Sorted here: D1 counts each row that SQLite sorts once more
const RANK = r => (r.status !== "progress" ? 0 : r.merged ? 1 : 2);
const SORTS = { top: (a, b) => RANK(b) - RANK(a) || b.votes - a.votes || b.id - a.id, newest: (a, b) => b.id - a.id, last: (a, b) => b.updated_at - a.updated_at || b.id - a.id };
export const mostVoted = (a, b) => b.votes - a.votes || b.id - a.id;
// Whatever a search for a number may show: the item itself, in any of the lists
// this viewer has a tab for, New for the signed-in only
const LISTED = viewerId => `(${[TABS.open, TABS.released, ...(viewerId ? [TABS.new] : [])].join(" OR ")})`;
const NUMBER = /^#?(\d{1,9})$/;
// A search for a number (364 or #364) has that item first, from any list and
// past the handheld and the kind picked, then what has the words.
// author: the person's Board name, or for an item moved here, the name it had
// on Discord or GitHub (the tracker is never shown as a source)
export const AUTHOR = "COALESCE(pe.name, CASE WHEN r.origin_provider IN ('discord', 'github') THEN NULLIF(r.origin_name, '') END) AS author", BY = "LEFT JOIN people pe ON pe.id = r.person_id";
export async function listRequests(db, { tab = "open", sort = "top", q = "", hh = "", kind = "", planned = "", viewerId = 0, limit = 200 } = {}) {
  const where = [TABS[tab] || TABS.open], binds = [];
  // A developer's picks: the open items they marked Interested
  if (tab === "picked") { where[0] = TABS.open; where.push("EXISTS (SELECT 1 FROM interest i WHERE i.request_id = r.id AND i.person_id = ?)"); binds.push(viewerId); }
  // Every word in the title or the text, as typed (at most 6 words)
  for (const w of String(q).toLowerCase().split(/\s+/).filter(Boolean).slice(0, 6)) {
    where.push("(lower(r.title) LIKE ? ESCAPE '\\' OR lower(r.body) LIKE ? ESCAPE '\\')");
    const like = "%" + w.replace(/[\\%_]/g, x => "\\" + x) + "%"; binds.push(like, like);
  }
  if (hh) { where.push("(r.handheld = ? OR r.handheld = 'Every handheld' OR r.handheld IS NULL)"); binds.push(hh); }
  if (kind === "bug" || kind === "idea") { where.push("r.kind = ?"); binds.push(kind); }
  if (planned) { where.push("r.planned_for = ?"); binds.push(planned); }
  const order = tab === "released" && sort === "top" ? SORTS.last : sort === "newest" ? SORTS.newest : SORTS.top;
  // A visitor has no vote and no interest of their own to look for
  const mine = viewerId ? [viewerId, viewerId] : [];
  const read = (where, binds) => db.prepare(`SELECT r.id, r.kind, r.title, r.status, r.handheld, r.asked, r.ready_in, r.released_in, r.needs_design, r.planned_for, r.updated_at, ${COUNTS}, ${MERGED},
      ${AUTHOR}, ${viewerId ? `EXISTS (SELECT 1 FROM votes WHERE request_id = r.id AND person_id = ?) AS voted,
      EXISTS (SELECT 1 FROM interest WHERE request_id = r.id AND person_id = ?) AS mine_look` : "0 AS voted, 0 AS mine_look"},
      r.comments_n AS comments, r.looking_n AS looking
    FROM requests r ${BY} WHERE ${where.join(" AND ")}`).bind(...mine, ...binds);
  const number = String(q).trim().match(NUMBER), list = read(where, binds);
  const [rows, item = []] = (await db.batch(number ? [list, read(["r.id = ?", LISTED(viewerId)], [Number(number[1])])] : [list])).map(r => r.results);
  const rest = rows.sort(order).filter(r => !item.some(x => x.id === r.id));
  return [...item, ...rest].slice(0, limit).map(({ updated_at, ...r }) => r);
}

const STATUS_EXTRA = ["ready_in", "released_in", "merged_into", "close_reason", "needs_design", "area", "taken_down_from"];
export async function setStatus(db, id, status, eventText, extra = {}, personId = null) {
  // Only a reporter's own take-down keeps the step to open it again; any other change ends it
  if (!("taken_down_from" in extra)) extra = { ...extra, taken_down_from: null };
  const keys = Object.keys(extra);
  for (const k of keys) if (!STATUS_EXTRA.includes(k)) throw new Error("not a request field: " + k);
  const t = now();
  await db.batch([
    db.prepare(`UPDATE requests SET status = ?, updated_at = ?${keys.map(k => `, ${k} = ?`).join("")} WHERE id = ?`)
      .bind(status, t, ...keys.map(k => extra[k]), id),
    ...(eventText ? [db.prepare("INSERT INTO events (request_id, text, person_id, created_at, step, via) VALUES (?, ?, ?, ?, ?, ?)").bind(id, eventText, personId, t, status, viaTool())] : []),
  ]);
}
// personId: whose name the text carries, so deleting the account can take it out
export async function addEvent(db, requestId, text, personId = null) {
  await db.prepare("INSERT INTO events (request_id, text, person_id, created_at, step, via) VALUES (?, ?, ?, ?, (SELECT status FROM requests WHERE id = ?), ?)").bind(requestId, text, personId, now(), requestId, viaTool()).run();
}
export async function events(db, requestId) {
  return (await db.prepare("SELECT text, created_at, step, via FROM events WHERE request_id = ? ORDER BY created_at, id").bind(requestId).all()).results;
}

const COUNTABLE = { requests: "requests", comments: "comments" };
export async function countSince(db, table, personId, sinceMs) {
  const t = COUNTABLE[table];
  if (!t) throw new Error("cannot count " + table);
  const r = await db.prepare(`SELECT COUNT(*) AS n FROM ${t} WHERE person_id = ? AND created_at >= ?`).bind(personId, sinceMs).first();
  return r.n;
}

// When the lim-th newest row since sinceMs leaves a window of windowMs:
// the moment a person under a limit of lim may write again
export async function freesAt(db, table, personId, lim, windowMs) {
  const t = COUNTABLE[table];
  if (!t) throw new Error("cannot count " + table);
  const r = await db.prepare(`SELECT created_at FROM ${t} WHERE person_id = ? ORDER BY created_at DESC LIMIT 1 OFFSET ?`).bind(personId, lim - 1).first();
  return r ? r.created_at + windowMs : now();
}

// D1 refuses every query, reads and writes, once the free plan's rows of the
// UTC day are used ("Your account has exceeded D1's free tier daily row read
// limit", and the same with "row write limit"). Only that: another fault of
// D1 ends sooner than midnight, or is a bug, and must show as one.
export const dbRefused = e => /D1.*daily row (?:read|write) limit/i.test(`${(e && e.message) || e} ${(e && e.cause && e.cause.message) || ""}`);

export async function getSetting(db, key) {
  const r = await db.prepare("SELECT value FROM settings WHERE key = ?").bind(key).first();
  return r ? r.value : null;
}
// The pages' version: a visitor's kept page (src/index.js) is for one
// version only, so a change makes every kept page stale at once. A change may
// have removed something, so the last copies before it are not shown again
// (src/removed.js), unless the caller knows that it only added
export async function pagesChanged(env, { adds = false } = {}) {
  if (!(Number(env.PAGE_CACHE_SECONDS) > 0)) return;
  if (!adds) await markRemoved(env);
  await env.DB.prepare("INSERT INTO settings (key, value) VALUES ('page_v', '1') ON CONFLICT(key) DO UPDATE SET value = CAST(CAST(value AS INTEGER) + 1 AS TEXT)").run();
}
export async function putSetting(db, key, value) {
  await db.prepare("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(key, value).run();
}
