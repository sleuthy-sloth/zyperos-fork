// The items' words, for the searches of similar ones: similar() here, and
// searchBoard() and findSimilar() in src/meaning.js. A search looks at every
// item's title and text, so they are kept outside the database, ready to be
// searched, and it is asked only for the items that changed since.
//
// words_v (migrations/0050) goes up with each change of what a search uses, by
// triggers, so no path that writes can be forgotten: a new item, its title,
// text, step, kind, handheld, votes, and why it was closed. The items with a
// higher one than the newest that is kept are the changes. So a change costs
// its own row, never the rest: the changes counter of the kept pages would not
// do here, since each event, claim and pull request moves it.
//
// Kept in two places, neither of them the database:
// - in the isolate, for as long as it lives;
// - in the edge cache of the data centre, for a day, so a new isolate does not
//   begin with a read of every item. That copy may be old: what changed since
//   is asked as always. It is written again once KEEP_AFTER items changed.
// Both have what only signed-in people see, New posts and closed items: the
// address of the copy is no route of the Board's, and only this file reads it.
const FORM = 1, KEEP_AFTER = 20, COPY = `https://zyperos.com/board/kept/words?form=${FORM}`, DAY_S = 86400;
// What a search may find: hidden, merged and draft items are never kept
const SEEN = ["new", "accepted", "progress", "ready", "released", "closed"];

export const flat = s => String(s || "").toLowerCase().normalize("NFKD").replace(/[^\p{L}\p{N}\s]/gu, "");
const STOP = new Set(["with", "that", "this", "when", "after", "from", "have", "does", "what", "they", "there", "would", "could", "should", "please", "also", "just", "like", "some", "into", "your", "about"]);
export const words = t => [...new Set(flat(t).split(/\s+/).filter(w => w.length >= 4 && !STOP.has(w)))];

// v: the newest change it has. copied: how many changes the copy is behind.
// items: by id, { v, id, kind, title, status, handheld, close_reason, votes, t, b }
// (t and b: the title and text as they are searched), or { v } for one that no search may find
let kept = null;
// For the tests, where one isolate runs them all: as before the first search
export const forgetWords = async () => { kept = null; try { await caches.default.delete(COPY); } catch (e) { console.error("the words' copy", e.message); } };
const put = (k, r) => {
  const had = k.items.get(r.id);
  // Two requests may ask at once, and the older answer come last
  if (had && had.v > r.words_v) return;
  k.items.set(r.id, SEEN.includes(r.status) ? { v: r.words_v, id: r.id, kind: r.kind, title: r.title, status: r.status, handheld: r.handheld, close_reason: r.close_reason, votes: r.votes_n, t: flat(r.title), b: flat(r.body) } : { v: r.words_v });
};
async function copy() {
  try {
    const r = await caches.default.match(COPY), c = r && await r.json();
    return c ? { v: c.v, copied: 0, items: new Map(c.items) } : null;
  } catch (e) { console.error("the words' copy", e.message); return null; }
}
async function keepCopy(k) {
  k.copied = 0;
  try { await caches.default.put(COPY, new Response(JSON.stringify({ v: k.v, items: [...k.items] }), { headers: { "content-type": "application/json", "cache-control": `max-age=${DAY_S}` } })); }
  catch (e) { console.error("the words' copy", e.message); }
}
// Every item that a search may find, as it is now
export async function items(db) {
  kept ??= await copy() || { v: -1, copied: 0, items: new Map() };
  const k = kept, all = k.v < 0;
  const changed = (await db.prepare("SELECT id, words_v, kind, title, body, status, handheld, close_reason, votes_n FROM requests WHERE words_v > ?").bind(k.v).all()).results;
  for (const r of changed) { put(k, r); k.v = Math.max(k.v, r.words_v); }
  k.copied += changed.length;
  if (all ? changed.length : k.copied >= KEEP_AFTER) await keepCopy(k);
  return [...k.items.values()].filter(x => x.status);
}
// How well an item has these words: twice in its title, once in its text
export const score = (x, ws) => { let n = 0; for (const w of ws) { if (x.t.includes(w)) n += 2; else if (x.b.includes(w)) n += 1; } return n; };

// Requests that look like this text: title words count twice, body words
// once, the same handheld one more; the best 5
export async function similar(db, text, handheld, { exclude = 0, includeNew = true } = {}) {
  const ws = words(text);
  if (!ws.length) return [];
  const found = [];
  for (const x of await items(db)) {
    if (x.status === "closed" || (x.status === "new" && !includeNew) || x.id === exclude) continue;
    const n = score(x, ws), all = n && handheld && x.handheld === handheld ? n + 1 : n;
    if (all >= 2) found.push({ x, n: all });
  }
  return found.sort((a, b) => b.n - a.n || b.x.votes - a.x.votes || b.x.id - a.x.id).slice(0, 5)
    .map(({ x }) => ({ id: x.id, title: x.title, status: x.status, votes: x.votes, handheld: x.handheld }));
}
