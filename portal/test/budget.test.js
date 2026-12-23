// What a page or a call may read (test/rows.js counts rows as D1 does), on a
// Board of the real one's size, and that the part the Control Room keeps
// (src/control-room.js, keptBoard) is never older than the tables it is from.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, vote } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { meter, bigBoard } from "./rows.js";
import { startSession } from "../src/auth/session.js";
import { newMachine } from "../src/machines.js";
import { controlRoomData, recordAlarms } from "../src/control-room.js";

const HOUR = 3600000, DAY = 24 * HOUR, KEPT = "control_room_board";
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
beforeEach(wipe);

describe("rows read, on a Board of the real one's size", () => {
  it("each page and call stays under its budget", async () => {
    await bigBoard();
    const c = "zb_s=" + (await startSession(env, 1)).match(/zb_s=([^;]+)/)[1], { token } = await newMachine(env, 1, "Mac"), m = meter(), envOver = { DB: m.DB }, said = [];
    const costs = async (name, budget, f) => {
      m.reset();
      const r = await f();
      if (r instanceof Response) expect(r.status, name).toBe(200);
      said.push(`${name}: ${m.rows()} of ${budget}`);
      expect(m.rows(), `${name}\n${m.top()}`).toBeLessThanOrEqual(budget);
    };
    const page = (path, cookie) => () => call(path, { cookie, envOver });
    const report = () => call("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token }, envOver });
    // The first after a change reads the tables; until the next one, nobody does
    await costs("the Control Room after a change", 3200, page("/board/control-room", c));
    await costs("the Control Room", 200, page("/board/control-room", c));
    await costs("a report whose answer is made again", 300, report);
    await costs("a report", 30, report);
    await costs("the timer's alarms", 250, () => recordAlarms({ ...env, DB: m.DB }));
    await costs("the stamp", 60, page("/board/control-room/stamp", c));
    await costs("the list, for a visitor", 3700, page("/board"));
    await costs("an item, for a visitor", 100, page("/board/50"));
    // The next visitor's, kept: the two rows that say if anything changed
    const kept = path => () => call(path, { envOver: { ...envOver, PAGE_CACHE_SECONDS: "300" } });
    for (const path of ["/board", "/board/50"]) {
      await call(path, { envOver: { PAGE_CACHE_SECONDS: "300" } });
      await costs(`${path}, for a visitor, kept`, 2, kept(path));
      expect(m.top()).toMatch(/^2 in 1: SELECT \(SELECT n FROM changes[^\n]*$|^1 in 1: SELECT \(SELECT n FROM changes[^\n]*$/);
    }
    await costs("an item, for a maintainer", 350, page("/board/50", c));
    await costs("a version, for a visitor", 1200, page("/board/v/1.1.3"));
  });
});

describe("the part of the line that is kept", () => {
  const T = Date.now();
  // The line as the kept part gives it, and as the tables do
  const both = async (t = T) => {
    const kept = await controlRoomData(env, null, t);
    await run("DELETE FROM settings WHERE key = ?", KEPT);
    return [kept, await controlRoomData(env, null, t)];
  };
  // Whether the tables were read: only readBoard counts ZyperBot's batch
  const reads = async f => { const m = meter(); await f({ ...env, DB: m.DB }); return m.top(50).includes("FROM bot_sent"); };
  it("is read once, until any table it is from is written", async () => {
    const [, p] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted", title: "One" }), fresh = await request({ title: "New one" });
    await controlRoomData(env, null, T);
    expect(await reads(e => controlRoomData(e, null, T))).toBe(false);
    expect(await reads(e => controlRoomData(e, { id: p }, T))).toBe(false);
    for (const [what, sql, ...b] of [["a title", "UPDATE requests SET title = 'Two' WHERE id = ?", id], ["Needs design, which moves no time", "UPDATE requests SET needs_design = 1 WHERE id = ?", id], ["Urgent", "UPDATE requests SET urgent = 1 WHERE id = ?", id],
      ["a vote", "INSERT INTO votes (request_id, person_id) VALUES (?, ?)", id, p], ["a vote taken back", "DELETE FROM votes WHERE request_id = ?", id], ["a vote that waits for its person", "INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'discord', '1', 1)", id],
      ["a person whose vote stops counting", "UPDATE people SET blocked = 1 WHERE id = ?", p], ["and counts again", "UPDATE people SET blocked = 0 WHERE id = ?", p], ["an event", "INSERT INTO events (request_id, text, created_at) VALUES (?, 'x', 1)", id],
      ["a pull request", "INSERT INTO prs (number, request_id, rel, state) VALUES (5, ?, 'fixes', 'open')", id], ["its merge", "UPDATE prs SET state = 'merged' WHERE number = 5"], ["a claim", "INSERT INTO claims (request_id, last_activity, created_at) VALUES (?, 1, 1)", id],
      ["who is on it", "INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)", id, p], ["work on it", "UPDATE claims SET last_activity = 2 WHERE request_id = ?", id], ["a draft on a new post", "INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at) VALUES (?, 'x', 'accept', '{}', 's', ?, 1)", p, fresh],
      ["the draft dropped", "UPDATE mcp_drafts SET status = 'dropped' WHERE request_id = ?", fresh], ["ZyperBot's read", "INSERT INTO bot_reviews (request_id, action, created_at) VALUES (?, 'flag', ?)", fresh, T - 1], ["taken back", "UPDATE bot_reviews SET undone_at = 1 WHERE request_id = ?", fresh],
      ["a read that failed", "INSERT INTO bot_tries (request_id, error, created_at) VALUES (?, 'x', ?)", fresh, T - 1], ["a role", "UPDATE role_cache SET role = 'dev'"], ["an item gone from view", "UPDATE requests SET status = 'hidden' WHERE id = ?", id]]) {
      await run(sql, ...b);
      expect(await reads(e => controlRoomData(e, null, T)), what).toBe(true);
      expect(await reads(e => controlRoomData(e, null, T)), what).toBe(false);
      const [kept, now] = await both();
      expect(kept, what).toEqual(now);
      await controlRoomData(env, null, T);
    }
    // A role asked again with the same answer is no change
    await run("UPDATE role_cache SET checked_at = 5");
    expect(await reads(e => controlRoomData(e, null, T))).toBe(false);
  });
  it("holds no time of its own: what a day counts, and where a new post is, are of the moment it is shown", async () => {
    await request({ title: "Waits", kind: "bug" });
    const id = await request({ status: "accepted" });
    await run("INSERT INTO bot_reviews (request_id, action, created_at) VALUES (?, 'accept', ?)", id, T - 1000);
    const first = await controlRoomData(env, null, T);
    for (const h of [1, 7, 23, 25, 49, 8 * 24]) {
      expect(await reads(e => controlRoomData(e, null, T + h * HOUR)), h).toBe(false);
      const [kept, now] = await both(T + h * HOUR);
      expect(kept, `${h} hours later`).toEqual(now);
      await controlRoomData(env, null, T);
    }
    const later = await controlRoomData(env, null, T + 2 * DAY);
    expect(first.by.reports.f).toMatchObject({ bugs: 1, ideas: 1 });
    expect(later.by.reports).toMatchObject({ n: 0, f: { bugs: 0, ideas: 0 } });
    expect([first.by.triage.f.day, later.by.triage.f.day]).toEqual([1, 0]);
    expect(later.now).toBe(T + 2 * DAY);
  });
  it("has nothing of the one who looked, and nobody else is given any of it", async () => {
    const [c, p] = await signedIn("tarik", { github: "tarikbc", maint: true }), [other, q] = await signedIn("ana", { github: "ana", maint: true }), [dev] = await signedIn("dev", { github: "dev" });
    const id = await request({ status: "accepted", title: "Marked one" });
    await run("UPDATE requests SET urgent = 1 WHERE id = ?", id);
    await run("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, created_at) VALUES (?, 'x', 'comment', '{}', 'secret words', 1)", p);
    const drafts = async cookie => (await (await call("/board/control-room?open=triage", { cookie })).text()).match(/<b>(\d+)<\/b><span>Drafts from your sessions/)[1];
    expect([await drafts(c), await drafts(other), await drafts(c)]).toEqual(["1", "0", "1"]);
    const value = (await env.DB.prepare("SELECT value FROM settings WHERE key = ?").bind(KEPT).first()).value;
    expect(value).toContain('"urgent":true');
    expect(value).not.toMatch(/secret words|tarikbc|viewer/);
    // With the value there, those who may not see the page still get none of it
    for (const cookie of [undefined, dev]) for (const path of ["/board/control-room", "/board/control-room/stamp", "/board", `/board/${id}`, "/board/me"]) {
      const m = meter(), t = await (await call(path, { cookie, envOver: { DB: m.DB } })).text();
      expect(m.top(99), path).not.toContain("FROM changes");
      expect(t, path).not.toMatch(/urgent/i);
    }
    const tok = await toolToken(dev), s = await session(tok);
    expect((await tool(tok, s.id, "control_room")).error).toBeTruthy();
    expect(q).not.toBe(p);
  });
  it("a value of another form, or broken, is read again", async () => {
    await request({ status: "accepted", title: "One" });
    const want = await controlRoomData(env, null, T), n = (await env.DB.prepare("SELECT n FROM changes").first()).n;
    for (const v of ["{", JSON.stringify({ form: 0, n, board: {} }), JSON.stringify({ form: 1, n: n - 1, board: { items: [] } })]) {
      await run("UPDATE settings SET value = ? WHERE key = ?", v, KEPT);
      expect(await controlRoomData(env, null, T), v).toEqual(want);
    }
  });
  it("a write that comes while the tables are read is seen by the next reader", async () => {
    await request({ status: "accepted", title: "One" });
    const slow = { ...env, DB: { ...meter().DB, prepare: sql => { const st = env.DB.prepare(sql); if (!sql.includes("FROM bot_sent")) return st; return { first: async () => { const r = await st.first(); await request({ status: "accepted", title: "Late" }); return r; } }; } } };
    await controlRoomData(slow, null, T);
    expect((await controlRoomData(env, null, T)).by.backlog.n).toBe(2);
  });
});
