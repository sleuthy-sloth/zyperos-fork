// The day's reads (src/reads.js): every query counted, the count written in few
// statements, and the two steps: careful, where only what a person waits for
// reads, and stop, where nothing does.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker, { ROUTES } from "../src/index.js";
import { READS, newIsolate, guard, saving, writeReads, dayKey, readsNow, dropOldReads, midnight, SAVES, PAUSED } from "../src/reads.js";
import { wipe, call, request, signedIn } from "./helpers.js";
import { toolToken, session, tool, rpc } from "./oauth-helpers.js";
import { tarGz } from "./fixtures.js";
import { newMachine } from "../src/machines.js";
import { TOOLS } from "../src/mcp/tools.js";
import { recordAlarms } from "../src/control-room.js";
import "../public/board/board.js";

const HOUR = 3600000, DAY = 24 * HOUR, NOON = Date.UTC(2026, 11, 23, 12), NUMBERS = { ...READS };
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const sum = async (t = Date.now()) => { const r = await env.DB.prepare("SELECT value FROM settings WHERE key = ?").bind(dayKey(t)).first(); return r ? JSON.parse(r.value) : null; };
const setSum = (n, t = Date.now(), more = {}) => run("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value", dayKey(t), JSON.stringify({ n, h: new Date(t).getUTCHours(), now: 0, last: 0, ...more }));
// A new isolate, and its database: it says each statement that is
// sent, and what each read. rows: what every answer says it read, in place of D1's number
function isolate({ rows, fails } = {}) {
  newIsolate();
  const raw = Symbol("raw"), sent = [];
  const go = async (sql, st) => {
    sent.push(sql);
    const e = fails && fails(sql);
    if (e) throw e;
    const r = await st.all();
    return rows === undefined ? r : { ...r, meta: { ...r.meta, rows_read: rows } };
  };
  const wrap = (st, sql) => ({ [raw]: st, sql, bind: (...b) => wrap(st.bind(...b), sql), all: () => go(sql, st), run: () => go(sql, st) });
  const DB = { prepare: sql => wrap(env.DB.prepare(sql), sql), async batch(l) { sent.push(...l.map(s => s.sql)); return (await env.DB.batch(l.map(s => s[raw]))).map(r => (rows === undefined ? r : { ...r, meta: { ...r.meta, rows_read: rows } })); } };
  return { DB, sent, of: re => sent.filter(q => re.test(q)).length, reset: () => { sent.length = 0; } };
}
const ASKS = /^SELECT value AS rows_read_today/, WRITES = /INSERT INTO settings .*json_object\('n'/s;
const waits = () => { const all = []; return { waitUntil: p => all.push(p), done: () => Promise.all(all), all }; };
let clock;
const at = t => clock.mockReturnValue(t);
beforeEach(async () => { await wipe(); clock = vi.spyOn(Date, "now"); at(NOON); });
afterEach(() => { vi.restoreAllMocks(); vi.useRealTimers(); Object.assign(READS, NUMBERS, { waits: false }); });

describe("the database that counts", () => {
  it("gives callers what D1 gives, for every form they use", async () => {
    await request({ title: "One" }); await request({ title: "Two" });
    const DB = guard(env).DB, sql = "SELECT id, title, NULL AS gone, x'0102' AS bytes FROM requests ORDER BY id";
    expect(await DB.prepare(sql).first()).toEqual(await env.DB.prepare(sql).first());
    expect(await DB.prepare(sql).first("title")).toBe("One");
    expect(await DB.prepare("SELECT 1 WHERE 0").first()).toBe(null);
    expect(await DB.prepare("SELECT 1 WHERE 0").first("x")).toBe(null);
    const said = async db => { try { await db.prepare(sql).first("none"); } catch (e) { return [e.message, e.cause && e.cause.message]; } };
    expect(await said(DB)).toEqual(await said(env.DB));
    expect((await DB.prepare("SELECT title FROM requests WHERE id > ? AND title != ?").bind(0, "One").all()).results).toEqual([{ title: "Two" }]);
    const upd = "UPDATE requests SET body = 'x'";
    // The triggers' own changes are in the number, and a second run changes no words
    await run(upd);
    expect((await DB.prepare(upd).run()).meta.changes).toBe((await env.DB.prepare(upd).run()).meta.changes);
    expect((await DB.batch([DB.prepare("SELECT COUNT(*) AS n FROM requests"), DB.prepare("SELECT title FROM requests WHERE title = ?").bind("Two")])).map(r => r.results)).toEqual([[{ n: 2 }], [{ title: "Two" }]]);
    await expect(DB.prepare("SELECT * FROM no_table").all()).rejects.toThrow(/no such table/);
  });
  it("counts each of them", async () => {
    for (let i = 0; i < 5; i++) await request({ title: "Item " + i });
    const DB = guard(env).DB, sql = "SELECT title FROM requests", counted = async f => { await writeReads({ DB }); const was = ((await sum()) || { n: 0 }).n; await f(); await writeReads({ DB }); return (await sum()).n - was; };
    const one = (await env.DB.prepare(sql).all()).meta.rows_read;
    for (let i = 0; i < 2; i++) await counted(() => DB.prepare(sql).all());
    // The write before has two rows of its own (the day's first has one)
    const own = await counted(() => DB.prepare(sql).all()) - one;
    expect([one, own]).toEqual([5, 2]);
    for (const [name, times, f] of [["all", 1, () => DB.prepare(sql).all()], ["run", 1, () => DB.prepare(sql).run()], ["first", 1, () => DB.prepare(sql).first()], ["bound", 1, () => DB.prepare(sql + " WHERE id > ?").bind(0).all()], ["batch", 3, () => DB.batch([1, 2, 3].map(() => DB.prepare(sql)))]])
      expect(await counted(f) - own, name).toBe(times * one);
  });
  it("knows every way that D1 has to read: one that is new must be counted, or refused, here", async () => {
    const names = o => { const all = new Set(); for (let p = o; p && p !== Object.prototype; p = Object.getPrototypeOf(p)) for (const n of Object.getOwnPropertyNames(p)) if (n !== "constructor" && typeof o[n] === "function" && !n.startsWith("_")) all.add(n); return [...all].sort(); };
    const DB = guard(env).DB, st = env.DB.prepare("SELECT 1");
    expect(names(env.DB)).toEqual(["batch", "dump", "exec", "prepare", "query", "withSession"]);
    expect(names(st)).toEqual(["all", "bind", "first", "raw", "run"]);
    for (const n of names(env.DB)) expect(typeof DB[n], n).toBe("function");
    for (const n of names(st)) expect(typeof DB.prepare("SELECT 1")[n], n).toBe("function");
    for (const f of [() => DB.exec("SELECT 1"), () => DB.query("SELECT 1"), () => DB.dump(), () => DB.withSession(), () => DB.prepare("SELECT 1").raw()]) expect(f).toThrow(/is not counted \(src\/reads\.js\)/);
  });
  it("counts what a query that failed read, when D1 says it", async () => {
    const x = isolate({ fails: q => (q.includes("broken") ? Object.assign(new Error("D1_ERROR: broken"), { meta: { rows_read: 700 } }) : null) }), g = guard(x);
    await expect(g.DB.prepare("SELECT 'broken'").all()).rejects.toThrow("broken");
    await writeReads(g);
    expect((await sum()).n).toBeGreaterThanOrEqual(700);
  });
  it("is what every way into the Worker gets: a page, a tool, the timer, Zyper's forms", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true }), before = async () => { const x = isolate({ rows: READS.write }); return x; };
    for (const [what, f] of [["a page", x => call("/board", { envOver: { DB: x.DB } })], ["a maintainer's", x => call("/board/inbox", { cookie: c, envOver: { DB: x.DB } })], ["the timer", x => worker.scheduled({ scheduledTime: NOON }, { ...env, DB: x.DB }, { waitUntil() {} })]]) {
      const x = await before(); await f(x);
      expect(x.of(WRITES), what).toBeGreaterThan(0);
    }
    const tok = await toolToken(c), s = await session(tok), x = await before();
    await tool(tok, s.id, "my_work", {}, { envOver: { DB: x.DB } });
    expect(x.of(WRITES)).toBeGreaterThan(0);
    const src = (await import("../src/index.js?raw")).default;
    expect(src.match(/class DiscordPosts[\s\S]*/)[0]).toContain("guard(this.env, this.ctx)");
  });
});

