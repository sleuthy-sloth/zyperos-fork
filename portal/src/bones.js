// Bones: what people earn for help a maintainer, a release or their logs
// confirmed. One row a deed (people, kind, ref), so nothing pays twice.
// held: waits (a young account, a test report's logs); ok: counts;
// revoked: taken back. season: the final release it counted toward, set
// when that release comes out (NULL: this season).
import { now } from "./db.js";
import { queueShout, syncRole, releaseThanks, safe } from "./discord.js";
import { tk } from "./i18n.js";

export const RANKS = [
  { name: tk("Pup"), at: 0 },
  { name: tk("Barker"), at: 50 },
  { name: tk("Fetcher"), at: 200, needs: tk("one confirmed deed") },
  { name: tk("Tracker"), at: 600, needs: tk("a bug fixed in a release, or a test report with logs") },
  { name: tk("Guard Dog"), at: 1500, needs: tk("two kinds of help: bugs, ideas, tests or code") },
  { name: tk("Pack Leader"), at: 4000, needs: tk("three kinds of help, in two seasons") },
];
const GATES = [
  () => true, () => true,
  f => f.deeds >= 1,
  f => f.fixed || f.logs,
  f => f.kinds >= 2 && (f.fixed || f.logs),
  f => f.kinds >= 3 && f.seasons >= 2 && (f.fixed || f.logs),
];
export function rankOf(all, f) {
  let i = 0;
  while (i + 1 < RANKS.length && all >= RANKS[i + 1].at && GATES[i + 1](f)) i++;
  return i;
}

export const TOYS = {
  ball: { name: tk("Tennis Ball"), why: tk("Your first bug, accepted") },
  // Named in the idea's own shout-out, not one of its own
  frisbee: { name: tk("Frisbee"), why: tk("An idea of yours shipped") },
  rope: { name: tk("Rope"), why: tk("Tested 3 rcs in a row") },
  stick: { name: tk("Stick"), why: tk("Tested 5 handhelds") },
  tag: { name: tk("Collar Tag"), why: tk("Your first PR merged"), big: true },
  gold: { name: tk("Gold Ball"), why: tk("Top 3 of a season"), big: true },
  // Hidden: shows only for the people who have it
  founding: { name: tk("Founding Pack"), why: tk("Helped before the Board"), hidden: true },
  duck: { name: tk("Squeaky Duck"), why: tk("Found a crash"), secret: true, big: true },
};

// The most of each kind one person earns in a day
const CAP = { answer: 120, verify: 25, bug_ok: 50, idea_ok: 50, merged_second: 25, logs_helped: 50 };
export const KIND_OF = { bug_ok: "bug", bug_fixed: "bug", idea_ok: "idea", idea_shipped: "idea", answer: "test", verify: "test", pr_merged: "code", pr_released: "code" };

const OK = "status = 'ok'";
// A test report that proves its logs, by the archive or by a maintainer's look
export const LOGS_PROVED = "sent_at IS NOT NULL AND ((logs_ok = 1 AND checked != 2) OR checked = 1)";
export async function totals(db, personId) {
  const r = await db.prepare(`SELECT COALESCE(SUM(CASE WHEN status = 'ok' THEN amount END), 0) AS all_,
      COALESCE(SUM(CASE WHEN status = 'ok' AND season IS NULL THEN amount END), 0) AS season,
      COALESCE(SUM(CASE WHEN status = 'held' THEN amount END), 0) AS held FROM bones WHERE person_id = ?`).bind(personId).first();
  return { all: r.all_, season: r.season, held: r.held };
}
export async function facts(db, personId) {
  const rows = (await db.prepare(`SELECT kind, COALESCE(season, 'now') AS s FROM bones WHERE person_id = ? AND ${OK}`).bind(personId).all()).results;
  const logs = await db.prepare(`SELECT 1 FROM reports WHERE person_id = ? AND ${LOGS_PROVED}`).bind(personId).first();
  return {
    deeds: rows.length,
    kinds: new Set(rows.map(r => KIND_OF[r.kind]).filter(Boolean)).size,
    fixed: rows.some(r => r.kind === "bug_fixed"),
    logs: !!logs,
    seasons: new Set(rows.map(r => r.s)).size,
  };
}
export async function rankFor(db, personId) {
  return rankOf((await totals(db, personId)).all, await facts(db, personId));
}

