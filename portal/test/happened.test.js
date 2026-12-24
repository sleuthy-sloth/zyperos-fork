// What happened on a person's items (src/mcp/happened.js): the same as the one
// statement of before, which read all that ever happened, for a few rows.
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe } from "./helpers.js";
import { meter, bigBoard } from "./rows.js";
import { happened } from "../src/mcp/happened.js";

const HOUR = 3600000, DAY = 24 * HOUR, T = Date.UTC(2026, 11, 23, 12);
const MINE = `SELECT request_id FROM claim_people WHERE person_id = ?1 UNION SELECT request_id FROM interest WHERE person_id = ?1
  UNION SELECT request_id FROM follows WHERE person_id = ?1 UNION SELECT id FROM requests WHERE person_id = ?1`;
const ALL = `SELECT 'c' || c.id AS sid, c.request_id AS rid, c.created_at AS at, 'comment' AS kind, pe.name AS who, c.body AS text FROM comments c JOIN people pe ON pe.id = c.person_id
    WHERE c.request_id IN (${MINE}) AND c.person_id != ?1 AND c.hidden = 0 AND pe.blocked = 0
  UNION ALL SELECT 'm' || m.key, m.request_id, m.created_at, CASE m.kind WHEN 'log' THEN 'logs' ELSE 'picture' END, pe.name, CASE m.kind WHEN 'log' THEN 'Added logs' ELSE 'Added a picture or video' END
    FROM media m JOIN people pe ON pe.id = m.person_id WHERE m.request_id IN (${MINE}) AND m.person_id != ?1 AND (m.comment_id IS NULL OR m.kind = 'log') AND pe.blocked = 0
  UNION ALL SELECT 'e' || e.id, e.request_id, e.created_at, 'step', NULL, e.text FROM events e WHERE e.request_id IN (${MINE}) AND (e.person_id IS NULL OR e.person_id != ?1)
  UNION ALL SELECT 'i' || i.request_id || '.' || i.person_id, i.request_id, i.created_at, 'interested', pe.name, 'Marked Interested' FROM interest i JOIN people pe ON pe.id = i.person_id
    WHERE i.request_id IN (${MINE}) AND i.person_id != ?1 AND pe.blocked = 0`;
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const newest = (p, since) => all(`SELECT * FROM (${ALL}) WHERE at > ?2 ORDER BY at DESC LIMIT 400`, p, since);
const page = (p, cur, until, max) => all(`SELECT a.*, r.title FROM (${ALL}) a JOIN requests r ON r.id = a.rid WHERE r.status NOT IN ('hidden', 'draft') AND (a.at > ?2 OR (a.at = ?2 AND a.sid > ?3)) AND a.at <= ?4 ORDER BY a.at, a.sid LIMIT ?5`, p, cur.t, cur.s, until, max);
beforeEach(wipe);