describe("the count written", () => {
  it("is one statement when it grew by enough, and none before", async () => {
    const x = isolate({ rows: 600 }), w = waits(), g = guard(x, w), one = () => g.DB.prepare("SELECT 1 AS a").all();
    for (let i = 0; i < 7; i++) await one();
    await w.done();
    // The question for the day's sum is one more read of 600
    expect([x.of(WRITES), await sum()]).toEqual([0, null]);
    await one(); await w.done();
    expect([x.of(WRITES), (await sum()).n]).toEqual([1, 5400]);
  });
  it("is written when its time passed, by the next query, and only when it is worth it", async () => {
    const x = isolate({ rows: 60 }), w = waits(), g = guard(x, w), one = () => g.DB.prepare("SELECT 1 AS a").all();
    await one(); at(NOON + 20000); await one(); await w.done();
    expect(x.of(WRITES)).toBe(0);
    await one(); await w.done();
    expect([x.of(WRITES), (await sum()).n]).toEqual([1, 240]);
  });
  it("is written with no other query, soon after the answer went out", async () => {
    vi.useFakeTimers({ toFake: ["setTimeout"] });
    READS.waits = true;
    const x = isolate({ rows: 300 }), w = waits(), g = guard(x, w), h = guard(x, w);
    await g.DB.prepare("SELECT 1 AS a").all(); await h.DB.prepare("SELECT 1 AS a").all();
    // One wait for all the requests of the isolate
    expect([w.all.length, x.of(WRITES)]).toEqual([1, 0]);
    await vi.advanceTimersByTimeAsync(READS.writeMs);
    await w.done();
    expect([x.of(WRITES), (await sum()).n]).toEqual([1, 900]);
  });
  it("adds up from many isolates, and gives back the sum of all", async () => {
    let b;
    for (let i = 0; i < 2; i++) { const x = b = isolate({ rows: 1000 }), g = guard(x); await g.DB.prepare("SELECT 1 AS a").all(); await writeReads(g); }
    expect(await sum()).toMatchObject({ n: 4000, w: 2 });
    expect(readsNow(guard(b), JSON.stringify(await sum()), NOON).rows).toBe(5000);
  });
  it("is written by the timer", async () => {
    const x = isolate();
    await worker.scheduled({ scheduledTime: NOON }, { ...env, DB: x.DB }, { waitUntil() {} });
    expect(WRITES.test(x.sent.at(-1))).toBe(true);
    expect((await sum()).n).toBeGreaterThan(0);
  });
  it("is not lost when the write fails", async () => {
    let down = true;
    const x = isolate({ rows: 1000, fails: q => (down && WRITES.test(q) ? new Error("D1_ERROR: network") : null) }), g = guard(x);
    vi.spyOn(console, "error").mockImplementation(() => {});
    await g.DB.prepare("SELECT 1 AS a").all(); await writeReads(g);
    expect(await sum()).toBe(null);
    down = false; await writeReads(g);
    expect((await sum()).n).toBe(2000);
  });
  it("begins again at the day's turn, by UTC, and 30 days are kept", async () => {
    const x = isolate({ rows: 1000 }), g = guard(x), t = Date.UTC(2026, 11, 23, 23, 59, 50);
    at(t); await g.DB.prepare("SELECT 1 AS a").all(); await writeReads(g);
    at(t + 20000); await guard(x).DB.prepare("SELECT 1 AS a").all(); await writeReads(g);
    expect([(await sum(t)).n, dayKey(t), dayKey(t + 20000)]).toEqual([2000, "rows_read:2026-12-23", "rows_read:2026-12-24"]);
    // What was not written yet at the turn (the write's own thousand) counts for the new day
    expect((await sum(t + 20000)).n).toBe(3000);
    await dropOldReads(env.DB, t + 30 * DAY); expect(await sum(t)).not.toBe(null);
    await dropOldReads(env.DB, t + 31 * DAY); expect([await sum(t), await sum(t + 20000)]).toEqual([null, expect.anything()]);
  });
  it("has the rows of this hour and of the one before", async () => {
    const x = isolate({ rows: 1000 }), g = guard(x), write = async t => { at(t); await guard(x).DB.prepare("SELECT 1 AS a").all(); await writeReads(g); const { h, now, last } = await sum(t); return [h, now, last]; };
    expect(await write(NOON)).toEqual([12, 2000, 0]);
    const [, now] = await write(NOON + 1000);
    expect((await write(NOON + HOUR)).slice(0, 3)).toEqual([13, expect.any(Number), now]);
    expect((await write(NOON + 5 * HOUR)).slice(2)).toEqual([0]);
  });
});