// A new rank: the Discord role follows, and rank 4 and up is a shout-out
export async function checkRank(env, ctx, personId) {
  const p = await env.DB.prepare("SELECT rank_role FROM people WHERE id = ?").bind(personId).first();
  const i = await rankFor(env.DB, personId), name = RANKS[i].name;
  if (!p || p.rank_role === name) return;
  const before = RANKS.findIndex(r => r.name === p.rank_role);
  await env.DB.prepare("UPDATE people SET rank_role = ? WHERE id = ?").bind(name, personId).run();
  await syncRole(env, ctx, personId);
  if (i >= 3 && i > before) await queueShout(env, ctx, personId, "rank", name, `is a **${name}** now!`);
}

export async function award(env, personId, kind, ref, amount, { held = false, ctx = null } = {}) {
  const db = env.DB;
  const p = await db.prepare("SELECT blocked, deleted_at, seasoned_at FROM people WHERE id = ?").bind(personId).first();
  if (!p || p.blocked || p.deleted_at) return false;
  const young = p.seasoned_at === null || p.seasoned_at > now();
  const status = held || young ? "held" : "ok";
  // The day's cap in the same statement, so two requests at once cannot pass it
  const cap = CAP[kind] || 1e9;
  const r = await db.prepare(`INSERT OR IGNORE INTO bones (person_id, amount, kind, ref, status, reason, created_at)
      SELECT ?1, MIN(?2, ?3 - s), ?4, ?5, ?6, ?7, ?8 FROM (SELECT COALESCE(SUM(amount), 0) AS s FROM bones
        WHERE person_id = ?1 AND kind = ?4 AND created_at >= ?9 AND status != 'revoked') WHERE ?3 - s > 0`)
    .bind(personId, amount, cap, kind, ref, status, held ? "proof" : young ? "young" : null, now(), now() - 86400000).run();
  if (r.meta.changes && status === "ok") await checkRank(env, ctx, personId);
  return !!r.meta.changes;
}

// Proof came (logs, a check, a release): held rows of that deed count now,
// unless the account is still young (those wait for confirmHeld)
export async function release(env, ctx, kind, refLike) {
  const rows = (await env.DB.prepare(`UPDATE bones SET status = 'ok', reason = NULL WHERE kind = ? AND ref LIKE ? AND status = 'held' AND reason = 'proof'
      AND person_id IN (SELECT id FROM people WHERE blocked = 0 AND seasoned_at IS NOT NULL AND seasoned_at <= ?) RETURNING person_id`).bind(kind, refLike, now()).all()).results;
  await env.DB.prepare("UPDATE bones SET reason = 'young' WHERE kind = ? AND ref LIKE ? AND status = 'held' AND reason = 'proof'").bind(kind, refLike).run();
  for (const id of new Set(rows.map(r => r.person_id))) await checkRank(env, ctx, id);
}

// Daily: a young account's bones count once it is seasoned
export async function confirmHeld(env, ctx) {
  const rows = (await env.DB.prepare(`UPDATE bones SET status = 'ok', reason = NULL WHERE status = 'held' AND reason = 'young'
      AND person_id IN (SELECT id FROM people WHERE blocked = 0 AND seasoned_at IS NOT NULL AND seasoned_at <= ?) RETURNING person_id`).bind(now()).all()).results;
  for (const id of new Set(rows.map(r => r.person_id))) await checkRank(env, ctx, id);
}

export async function revokeAll(env, ctx, personId, reason) {
  await env.DB.prepare("UPDATE bones SET status = 'revoked', reason = ? WHERE person_id = ? AND status != 'revoked'").bind(reason, personId).run();
  await env.DB.prepare("UPDATE people SET rank_role = NULL WHERE id = ?").bind(personId).run();
  await syncRole(env, ctx, personId);
}
export async function takeBack(env, boneId, reason, ctx = null) {
  const r = await env.DB.prepare("UPDATE bones SET status = 'revoked', reason = ? WHERE id = ? AND status != 'revoked' RETURNING person_id").bind(reason, boneId).first();
  if (r) await checkRank(env, ctx, r.person_id);
  return !!r;
}