describe("what happened on a person's items", () => {
  // 40 items and 6 people, each of the four ways an item is somebody's, and
  // hundreds of things on them over 20 days, some in one moment
  async function board() {
    const list = [], add = (sql, ...b) => list.push(env.DB.prepare(sql).bind(...b)), pick = (n, m) => (n * 7919 + (n >> 3) * 31) % m;
    for (let i = 1; i <= 6; i++) add("INSERT INTO people (id, name, created_at, seasoned_at, blocked) VALUES (?, ?, 1, 1, ?)", i, "person " + i, i === 5 ? 1 : 0);
    for (let i = 1; i <= 40; i++) add("INSERT INTO requests (id, kind, title, body, status, person_id, created_at, updated_at) VALUES (?, 'idea', ?, '', ?, ?, 1, 1)", i, "Item " + i, ["accepted", "progress", "hidden", "new", "draft", "released"][i % 6], 1 + (i % 6));
    for (let i = 1; i <= 40; i++) { if (i % 4 === 0) add("INSERT INTO follows (request_id, person_id) VALUES (?, 1)", i); if (i % 7 === 0) add("INSERT INTO claim_people (request_id, person_id) VALUES (?, 1)", i); if (i % 3) add("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, ?)", i, 1 + pick(i, 6), T - pick(i, 480) * HOUR); }
    // In the last 6 hours, before them, and in the same millisecond as others
    const when = i => T - (i % 5 === 0 ? pick(i, 20) * 20 * 60000 : pick(i, 480) * HOUR);
    for (let i = 1; i <= 700; i++) add("INSERT INTO events (request_id, text, person_id, created_at) VALUES (?, ?, ?, ?)", 1 + pick(i, 40), "Step " + i, i % 3 ? 1 + (i % 6) : null, when(i));
    for (let i = 1; i <= 200; i++) add("INSERT INTO comments (request_id, person_id, body, hidden, created_at) VALUES (?, ?, ?, ?, ?)", 1 + pick(i + 5, 40), 1 + (i % 6), "Words " + i, i % 11 ? 0 : 1, when(i + 1));
    for (let i = 1; i <= 90; i++) add("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, comment_id, created_at) VALUES (?, ?, ?, 'x', 1, ?, ?, ?, ?)", "k" + i, 1 + pick(i + 9, 40), 1 + (i % 6), i, i % 2 ? "log" : "picture", i % 4 ? null : i, when(i + 2));
    await env.DB.batch(list);
  }
  const SINCE = [T - 60000, T - HOUR, T - 5 * HOUR, T - 6 * HOUR, T - 6 * HOUR - 1, T - DAY, T - 7 * DAY, 0, T + HOUR];
  it("newest first is what it was, for each person and look back", async () => {
    await board(); vi.spyOn(Date, "now").mockReturnValue(T);
    // Of one moment the order was never told, so each moment is compared as a set
    const told = rows => rows.map(r => `${r.at} ${r.sid} ${r.rid} ${r.kind} ${r.who} ${r.text}`).sort();
    let seen = 0, cut = 0;
    for (let p = 1; p <= 6; p++) for (const since of SINCE) {
      const want = await newest(p, since), got = await happened(env.DB, p, { from: since, max: 400 }), what = `person ${p}, since ${since}`;
      expect(got.map(r => r.at), what).toEqual(want.map(r => r.at));
      // At the cut any of the last moment's could be the one
      const last = want.length === 400 ? want.at(-1).at : -1;
      expect(told(got.filter(r => r.at !== last)), what).toEqual(told(want.filter(r => r.at !== last)));
      seen += want.length; cut += last >= 0 ? 1 : 0;
    }
    expect(seen).toBeGreaterThan(1000);
  }, 30000);
  it("by the cursor's pages it is the same, to the last one, with none twice and none missed", async () => {
    await board(); vi.spyOn(Date, "now").mockReturnValue(T);
    for (let p = 1; p <= 6; p++) for (const since of SINCE) for (const max of [1, 7, 51]) {
      let cur = { t: since, s: "" }, n = 0;
      const whole = [];
      for (;;) {
        const want = await page(p, cur, T - 1000, max), got = await happened(env.DB, p, { cursor: cur, until: T - 1000, max });
        expect(got, `person ${p}, ${JSON.stringify(cur)}, ${max}`).toEqual(want);
        whole.push(...got.map(r => r.sid));
        if (got.length < max || (max === 1 && ++n > 25)) break;
        cur = { t: got.at(-1).at, s: got.at(-1).sid };
      }
      expect(new Set(whole).size).toBe(whole.length);
    }
  }, 30000);
  it("reads little more than it gives", async () => {
    const t = Date.now(); await bigBoard(t);
    const m = meter(), cost = async f => { m.reset(); await f(); return m.rows(); };
    // The first person follows, works on or posted 239 of the 353 items, the seventh a few
    for (const [p, ms, most] of [[1, 15 * 60000, 15], [1, 5 * HOUR, 40], [1, 7 * DAY, 850], [7, 15 * 60000, 15], [7, 7 * DAY, 180]])
      for (const f of [() => happened(m.DB, p, { from: t - ms, max: 400 }), () => happened(m.DB, p, { cursor: { t: t - ms, s: "" }, until: t, max: 51 })])
        expect(await cost(f), `person ${p}, ${ms}\n${m.top()}`).toBeLessThanOrEqual(most);
    // The one statement of before read more than a thousand, however short the time was
    expect((await env.DB.prepare(`SELECT * FROM (${ALL}) WHERE at > ?2 ORDER BY at DESC LIMIT 400`).bind(1, t - 15 * 60000).all()).meta.rows_read).toBeGreaterThan(1000);
  });
});
