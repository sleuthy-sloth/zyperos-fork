// The pack's ranking: who has bones, by the page's four tabs, each with their
// rank. The Board's list shows its first place and yours (packCard), the pack's
// page the whole of it (src/pack.js).
//
// It is made from every bone that counts, so it is kept as one value (settings,
// pack_ranking) and made again only when something it is made from changed.
// pack_changes says so: triggers (migrations/0050) count each change of a bone,
// of a person's name, block or deletion, of what a test report proves, and of
// the credits from before the Board, so no path that writes can be forgotten.
// Nothing of it depends on the time: a bone begins to count when its row says
// so. A new source of the ranking needs its triggers.
//
// It has nobody's own things in it: names, bones and ranks, which the page
// shows to everyone.
import { putSetting } from "./db.js";
import { rankOf, KIND_OF, LOGS_PROVED } from "./bones.js";
import { unclaimed } from "./founding.js";

const KEY = "pack_ranking", FORM = 1;
// Which bones a tab counts
const COUNTS = { season: b => b.season === null, all: () => true, testers: b => ["answer", "verify", "logs_helped"].includes(b.kind), shipped: b => ["bug_fixed", "idea_shipped", "pr_released"].includes(b.kind) };

async function make(db) {
  const bones = await db.prepare("SELECT person_id, amount, kind, season, created_at FROM bones WHERE status = 'ok'").all(), ids = [...new Set(bones.results.map(b => b.person_id))];
  const [people, logs, before] = await Promise.all([
    // Nobody blocked or gone is in it
    db.prepare(`SELECT id, name FROM people WHERE id IN (${ids.join(",")}) AND blocked = 0 AND deleted_at IS NULL`).all(),
    db.prepare(`SELECT DISTINCT person_id FROM reports WHERE ${LOGS_PROVED}`).all(),
    unclaimed(db),
  ]);
  const of = new Map(people.results.map(p => [p.id, { ...p, bones: [] }])), proved = new Set(logs.results.map(r => r.person_id));
  for (const b of bones.results) if (of.has(b.person_id)) of.get(b.person_id).bones.push(b);
  const list = [...of.values()].map(({ id, name, bones: all }) => {
    const facts = { deeds: all.length, kinds: new Set(all.map(b => KIND_OF[b.kind]).filter(Boolean)).size, fixed: all.some(b => b.kind === "bug_fixed"), logs: proved.has(id), seasons: new Set(all.map(b => b.season ?? "now")).size };
    // Each tab: the bones, and when the first of them came, or null with none
    const sum = is => { const these = all.filter(is); return these.length ? [these.reduce((n, b) => n + b.amount, 0), Math.min(...these.map(b => b.created_at))] : null; };
    return { id, name, rank: rankOf(sum(COUNTS.all)[0], facts), ...Object.fromEntries(Object.entries(COUNTS).map(([tab, is]) => [tab, sum(is)])) };
  });
  return { people: list, before: before.map(p => ({ name: p.name, rank: rankOf(p.all, p.facts), all: p.all, shipped: p.shipped })) };
}
async function kept(db) {
  const r = await db.prepare("SELECT (SELECT n FROM pack_changes WHERE id = 1) AS n, (SELECT value FROM settings WHERE key = ?) AS value").bind(KEY).first();
  try { const k = JSON.parse(r.value); if (k.form === FORM && k.n === r.n) return k.ranking; } catch {}
  // The count is from before the read: a change that comes meanwhile makes the next reader make it again
  const ranking = await make(db);
  // A page that only reads is not refused because this could not be kept
  await putSetting(db, KEY, JSON.stringify({ form: FORM, n: r.n, ranking })).catch(e => console.error("the pack's ranking", e.message));
  return ranking;
}
// A tab's list, the most bones first, and of two alike who had theirs first:
// [{ id, name, n, rank }]. Who waits for a first sign-in (id null, unclaimed)
// is in All time and Shipped, after the people with as many
export async function ranking(db, tab) {
  const { people, before } = await kept(db);
  const list = people.filter(p => p[tab]).sort((a, b) => b[tab][0] - a[tab][0] || a[tab][1] - b[tab][1] || a.id - b.id).map(p => ({ id: p.id, name: p.name, n: p[tab][0], rank: p.rank }));
  return tab === "all" || tab === "shipped" ? [...list, ...before.filter(p => p[tab] > 0).map(p => ({ id: null, name: p.name, n: p[tab], rank: p.rank, unclaimed: true }))].sort((a, b) => b.n - a.n) : list;
}