export async function giveToy(env, ctx, personId, toy, ref = null) {
  const p = await env.DB.prepare("SELECT blocked FROM people WHERE id = ?").bind(personId).first();
  if (!p || p.blocked) return false;
  const r = await env.DB.prepare("INSERT OR IGNORE INTO toys (person_id, toy, ref, at) VALUES (?, ?, ?, ?)").bind(personId, toy, ref, now()).run();
  if (!r.meta.changes) return false;
  const t = TOYS[toy];
  // The Gold Ball is named in the release's thank-you post instead
  if (t && t.big && toy !== "gold") await queueShout(env, ctx, personId, "toy", toy, t.secret ? `found a secret toy: **the ${t.name}**!` : `got the **${t.name}**: ${t.why.toLowerCase()}!`);
  return true;
}

// A final release ends the season: its ok bones carry the version, the top 3
// get the Gold Ball, and everyone with an ok deed is thanked
export async function closeSeason(env, ctx, version) {
  const db = env.DB;
  const thanks = (await db.prepare(`SELECT b.person_id AS id, p.name, SUM(b.amount) AS n FROM bones b JOIN people p ON p.id = b.person_id
    WHERE b.season IS NULL AND b.status = 'ok' AND p.blocked = 0 AND p.deleted_at IS NULL GROUP BY b.person_id ORDER BY n DESC, MIN(b.created_at)`).all()).results;
  await db.prepare("UPDATE bones SET season = ? WHERE season IS NULL AND status = 'ok'").bind(version).run();
  for (const t of thanks.slice(0, 3)) await giveToy(env, ctx, t.id, "gold", version);
  return thanks;
}

// GitHub: a Fixes PR merged (its author's), and a request shipped in a release
// Maintainers merge for a living: their own PRs earn no bones
const isMaint = (db, personId) => db.prepare(`SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id
  WHERE i.person_id = ? AND i.provider = 'github' AND rc.role = 'maint'`).bind(personId).first();
export async function onPrMerged(env, ctx, personId, n) {
  if (await isMaint(env.DB, personId)) return;
  if (await award(env, personId, "pr_merged", `pr:${n}`, 30, { ctx })) await giveToy(env, ctx, personId, "tag", `pr:${n}`);
}
export async function onShipped(env, ctx, requestId, version) {
  const db = env.DB;
  const r = await db.prepare("SELECT id, kind, title, person_id FROM requests WHERE id = ?").bind(requestId).first();
  if (!r) return;
  if (r.person_id) {
    if (r.kind === "bug") await award(env, r.person_id, "bug_fixed", `req:${r.id}`, 20, { ctx });
    else if (await award(env, r.person_id, "idea_shipped", `req:${r.id}`, 40, { ctx })) {
      await giveToy(env, ctx, r.person_id, "frisbee", `req:${r.id}`);
      await queueShout(env, ctx, r.person_id, "shipped", `req:${r.id}`, `'s idea **${safe(r.title)}** shipped${version ? ` in ${version}` : ""}! 40 bones and the Frisbee.`);
    }
  }
  // "Works" and "Still broken" on it are confirmed by the release
  await release(env, ctx, "verify", `req:${r.id}`);
  // The authors of its Fixes PRs
  const prs = (await db.prepare("SELECT number FROM prs WHERE request_id = ? AND rel = 'fixes' AND state = 'merged'").bind(requestId).all()).results;
  for (const p of prs) {
    const a = await db.prepare("SELECT person_id FROM bones WHERE kind = 'pr_merged' AND ref = ? AND status != 'revoked'").bind(`pr:${p.number}`).first();
    if (a && !(await isMaint(db, a.person_id))) await award(env, a.person_id, "pr_released", `pr:${p.number}`, 30, { ctx });
  }
}
// A final release: the season ends; its thanks list is kept for About and the notes
export async function endSeason(env, ctx, version) {
  // Once a version: a release published again does not end a second season
  if (await env.DB.prepare("SELECT 1 FROM settings WHERE key = ?").bind(`thanks:${version}`).first()) return [];
  const thanks = await closeSeason(env, ctx, version);
  await env.DB.prepare("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value")
    .bind(`thanks:${version}`, JSON.stringify(thanks.map(t => t.name))).run();
  await releaseThanks(env, ctx, version, thanks);
  return thanks;
}