describe("an isolate", () => {
  it("has one count, whatever object each request has for the database", async () => {
    // The same database as other objects, as when each request gets an env of its own
    const x = isolate({ rows: 150 }), other = () => ({ ...env, DB: new Proxy(x.DB, {}) }), w = waits(), one = e => guard(e, w).DB.prepare("SELECT 1 AS a").all(), [a, b] = [other(), other()];
    expect(a.DB).not.toBe(b.DB);
    await one(a); at(NOON + READS.askMs - 1);
    expect([x.of(ASKS), x.of(WRITES)]).toEqual([1, 0]);
    // The second does not ask, and its rows go with the first one's in one write
    await one(b); await w.done();
    expect([x.of(ASKS), x.of(WRITES), (await sum()).n]).toEqual([1, 1, 450]);
    // The write gave the sum back, so the next question is a minute after it
    await setSum(READS.stop); at(NOON + 2 * READS.askMs);
    await expect(one(other())).rejects.toThrow(/daily row read limit/); x.reset();
    await expect(one(other())).rejects.toThrow(/daily row read limit/); expect(x.sent).toEqual([]);
  });
  it("through the Worker too: requests with an env each ask once and write one sum", async () => {
    const x = isolate(), get = () => call("/board", { envOver: { DB: new Proxy(x.DB, {}) } });
    for (let i = 0; i < 5; i++) expect((await get()).status).toBe(200);
    expect(x.sent.filter(q => q.includes("rows_read_today"))).toHaveLength(1);
  });
});

