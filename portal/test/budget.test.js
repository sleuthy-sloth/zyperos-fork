// What a page or a call may read (test/rows.js counts rows as D1 does), on a
// Board of the real one's size, and that the part the Control Room keeps
// (src/control-room.js, keptBoard) is never older than the tables it is from.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, vote } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { meter, bigBoard } from "./rows.js";
import worker from "../src/index.js";
import { countSeasoned } from "../src/trust.js";
import { checkKept } from "../src/kept.js";
import { guard, writeReads, newIsolate } from "../src/reads.js";
import { startSession } from "../src/auth/session.js";
import { newMachine } from "../src/machines.js";
import { forgetWords } from "../src/words.js";
import { controlRoomData, recordAlarms } from "../src/control-room.js";

const HOUR = 3600000, DAY = 24 * HOUR, KEPT = "control_room_board";
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

describe("rows read, on a Board of the real one's size", () => {
  it("each page and call stays under its budget", async () => {
    await bigBoard();
    const c = "zb_s=" + (await startSession(env, 1)).match(/zb_s=([^;]+)/)[1], { token } = await newMachine(env, 1, "Mac"), m = meter(), envOver = { DB: m.DB }, said = [], tok = await toolToken(c), s = await session(tok);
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
    await costs("the Control Room after a change", 1400, page("/board/control-room", c));
    await costs("the Control Room", 150, page("/board/control-room", c));
    await costs("a report whose answer is made again", 300, report);
    await costs("a report", 30, report);
    // A machine's report between two reads moves no table: the page is made from the kept part
    await costs("the Control Room, after a report", 155, page("/board/control-room", c));
    expect(m.top(99)).not.toContain("FROM claim_people");
    await costs("the timer's alarms", 200, () => recordAlarms({ ...env, DB: m.DB }));
    await costs("the stamp", 25, page("/board/control-room/stamp", c));
    await page("/board/pack")();
    await costs("the list, for a visitor", 550, page("/board"));
    await costs("a search of the list for words", 550, page("/board?q=words"));
    const words = m.rows();
    await costs("a search for a number", words + 5, page("/board?q=%2350"));
    await costs("an item, for a visitor", 50, page("/board/50"));
    // The next visitor's, kept: the two rows that say if anything changed
    const kept = path => () => call(path, { envOver: { ...envOver, PAGE_CACHE_SECONDS: "300" } });
    for (const path of ["/board", "/board/50"]) {
      await call(path, { envOver: { PAGE_CACHE_SECONDS: "300" } });
      await costs(`${path}, for a visitor, kept`, 2, kept(path));
      expect(m.top()).toMatch(/^2 in 1: SELECT \(SELECT n FROM changes[^\n]*$|^1 in 1: SELECT \(SELECT n FROM changes[^\n]*$/);
    }
    await costs("an item, for a maintainer", 200, page("/board/50", c));
    // 14 new posts that ZyperBot has not read: no search for each (one is 627 rows, the 14 were 8,778)
    const fresh = (await env.DB.prepare("SELECT COUNT(*) AS n FROM requests r WHERE r.status = 'new' AND r.id NOT IN (SELECT request_id FROM bot_reviews)").first()).n;
    expect(fresh).toBe(14);
    await costs("To review, with 14 new posts", 850, page("/board/inbox", c));
    expect(m.top(99)).not.toContain("SELECT r.id, r.title, r.body");
    // The pack's ranking is kept until a bone, a name or a credit changes (src/ranking.js)
    await run("UPDATE bones SET amount = amount + 1 WHERE id = 1");
    await costs("the pack, after a change of its ranking", 330, page("/board/pack"));
    await costs("the pack", 15, page("/board/pack"));
    await costs("the pack of all time", 15, page("/board/pack?tab=all"));
    await costs("the page to merge one of them", 480, page("/board/inbox/230/merge", c));
    // A search for similar items, as a title is typed: every item's words once, then those of the changed ones
    await forgetWords();
    await costs("the first search for similar items in a data centre", 380, page("/board/api/similar?q=words+about+it"));
    await costs("a search for similar items", 10, page("/board/api/similar?q=words+about+it"));
    await run("UPDATE requests SET title = 'Another' WHERE id = 7");
    await costs("a search for similar items, after a change", 12, page("/board/api/similar?q=words+about+it"));
    // What happened on this person's items: 239 of them are theirs. The first call looks back a week
    await costs("the tool's activity, a week back", 850, async () => tool(tok, s.id, "activity", {}, { envOver }));
    await costs("the tool's activity", 60, async () => tool(tok, s.id, "activity", {}, { envOver }));
    await costs("the tool's inbox", 200, async () => tool(tok, s.id, "inbox", {}, { envOver }));
    await costs("a version, for a visitor", 250, page("/board/v/1.1.3"));
    await costs("the README's picture", 25, page("/board/readme.png"));
  });
});

describe("a day of the Board", () => {
  // The free plan reads 5 million rows a UTC day, and past that every read
  // fails until the next one. A busy hour, as measured on the live Board on 23
  // December 2026, 24 times: the tables change more than once a minute then,
  // so each look at the line reads them again, and no visitor's page is found
  // kept.
  //
  // The Control Room page is counted for the hours that somebody looks at it:
  // in a tab that is hidden it asks for nothing (ZB.watcher in
  // public/board/board.js; test/live.test.js holds it to that). VISIBLE says
  // how many hours a day that is, for all its viewers together. In such an hour
  // the page asks for the stamp each 15 seconds, and reads itself again each
  // minute, which is the most it does.
  //
  // 1.63 million. 1.51 is what was measured; the rest are the count of the day's
  // reads and the guesses at the end
  const VISIBLE = 10, LIMIT = 1650000;
  it("24 busy hours are well under the free plan's rows", async () => {
    await bigBoard();
    const c = "zb_s=" + (await startSession(env, 1)).match(/zb_s=([^;]+)/)[1], { token } = await newMachine(env, 1, "Mac"), m = meter(), envOver = { DB: m.DB };
    const c2 = "zb_s=" + (await startSession(env, 2)).match(/zb_s=([^;]+)/)[1], tok = await toolToken(c), s = await session(tok), move = () => run("UPDATE changes SET n = n + 1 WHERE id = 1");
    const rows = async f => { m.reset(); const r = await f(); if (r instanceof Response) expect(r.status).toBe(200); return m.rows(); };
    const page = (path, cookie) => () => call(path, { cookie, envOver }), report = () => call("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token }, envOver });
    const mcp = (name, args = {}) => () => tool(tok, s.id, name, args, { envOver });
    // [what, how many times a day, rows each]
    const said = [], hour = async (what, n, f, hours = 24) => said.push([what, n * hours, await rows(f)]);
    const t0 = Date.now(), clock = vi.spyOn(Date, "now");
    // The timer's first run of all counts every vote, and that was long ago
    await countSeasoned(env.DB);
    // The Board's timer each 15 minutes: all it asks of the database, with
    // every service on, the new posts with ZyperBot and nobody's email due
    await run("INSERT INTO bot_sent (request_id, at) SELECT id, ? FROM requests WHERE status = 'new'", t0);
    vi.spyOn(globalThis, "fetch").mockRejectedValue(new Error("no network"));
    const tick = () => worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 23, 12, 15) }, { ...env, ORIGIN: "https://zyperos.com", ...envOver, AI: { run: async () => ({}) }, ANTHROPIC_API_KEY: "k", SEND_EMAIL: "on", EMAIL: { send: async () => { throw new Error("nobody's is due"); } }, DISCORD_REVIEW_ID: "1", DISCORD_TOKEN: "t" }, { waitUntil() {} });
    // The line, minute by minute, in an hour that somebody looks at it and in
    // one that nobody does: a report each minute, the page each minute, and a
    // change of the tables before each of them. The answer to a report is made
    // again each 5 minutes, from the page's own read of the tables if it made one
    for (const [seen, hours, from] of [["", VISIBLE, 0], [", nobody at the page", 24 - VISIBLE, 60]]) {
      let reports = 0, pages = 0, timer = 0;
      for (let min = from; min < from + 60; min++) {
        clock.mockReturnValue(t0 + min * 60000);
        await move(); reports += await rows(report);
        if (!seen) { await move(); pages += await rows(page("/board/control-room", c)); }
        if (min % 15 === 14) { await move(); timer += await rows(tick); }
      }
      if (!seen) said.push(["the Control Room", 60 * hours, pages / 60]);
      said.push(["a machine's report" + seen, 60 * hours, reports / 60], ["the timer" + seen, 4 * hours, timer / 4]);
    }
    clock.mockRestore();
    await hour("the stamp", 240, page("/board/control-room/stamp", c), VISIBLE);
    await page("/board/pack")();
    await hour("an item", 233, page("/board/50"));
    await hour("the list", 10, page("/board"));
    await hour("the README's picture", 19, page("/board/readme.png"));
    for (const [name, n, args] of [["my_work", 8], ["inbox", 8], ["get_item", 8, { id: 50 }], ["version", 6, { version: "1.1.3" }]]) await hour(`the tool's ${name}`, n, mcp(name, args));
    // GitHub tells of a pull request, the dearest of what it tells: one that fixes an item, again
    const told = async () => {
      const body = JSON.stringify({ action: "synchronize", pull_request: { number: 1060, body: "Fixes zyperos.com/board/190", state: "open", user: { id: 7, login: "someone" } } }), enc = new TextEncoder();
      const k = await crypto.subtle.importKey("raw", enc.encode("s"), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]), sig = [...new Uint8Array(await crypto.subtle.sign("HMAC", k, enc.encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
      return call("/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": "pull_request", "X-GitHub-Delivery": "d1", "X-Hub-Signature-256": "sha256=" + sig }, envOver: { ...envOver, GITHUB_WEBHOOK_SECRET: "s" } });
    };
    await hour("GitHub's webhook", 40, told);
    // The count of the day's reads (src/reads.js), in two isolates that are busy all day: written each 15 seconds and
    // asked each minute, which is the most. A visitor's page asks in its own statement, so it is less
    const g = guard({ DB: m.DB });
    await g.DB.prepare("SELECT COUNT(*) FROM people").first();
    await hour("the day's reads, written", 2 * 240, () => writeReads(g));
    await hour("the day's reads, asked", 2 * 60, () => { newIsolate(); return guard({ DB: m.DB }).DB.prepare("SELECT 1").first(); });
    // How often these come was not measured: they are guesses, on the high side
    await hour("an item, signed in", 20, page("/board/50", c2));
    await hour("a search for a number", 2, page("/board?q=%2350"));
    await hour("To review, with 14 posts", 12, page("/board/inbox", c), 1);
    // On the live Board 20 searches an hour, on 24 December 2026. The items change now and then, and a data centre begins anew
    const search = page("/board/api/similar?q=words+about+it");
    await forgetWords(); await hour("the first search for similar items", 1, search, 4);
    await run("UPDATE requests SET title = title || '.' WHERE id = 7");
    await hour("a search for similar items, after a change", 25, search);
    // The first call of a tool looks back a week, the next ones to the one before
    await hour("the tool's first activity", 1, mcp("activity"), 4);
    await hour("the tool's activity", 4, mcp("activity"));
    await hour("the pack", 10, page("/board/pack"));
    await run("UPDATE bones SET amount = amount + 1 WHERE id = 1");
    await hour("the list, after a change of the pack's ranking", 2, page("/board"));
    await hour("the page to merge a post", 12, page("/board/inbox/230/merge", c), 1);
    const logged = () => { const fd = new FormData(); fd.append("body", "It stops here"); fd.append("pics", new File(["boot\n"], "boot.txt")); return call("/board/50/comment", { method: "POST", cookie: c2, body: fd, envOver }).then(r => expect(r.status).toBe(303)); };
    await hour("a comment with a log", 1, logged);
    // Once a day: the numbers kept on some of the items, held against their tables
    const once = await rows(() => checkKept(m.DB));
    said.push(["the kept numbers", 1, once]);
    const day = Math.round(said.reduce((a, [, n, one]) => a + n * one, 0)), table = said.map(([what, n, one]) => `${what}: ${Math.round(one)} rows, ${n} a day, ${Math.round(n * one)}`).join("\n");
    expect(day, `${day} rows a day\n${table}`).toBeLessThanOrEqual(LIMIT);
  }, 30000);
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
