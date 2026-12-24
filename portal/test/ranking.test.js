// The pack's ranking, kept (src/ranking.js): the same people, bones, order and
// ranks as when each page summed every bone, after each thing that can change
// it; and made again only then.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, person, signedIn } from "./helpers.js";
import { meter, bigBoard } from "./rows.js";
import { ranking } from "../src/ranking.js";
import { totals, facts, rankOf, award, release, confirmHeld, takeBack, revokeAll, endSeason } from "../src/bones.js";
import { mergePeople } from "../src/auth/oauth.js";
import { PAST_ALL, PAST_SHIPPED, givePast } from "../src/founding.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const WHERE = { season: "b.season IS NULL", all: "1 = 1", testers: "b.kind IN ('answer', 'verify', 'logs_helped')", shipped: "b.kind IN ('bug_fixed', 'idea_shipped', 'pr_released')" };
// As it was: a sum for the tab, the helpers from before the Board, then three queries for each person's rank
async function before(tab) {
  const list = await all(`SELECT pe.id, pe.name, SUM(b.amount) AS n FROM bones b JOIN people pe ON pe.id = b.person_id
    WHERE ${WHERE[tab]} AND b.status = 'ok' AND pe.blocked = 0 AND pe.deleted_at IS NULL GROUP BY pe.id ORDER BY n DESC, MIN(b.created_at), pe.id`);
  for (const r of list) r.rank = rankOf((await totals(env.DB, r.id)).all, await facts(env.DB, r.id));
  if (tab === "all" || tab === "shipped") {
    const people = new Map(), add = (key, name) => people.get(key) || people.set(key, { name, all: 0, shipped: 0, kinds: new Set(), seasons: new Set(), fixed: false, deeds: 0 }).get(key);
    for (const c of await all("SELECT * FROM past_credits WHERE given_to IS NULL")) { const p = add(c.provider + ":" + c.provider_id, c.name); p.all += PAST_ALL[c.kind]; p.shipped += PAST_SHIPPED[c.kind]; p.kinds.add(c.kind); p.seasons.add(c.release); p.deeds += 2; if (c.kind === "bug") p.fixed = true; }
    for (const f of await all("SELECT * FROM founding WHERE given_to IS NULL")) { const p = add(f.discord_id ? "discord:" + f.discord_id : "name:" + f.name, f.name); for (const v of JSON.parse(f.releases)) { p.all += 20; p.seasons.add(v); p.deeds++; } }
    list.push(...[...people.values()].map(p => ({ id: null, name: p.name, n: p[tab], unclaimed: true, rank: rankOf(p.all, { deeds: p.deeds, kinds: p.kinds.size, fixed: p.fixed, logs: false, seasons: p.seasons.size }) })).filter(p => p.n > 0));
    list.sort((a, b) => b.n - a.n);
  }
  return list;
}
const same = async what => { for (const tab of Object.keys(WHERE)) expect(await ranking(env.DB, tab), `${what}, ${tab}`).toEqual(await before(tab)); };
beforeEach(async () => { await wipe(); await run("DELETE FROM past_credits"); });
afterEach(() => vi.restoreAllMocks());