describe("the day's sum, asked", () => {
  it("at most once a minute by an isolate, whatever requests it has", async () => {
    const x = isolate(), one = () => guard(x).DB.prepare("SELECT 1 AS a").all();
    for (let s = 0; s < 60; s += 5) { at(NOON + s * 1000); await one(); }
    expect(x.of(ASKS)).toBe(1);
    at(NOON + 60000); await Promise.all([one(), one(), one()]);
    expect(x.of(ASKS)).toBe(2);
  });
  it("in the statement that a visitor's page makes anyway, and a kept page is still 3 rows", async () => {
    await request({ status: "accepted", title: "One" });
    const x = isolate(), get = () => call("/board?t=reads", { envOver: { DB: x.DB, PAGE_CACHE_SECONDS: "300" } });
    await get(); x.reset(); at(NOON + 61000);
    expect((await get()).headers.get("x-board-cache")).toBe("hit");
    expect(x.sent).toHaveLength(1);
    expect(x.sent[0]).toContain("AS rows_read_today");
    x.reset(); at(NOON + 62000); await get();
    expect(x.sent[0]).not.toContain("rows_read_today");
  });
});

describe("the two steps", () => {
  it("come from the numbers in one place", async () => {
    const modes = async n => { await setSum(n); return saving(guard(isolate())); };
    expect([await modes(2999000), await modes(3000001), await modes(3999000), await modes(4000001)]).toEqual(["", "careful", "careful", "stop"]);
    Object.assign(READS, { careful: 1000, stop: 2000 });
    expect([await modes(900), await modes(1001), await modes(2001)]).toEqual(["", "careful", "stop"]);
  });
  it("a request that began before the stop goes on to its end, a minute at most, and one after it does not begin", async () => {
    const x = isolate({ rows: 1500000 }), w = waits(), g = guard(x, w), one = y => y.DB.prepare("SELECT 1 AS a").all();
    for (let i = 0; i < 4; i++) await one(g);
    await w.done(); x.reset();
    await expect(one(guard(x))).rejects.toThrow(/daily row read limit/);
    expect(x.sent).toEqual([]);
    await one(g);
    at(NOON + 61000); await expect(one(g)).rejects.toThrow(/daily row read limit/);
  });
  it("the step is told to the other isolates at once", async () => {
    const x = isolate({ rows: 40000 }), w = waits(), g = guard(x, w);
    await setSum(READS.careful - 30000);
    await g.DB.prepare("SELECT 1 AS a").all(); await w.done();
    expect((await sum()).n).toBeGreaterThan(READS.careful);
  });
  const LIMIT_SAID = "D1_ERROR: Your account has exceeded D1's free tier daily row read limit.", isSum = q => WRITES.test(q) || q.includes("rows_read_today");
  it("one failed read or write of the sum changes nothing: the last one known stands, and it is asked again after a minute, not sooner", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    for (const said of ["D1_ERROR: network", LIMIT_SAID]) for (const [n, mode] of [[1000, ""], [READS.careful, "careful"]]) {
      at(NOON); await wipe(); await setSum(n);
      let fails = false;
      const x = isolate({ fails: q => (fails && isSum(q) ? new Error(said) : null) }), one = () => guard(x).DB.prepare("SELECT 1 AS a").first(), what = `${said} ${n}`;
      await one(); fails = true; x.reset();
      for (const s of [61, 62, 90, 120]) { at(NOON + s * 1000); expect(await one(), what).toEqual({ a: 1 }); expect(await saving(guard(x)), what).toBe(mode); }
      expect(x.of(ASKS), what).toBe(1);
      at(NOON + 122000); await one(); expect(x.of(ASKS), what).toBe(2);
      // It is there again
      fails = false; await setSum(READS.stop); at(NOON + 184000);
      await expect(one(), what).rejects.toThrow(/daily row read limit/);
    }
  });
  it("a new isolate whose first read of it fails serves the page, and asks again after a minute", async () => {
    await request({ status: "accepted", title: "One" });
    vi.spyOn(console, "error").mockImplementation(() => {});
    for (const said of ["D1_ERROR: network", LIMIT_SAID]) for (const [what, more] of [["with no kept pages", {}], ["in the page's own statement", { PAGE_CACHE_SECONDS: "300" }]]) {
      at(NOON); await wipe(); await request({ status: "accepted", title: "One" });
      const x = isolate({ fails: q => (isSum(q) ? new Error(said) : null) }), get = async () => { const r = await call("/board?t=" + what.length + said.length, { envOver: { DB: x.DB, ...more } }); expect([r.status, (await r.text()).includes("One")], what).toEqual([200, true]); };
      await get(); at(NOON + 30000); await get(); at(NOON + 59000); await get();
      expect(x.sent.filter(q => q.includes("rows_read_today")), what).toHaveLength(1);
      at(NOON + 61000); await get();
      expect(x.sent.filter(q => q.includes("rows_read_today")), what).toHaveLength(2);
    }
  });
  it("a write that fails is tried again after a minute, with all the rows since", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    let fails = true;
    const x = isolate({ rows: 6000, fails: q => (fails && WRITES.test(q) ? new Error(LIMIT_SAID) : null) }), w = waits(), one = () => guard(x, w).DB.prepare("SELECT 1 AS a").all();
    for (const s of [0, 1, 2, 30]) { at(NOON + s * 1000); await one(); await w.done(); }
    expect(x.of(WRITES)).toBe(1);
    fails = false; at(NOON + 61000); await one(); await w.done();
    expect(x.of(WRITES)).toBeGreaterThan(1);
    expect((await sum()).n).toBeGreaterThanOrEqual(5 * 6000);
  });
  it("the stop makes no query, also when the sum can be read no more", async () => {
    await setSum(READS.stop);
    let fails = false;
    const x = isolate({ fails: () => (fails ? new Error("D1_ERROR: network") : null) }), one = () => guard(x).DB.prepare("SELECT 1 AS a").all();
    await expect(one()).rejects.toThrow(/daily row read limit/);
    fails = true; x.reset(); at(NOON + 5 * 60000);
    await expect(one()).rejects.toThrow(/daily row read limit/);
    expect(x.sent).toEqual([]);
  });
  it("a query of a request's own that D1 refuses ends that request alone", async () => {
    vi.spyOn(console, "error").mockImplementation(() => {});
    let full = true;
    const x = isolate({ fails: q => (full && !isSum(q) ? new Error(LIMIT_SAID) : null) }), get = async () => (await call("/board?t=alone", { envOver: { DB: x.DB } })).status;
    expect(await get()).toBe(503);
    full = false; expect(await get()).toBe(200);
  });
});

// The routes' own addresses, one each (test/cache-control.test.js has the GET ones)
const PATHS = ["/board", "/board/new", "/board/1", "/board/control-room", "/board/inbox", "/board/inbox?drafts=1", "/board/inbox/2/close", "/board/1/edit", "/board/inbox/2/merge", "/board/inbox/2/merge/1", "/board/v/1.1.3", "/board/founding", "/board/discord", "/board/inbox/sessions", "/board/pack",
  "/board/t/1.1.3-rc.1", "/board/me", "/board/updates", "/board/me/delete", "/board/community.json", "/board/tips/latest.json", "/board/inbox/tips"];
async function board() {
  const [c, p] = await signedIn("tarik", { github: "tarikbc", maint: true });
  await request({ status: "accepted", title: "One" }); await request({ title: "Two" });
  await run("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)");
  return { c, p };
}

describe("careful", () => {
  const LOGS = async () => tarGz(["zyperos-logs/launcher.log"]);
  let x, c, p;
  beforeEach(async () => { ({ c, p } = await board()); await setSum(READS.careful); x = isolate(); });
  const go = (path, o = {}) => call(path, { cookie: c, ...o, envOver: { DB: x.DB, ...(o.envOver || {}) } });
  it("every page opens as before", async () => {
    for (const path of PATHS) expect((await go(path)).status, path).toBe(200);
  });
  it("what a person does works: a post, a comment, a vote, a follow, an answer in the lane, a step in To review, a handheld's logs", async () => {
    const post = (path, form, cookie = c) => go(path, { method: "POST", form, cookie }), [ana, a] = await signedIn("ana");
    expect((await post("/board/1/vote", {}, ana)).status).toBe(303);
    expect((await post("/board/1/follow", {}, ana)).status).toBe(303);
    expect((await post("/board/1/comment", { body: "Here too" }, ana)).status).toBe(303);
    expect((await post("/board/new", { kind: "idea", title: "A thing nobody asked for", body: "Words", handheld: "R36S", confirm: "new" }, ana)).status).toBe(303);
    expect((await post("/board/inbox/2/accept", {})).status).toBe(303);
    const one = async sql => (await env.DB.prepare(sql).first()).n;
    expect([await one("SELECT COUNT(*) AS n FROM votes WHERE request_id = 1"), await one("SELECT COUNT(*) AS n FROM comments"), await one(`SELECT COUNT(*) AS n FROM requests WHERE person_id = ${a}`), await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'accepted'")]).toEqual([1, 1, 1, 2]);
    await run("INSERT INTO decisions (id, person_id, client, client_id, kind, level, rank, who, since, question, facts, answers, created_at, changed_at) VALUES (1, ?, 'x', 'x', 'choice', 1, 2, 'w', 1, 'q', '{}', '[{\"key\":\"a\",\"label\":\"A\"},{\"key\":\"b\",\"label\":\"B\"}]', 1, 1)", p);
    expect((await post("/board/control-room/decisions/1", { answer: "a", version: "1" })).headers.getSetCookie().join()).toContain("zb_ok=answered");
    const r = await go("/board/tickets", { method: "POST", body: await LOGS(), cookie: undefined });
    expect(r.status).toBe(201);
    expect(await one("SELECT COUNT(*) AS n FROM tickets")).toBe(1);
  });
  it("the Control Room's stamp answers with no query, and its page says that it is paused", async () => {
    await go("/board/api/me"); x.reset();
    const r = await go("/board/control-room/stamp");
    expect([r.status, r.headers.get(PAUSED), x.sent]).toEqual([503, String(midnight(NOON)), []]);
    const t = await (await go("/board/control-room")).text();
    expect(t).toContain(`data-until="${midnight(NOON)}"`);
    expect(t).toMatch(/<div class="notice paused" data-paused role="status"><svg[\s\S]*?Live updates are paused until <time [^>]+>24 Dec, 00:00 UTC<\/time>, to save the database&#39;s reads\./);
    expect(t).toMatch(/<span data-live hidden>The page reads again each minute\.<\/span>/);
  });
  it("the page's script asks for nothing until then, and goes on after it", async () => {
    let t = 0, until = 0, asked = 0, swaps = 0;
    const tick = globalThis.ZB.watcher({ hidden: () => false, busy: () => false, stamp: () => "a", now: () => t, until: () => until, ask: async () => { asked++; until = 10 * 60000; return "paused"; }, swap: async () => { swaps++; } });
    for (t = 15000; t < 10 * 60000; t += 15000) await tick();
    expect([asked, swaps]).toEqual([1, 0]);
    await tick(); expect(asked).toBe(2);
  });
  it("a machine's report is kept, and its answer says why it has no alarms and no queue", async () => {
    const { token, id } = await newMachine(env, p, "Mac"), send = () => go("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token }, cookie: undefined });
    const r = await send(), j = await r.json();
    expect([r.status, j.ok, j.alarms, j.queue, j.decisions]).toEqual([200, true, undefined, undefined, []]);
    expect(j.paused).toMatch(/until 00:00 UTC/);
    expect((await env.DB.prepare("SELECT seen_at FROM machines WHERE id = ?").bind(id).first()).seen_at).toBe(NOON);
    expect(x.of(/bot_reviews|alarms/)).toBe(0);
  });
  it("the timer does only what must be: the marks, the kept logs and the count", async () => {
    const list = vi.spyOn(env.MEDIA, "list"), asked = vi.spyOn(globalThis, "fetch");
    await worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 23, 9) }, { ...env, DB: x.DB }, { waitUntil() {} });
    expect(list.mock.calls.map(([o]) => o.prefix)).toEqual(expect.arrayContaining(["removed/"]));
    expect(asked).not.toHaveBeenCalled();
    expect(x.sent.filter(q => !ASKS.test(q) && !WRITES.test(q)).map(q => q.replace(/\s+/g, " ").slice(0, 60))).toEqual(["INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(", "SELECT value FROM settings WHERE key = 'removed_pending'"]);
  });
  it("the tools that are asked again and again say one sentence; a person's own go on", async () => {
    const tok = await toolToken(c), s = await session(tok), use = (name, args) => tool(tok, s.id, name, args, { envOver: { DB: x.DB } });
    expect(TOOLS.filter(t => t.polled).map(t => t.name)).toEqual(["activity", "inbox", "control_room", "coordinator_rows"]);
    for (const { name } of TOOLS.filter(t => t.polled)) { const r = await use(name); expect([r.isError, r.content[0].text], name).toEqual([true, SAVES]); }
    expect((await use("get_item", { id: 1 })).data.item.title).toBe("One");
    expect((await use("search", { q: "one" })).data.items).toHaveLength(1);
    expect((await use("comment", { id: 1, body: "Words" })).isError).toBeFalsy();
    expect((await use("my_decisions")).data.decisions).toEqual([]);
  });
  it("an event a tool polls for is not looked for, and not missed", async () => {
    const tok = await toolToken(c), meta = { "io.modelcontextprotocol/protocolVersion": "2026-07-28", "io.modelcontextprotocol/clientCapabilities": {} };
    const poll = async cursor => (await (await call("/board/mcp", { method: "POST", headers: { "content-type": "application/json", accept: "application/json, text/event-stream", authorization: "Bearer " + tok, Origin: "", "mcp-protocol-version": "2026-07-28" }, envOver: { DB: x.DB }, body: JSON.stringify({ jsonrpc: "2.0", id: 1, method: "events/poll", params: { name: "board.activity", cursor, _meta: meta } }) })).json()).result;
    const { cursor } = await poll(null), later = await poll(cursor);
    expect(later).toMatchObject({ events: [], cursor, nextPollMs: 12 * HOUR });
  });
  it("the README's pictures are the kept ones, and nothing shows as a title is typed", async () => {
    await call("/board/readme.png"); x.reset();
    await run("UPDATE requests SET title = 'Another'");
    const put = vi.spyOn(env.MEDIA, "put");
    expect((await go("/board/readme.png", { cookie: undefined })).status).toBe(200);
    expect([put.mock.calls.length, x.of(/FROM requests/)]).toEqual([0, 0]);
    expect(await (await go("/board/api/similar?q=one", { cookie: undefined })).json()).toEqual([]);
    expect(x.of(/FROM requests/)).toBe(0);
  });
});

describe("stop", () => {
  it("no route makes a query: a visitor has the kept copy, the rest the page that says until when", async () => {
    const { c } = await board(), ON = { PAGE_CACHE_SECONDS: "300" };
    const live = await (await call("/board?t=stop", { envOver: ON })).text(), tok = await toolToken(c);
    vi.spyOn(console, "error").mockImplementation(() => {});
    await setSum(READS.stop);
    const x = isolate(), DB = x.DB, envOver = { ...ON, DB };
    expect((await call("/board/999", { envOver })).status).toBe(503);
    x.reset();
    const last = await call("/board?t=stop", { envOver }), t = await last.text();
    expect([last.status, last.headers.get("x-board-cache")]).toEqual([200, "last"]);
    expect(t).toContain("This page is not current");
    expect(t.replace(/<div class="notice last".*?<\/div><\/div>/s, "")).toBe(live);
    // Each route, with numbers and names in its place, signed out and as a maintainer
    const path = re => re.source.replace(/^\^|\$$/g, "").replace(/\\\//g, "/").replace(/\(\\d\+\)/g, "1").replace(/\(\[\\w\.\]\+\)/g, "1.1.3").replace(/\(\[\\w\.-\]\+\)/g, "1.1.3-rc.1").replace(/\(\[\\w-\]\+\)/g, "abc").replace(/\(-dark\)\?|\/\?$/g, "").replace(/\(discord\|[^)]*\)/, "discord").replace(/\(cards\|[^)]*\)/, "cards").replace(/\(l.*/, "l/1/zyperos-logs.tar.gz").replace(/\(r\/.*/, "r/1/aaaa.png").replace(/\\\./g, ".");
    const seen = [];
    for (const [method, re] of ROUTES) {
      const at = path(re); expect(re.test(at), `${re} ${at}`).toBe(true);
      for (const cookie of [undefined, c]) { const r = await call(at, { method, cookie, envOver, ...(method === "POST" ? { form: { x: "1" } } : {}) }); await r.text(); seen.push([`${method} ${at}`, r.status, !!cookie]); }
    }
    expect((await rpc(tok, "tools/list", {}, { envOver })).status).toBe(503);
    expect(x.sent).toEqual([]);
    // Whoever is signed in is told so on every route; a page that needs no database is still there for a visitor
    expect(seen.filter(([, status, c]) => (c ? status !== 503 : status >= 500 && status !== 503))).toEqual([]);
    expect(seen.filter(([what, status, c]) => !c && status === 503 && /^GET \/board(\/1|\/pack|\/u\/1|\/v\/1\.1\.3)?$/.test(what))).toHaveLength(5);
  });
  it("a handheld's logs are kept beside the database, and are there after midnight, when all is back by itself", async () => {
    await setSum(READS.stop);
    const x = isolate(), envOver = { DB: x.DB }, r = await call("/board/tickets", { method: "POST", body: await tarGz(["zyperos-logs/launcher.log"]), envOver }), id = (await r.text()).trim();
    expect([r.status, (await env.MEDIA.list({ prefix: "held/" })).objects.length]).toEqual([201, 1]);
    x.reset(); at(midnight(NOON) - 1); expect((await call("/board", { envOver })).status).toBe(503); expect(x.sent).toEqual([]);
    at(midnight(NOON) + 1000);
    expect((await call("/board", { envOver })).status).toBe(200);
    expect(await saving(guard(x))).toBe("");
    await call(`/board/r?t=${id}`, { envOver });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM tickets").first()).n).toBe(1);
  });
  it("the timer sends nothing and asks nothing", async () => {
    await setSum(READS.stop);
    const x = isolate(), asked = vi.spyOn(globalThis, "fetch"), tick = () => worker.scheduled({ scheduledTime: NOON }, { ...env, DB: x.DB }, { waitUntil() {} });
    vi.spyOn(console, "error").mockImplementation(() => {});
    await tick(); x.reset(); await tick();
    expect([x.sent, asked.mock.calls.length]).toEqual([[], 0]);
  });
  it("an open Control Room asks nothing more until then", async () => {
    const { c } = await board(); await setSum(READS.stop);
    const r = await call("/board/control-room/stamp", { cookie: c, envOver: { DB: isolate().DB } });
    expect([r.status, r.headers.get(PAUSED)]).toEqual([503, String(midnight(NOON))]);
  });
});

describe("the Control Room's line", () => {
  const say = async (n, more, t = NOON + HOUR / 2) => { at(t); await setSum(n, t, more); return readsNow(env, JSON.stringify(await sum(t)), t); };
  it("says when the next step comes at the last hour's rate, or that it does not before the count starts again", async () => {
    // Half of this hour, and half of the one before: 200,000 an hour
    expect(await say(2000000, { now: 100000, last: 200000 })).toEqual({ rows: 2000000, writes: 0, mode: "", next: { step: "careful", at: NOON + HOUR / 2 + 5 * HOUR } });
    expect(await say(100000, { now: 10000, last: 20000 })).toEqual({ rows: 100000, writes: 0, mode: "", next: { step: "careful", at: null } });
    expect(await say(3500000, { now: 100000, last: 200000 })).toEqual({ rows: 3500000, writes: 0, mode: "careful", next: { step: "stop", at: NOON + HOUR / 2 + 2.5 * HOUR } });
    expect(await say(4100000, { now: 1, last: 1 })).toEqual({ rows: 4100000, writes: 0, mode: "stop", next: null });
    // With nothing read, and in the day's first minutes
    expect((await say(0, { now: 0, last: 0 })).next).toEqual({ step: "careful", at: null });
    expect((await say(5000, { now: 5000 }, midnight(NOON) + 60000)).next).toBe(null);
  });
  it("is on the page and in the tool's answer, and the alarm is amber near the first step and red from it", async () => {
    const { c } = await board(), tok = await toolToken(c), s = await session(tok), page = async x => (await call("/board/control-room", { cookie: c, envOver: { DB: x.DB } })).text(), t = NOON + HOUR / 2;
    at(t); await setSum(2000000, t, { now: 100000, last: 200000, w: 41 });
    const calm = await page(isolate());
    expect(calm).toMatch(/<p id="reads" class="crsrc">Rows read: 2 million of 5 million \(40%\)\. The Board reads less from 3 million and stops at 4 million\. The count starts again at <time [^>]+>24 Dec, 00:00 UTC<\/time>\. At this rate it reads less from about <time [^>]+>23 Dec, 17:\d\d UTC<\/time>\. The number comes from 41 writes\.<\/p>/);
    expect(calm).toContain('<a id="al-reads" class="al" href="#reads">');
    const said = (await tool(tok, s.id, "control_room", {}, { envOver: { DB: isolate().DB } })).data;
    expect(said.reads_today).toMatchObject({ of: 5000000, reads_less_from: 3000000, stops_at: 4000000, writes: 41, says: expect.stringMatching(/^Rows read: 2 million .* again at 2026-12-24 00:00 UTC\. .* about 2026-12-23 17:\d\d UTC\. The number comes from 41 writes\.$/) });
    expect(said.alarms.find(a => a.key === "reads")).toMatchObject({ on: false, title: "The day's reads run out" });
    await setSum(2500000, t); await recordAlarms(env, t);
    expect(await page(isolate())).toContain('<a id="al-reads" class="al on warn" href="#reads"><b>The day&#39;s reads run out</b><span>2.5 million rows read, of 5 million</span>');
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM alarms WHERE key = 'reads' AND off_at IS NULL").first()).n).toBe(1);
    await setSum(3200000, t);
    expect(await page(isolate())).toContain('<a id="al-reads" class="al on bad"');
  });
});