describe("the pack's ranking", () => {
  const ctx = { waitUntil() {} }, KINDS = ["bug_ok", "bug_fixed", "idea_ok", "idea_shipped", "answer", "verify", "logs_helped", "pr_merged", "pr_released", "merged_second", "founding"];
  // 40 people with 0 to 14 bones each, few amounts and moments, so many are alike
  async function pack() {
    const list = [], add = (sql, ...b) => list.push(env.DB.prepare(sql).bind(...b));
    for (let i = 1; i <= 40; i++) add("INSERT INTO people (id, name, created_at, seasoned_at, blocked, deleted_at, shoutouts) VALUES (?, ?, 1, ?, ?, ?, ?)", i, "person " + i, i % 9 ? 1 : 9e15, i % 11 === 0 ? 1 : 0, i % 13 === 0 ? 5 : null, i % 2);
    for (let i = 1; i <= 40; i++) for (let k = 0; k < (i * 7) % 15; k++) add("INSERT INTO bones (person_id, amount, kind, ref, status, reason, season, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?)", i, [10, 20, 400][(i + k) % 3], KINDS[(i + k * 3) % 11], `r:${k}`, ["ok", "ok", "ok", "held", "revoked"][(i + k) % 5], "x", [null, null, "1.1.1", "1.1.2"][(i * 3 + k) % 4], 1000 + (k % 3));
    add("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)");
    for (let i = 1; i <= 20; i++) add("INSERT INTO reports (id, version, person_id, handheld, created_at, sent_at, logs_ok, checked) VALUES (?, '1.1.3-rc.1', ?, 'R36S', 1, ?, ?, ?)", i, i, i % 4 ? 5 : null, i % 3 ? 1 : 0, i % 3);
    for (let i = 1; i <= 30; i++) add("INSERT INTO past_credits (name, provider, provider_id, release, kind, item, given_to) VALUES (?, 'github', ?, ?, ?, ?, ?)", "helper " + (i % 8), String(i % 8), "1.0." + (i % 4), ["bug", "idea", "code"][i % 3], "Item " + i, i % 8 === 7 ? 3 : null);
    add("INSERT INTO founding (name, discord_id, releases) VALUES ('old one', NULL, '[\"1.0.1\",\"1.0.2\"]')"); add("INSERT INTO founding (name, discord_id, releases) VALUES ('older one', '77', '[\"1.0.1\"]')");
    await env.DB.batch(list);
  }
  it("is what it was, for each tab, and still is after each thing that can change it", async () => {
    await pack(); await same("at first");
    // It says something: every tab has people, some alike, and each rank but the first ones differs
    expect(new Set((await ranking(env.DB, "all")).map(p => p.rank)).size).toBeGreaterThan(3);
    const [, ana] = await signedIn("ana"), [, twin] = await signedIn("ana again"), young = await person("young", { young: true });
    for (const [what, change] of [["a bone", () => award(env, ana, "bug_ok", "req:900", 50)], ["one that waits for its proof", () => award(env, ana, "verify", "req:901", 10, { held: true })], ["its proof", () => release(env, ctx, "verify", "req:901")],
      ["a young account's", () => award(env, young, "idea_ok", "req:902", 10)], ["the account is old enough", async () => { await run("UPDATE people SET seasoned_at = 1 WHERE id = ?", young); await confirmHeld(env, ctx); }],
      ["one taken back", async () => takeBack(env, (await all("SELECT id FROM bones WHERE status = 'ok' AND person_id = 2 LIMIT 1"))[0].id, "Not so")], ["all of a person's", () => revokeAll(env, ctx, 4, "Blocked")],
      ["a person blocked", () => run("UPDATE people SET blocked = 1 WHERE id = 6")], ["and back", () => run("UPDATE people SET blocked = 0 WHERE id = 6")], ["one gone", () => run("UPDATE people SET deleted_at = 9 WHERE id = 8")], ["another name", () => run("UPDATE people SET name = 'New name' WHERE id = 10")],
      ["shout-outs off, which is no part of it", () => run("UPDATE people SET shoutouts = 0 WHERE id = 12")], ["a report sent, with its logs", () => run("UPDATE reports SET sent_at = 7, logs_ok = 1, checked = 0 WHERE person_id = 16")], ["a report turned down", () => run("UPDATE reports SET checked = 2 WHERE person_id = 1")], ["one a maintainer counted", () => run("UPDATE reports SET checked = 1 WHERE person_id = 3")], ["a report gone", () => run("DELETE FROM reports WHERE person_id = 5")],
      ["two accounts of one person", async () => { await award(env, twin, "idea_ok", "req:903", 10); await mergePeople(env.DB, ana, twin); }], ["a first sign-in with old credits", () => givePast(env, ctx, ana, "github", "2")], ["a new credit", () => run("INSERT INTO past_credits (name, provider, provider_id, release, kind, item) VALUES ('helper 1', 'github', '1', '1.0.9', 'idea', 'x')")],
      ["thanks with an account known now", () => run("UPDATE founding SET discord_id = '88' WHERE name = 'old one'")], ["thanks given", () => run("UPDATE founding SET given_to = 9 WHERE name = 'older one'")], ["a bone gone by hand", () => run("DELETE FROM bones WHERE person_id = 14")], ["the end of the season", () => endSeason(env, ctx, "1.1.3")], ["the first bone of the next", () => award(env, 20, "bug_ok", "req:904", 10)]]) {
      await change(); await same(what);
    }
  }, 30000);
  it("is made once, until something it is made from changed: then once more", async () => {
    await bigBoard();
    const m = meter(), cost = async f => { m.reset(); await f(); return m.rows(); }, first = await cost(() => ranking(m.DB, "season"));
    expect(first).toBeGreaterThan(200); expect(first).toBeLessThanOrEqual(320);
    for (const tab of Object.keys(WHERE)) expect(await cost(() => ranking(m.DB, tab)), tab).toBe(2);
    // No part of it: a vote, a comment, a person's language or a sent email
    await run("UPDATE people SET lang = 'de', seasoned_at = 2, rank_role = 'Pup' WHERE id = 3"); await run("INSERT INTO votes (request_id, person_id) VALUES (300, 3)"); await run("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (300, 3, 'x', 1)");
    expect(await cost(() => ranking(m.DB, "all"))).toBe(2);
    await run("UPDATE bones SET amount = amount + 1 WHERE id = 5");
    expect(await cost(() => ranking(m.DB, "all"))).toBeGreaterThan(200); expect(await cost(() => ranking(m.DB, "all"))).toBe(2);
  });
  it("a change that comes while it is made is in the next one; a broken value is made again", async () => {
    await pack();
    const p = (await ranking(env.DB, "season"))[0];
    await run("UPDATE bones SET amount = amount + 1 WHERE person_id = ?", p.id);
    const late = { prepare: sql => { const st = env.DB.prepare(sql); return sql.includes("FROM bones WHERE status = 'ok'") && sql.startsWith("SELECT person_id") ? { all: async () => { const r = await st.all(); await run("UPDATE bones SET amount = amount + 1000 WHERE person_id = ?", p.id); return r; } } : st; } };
    await ranking(late, "season"); await same("a late change");
    for (const v of ["{", JSON.stringify({ form: 0, n: 1, ranking: {} })]) { await run("UPDATE settings SET value = ? WHERE key = 'pack_ranking'", v); await same(v); }
  });
  it("is given also when it cannot be kept", async () => {
    await pack();
    vi.spyOn(console, "error").mockImplementation(() => {});
    const readOnly = { prepare: sql => (/^\s*INSERT/.test(sql) ? { bind: () => ({ run: async () => { throw new Error("no writes today"); } }) } : env.DB.prepare(sql)) };
    expect(await ranking(readOnly, "season")).toEqual(await before("season"));
  });
  it("the pack's page asks the database a few times, not three times for each person", async () => {
    await bigBoard();
    const asked = async path => { let n = 0; const count = st => ({ st, bind: (...b) => count(st.bind(...b)), all: () => { n++; return st.all(); }, run: () => { n++; return st.run(); } }); expect((await call(path, { envOver: { DB: { prepare: q => count(env.DB.prepare(q)), batch: l => { n++; return env.DB.batch(l.map(x => x.st)); } } } })).status).toBe(200); return n; };
    expect(await asked("/board/pack")).toBeLessThanOrEqual(12);
    for (const tab of ["", "?tab=all", "?tab=testers", "?tab=shipped"]) expect(await asked("/board/pack" + tab), tab).toBeLessThanOrEqual(7);
  });
});
