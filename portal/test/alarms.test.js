// The Control Room's alarms over time (src/alarms.js), who a job belongs to
// (src/machines.js) and what holds a train: the report's checks, the answer
// to a report, the page, and the MCP's take_alarm, alarm_note and
// release_alarm.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool, rpc } from "./oauth-helpers.js";
import { checkPayload, newMachine } from "../src/machines.js";
import { line, recordAlarms, alarmsForReport } from "../src/control-room.js";
import { ALARM_KEYS, AGAIN_MS, QUIET_MS, NOTE_MAX, KEEP_DAYS, openAlarms, alarmNotes, writeAlarms, takeAlarm, noteAlarm, releaseAlarm, dropOldAlarms } from "../src/alarms.js";
import worker from "../src/index.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, DAY = 86400000;
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const maint = (name = "tarik", login = "tarikbc") => signedIn(name, { github: login, maint: true });
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const SES = "local_6d69abcd-0000-4000-8000-000000000001";
// A machine's report with n jobs that wait
const queue = (n, o = {}) => ({ lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: Array.from({ length: n }, (_, i) => ({ what: "make check", who: "w" + i, since: Date.now() - MIN, ...o })) }] });
const alarmsOf = async r => Object.fromEntries((await r.json()).alarms.map(a => [a.key, a]));
// Every alarm off but these
const tiles = (...on) => ALARM_KEYS.map(key => ({ key, on: on.includes(key) }));
const write = async (t, ...on) => writeAlarms(env.DB, tiles(...on), await openAlarms(env.DB), t);

describe("whose a job is", () => {
  const T = Date.now(), one = r => checkPayload({ lanes: [{ name: "L", kind: "build", waiting: [{ what: "make", since: T - MIN, ...r }] }] }, T);
  it("a job keeps its session, folder, lane and place, and only when it has them", () => {
    expect(one({ session: SES, folder: " my-fix ", lane: "first", place: 2 }).state.lanes[0].waiting[0]).toEqual({ what: "make", who: "", since: T - MIN, slots: 1, session: SES, folder: "my-fix", lane: "first", place: 2 });
    expect(one({ session: "", folder: "", lane: "" }).state.lanes[0].waiting[0]).toEqual({ what: "make", who: "", since: T - MIN, slots: 1 });
    expect(one({ session: "a".repeat(80) }).error).toBeUndefined();
  });
  it("a value past its limit refuses the report", () => {
    for (const [r, why] of [[{ session: "a".repeat(81) }, /session/], [{ session: "a b" }, /session/], [{ session: "a\n" }, /session/], [{ session: "<b>" }, /session/], [{ session: 7 }, /session/], [{ lane: "second" }, /lane/], [{ lane: true }, /lane/],
      [{ place: 0 }, /place/], [{ place: 1.5 }, /place/], [{ folder: "x".repeat(201) }, /folder/], [{ held_by: "a job" }, /held_by/], [{ held_by: { since: T + DAY } }, /since/], [{ held_by: { since: T, session: "a b" } }, /session/], [{ held_by: { since: T, slots: 65 } }, /slots/]])
      expect(one(r).error, JSON.stringify(r).slice(0, 60)).toMatch(why);
  });
  it("what holds a train is kept with only the fields the Board knows", () => {
    expect(one({ held_by: { what: "make check", folder: "study", session: SES, since: T - 5 * MIN, slots: 3, path: "/Users/x" } }).state.lanes[0].waiting[0].held_by).toEqual({ what: "make check", folder: "study", session: SES, since: T - 5 * MIN, slots: 3 });
  });
});

describe("an alarm goes on and off", () => {
  it("knows the line's fourteen alarms by the same keys", () => {
    const quiet = line({ now: Date.now(), items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [{ n: 0 }], today: {}, planned: [], final: null, gh: null, machines: [], events: [] });
    expect(quiet.alarms.map(a => a.key)).toEqual(ALARM_KEYS);
  });
  it("a machine's report writes it, with the machine, and the answer says every alarm as it is then", async () => {
    const [, id] = await maint();
    const { token, id: mid } = await newMachine(env, id, "Mac");
    let a = await alarmsOf(await send(token, queue(20)));
    expect(Object.keys(a)).toEqual(ALARM_KEYS);
    expect(a.queue).toEqual({ key: "queue", level: "bad", on: true, since: expect.any(Number), taken_client: null });
    expect(a.disk).toEqual({ key: "disk", level: "bad", on: false, since: null, taken_client: null });
    const since = a.queue.since;
    expect((await openAlarms(env.DB)).get("queue")).toMatchObject({ machine_id: mid, machine: "Mac", on_since: since });
    // Still on five minutes later: the same row, and who took it is in the answer
    const t0 = Date.now(), clock = vi.spyOn(Date, "now").mockReturnValue(t0 + 5 * MIN);
    await takeAlarm(env, { id }, "Claude Code", "queue", "Reading the queue");
    a = await alarmsOf(await send(token, queue(25)));
    expect(a.queue).toMatchObject({ on: true, since, taken_client: "Claude Code" });
    clock.mockReturnValue(t0 + 10 * MIN);
    a = await alarmsOf(await send(token, queue(19)));
    expect(a.queue).toMatchObject({ on: false, since: null, taken_client: null });
    const rows = await all("SELECT * FROM alarms WHERE key = 'queue'");
    expect(rows).toHaveLength(1);
    expect(rows[0].off_at).toBeGreaterThanOrEqual(since);
  });
  it("reports read the line once in 5 minutes for the whole Board; between, they get the kept answer", async () => {
    const [, id] = await maint();
    const one = await newMachine(env, id, "Mac"), two = await newMachine(env, id, "Second");
    const t0 = Date.now(), clock = vi.spyOn(Date, "now").mockReturnValue(t0), at = async (min, m, n) => { clock.mockReturnValue(t0 + min); return alarmsOf(await send(m.token, queue(n))); };
    const kept = async () => JSON.parse((await all("SELECT value FROM settings WHERE key = 'control_room_alarms'"))[0].value);
    expect((await at(0, one, 0)).queue.on).toBe(false);
    // The report itself is kept each time; only the alarms wait
    expect((await at(4 * MIN, one, 30)).queue.on).toBe(false);
    expect((await at(5 * MIN - 1, two, 30)).queue.on).toBe(false);
    expect(await all("SELECT * FROM alarms WHERE key = 'queue'")).toEqual([]);
    expect((await kept()).at).toBe(t0);
    expect((await at(5 * MIN, two, 30)).queue).toMatchObject({ on: true, since: t0 + 5 * MIN });
    expect((await kept()).at).toBe(t0 + 5 * MIN);
    // The other machine gets the same answer
    expect((await at(6 * MIN, one, 0)).queue).toMatchObject({ on: true, since: t0 + 5 * MIN });
    // The timer's own record is as good, and the 5 minutes start again from it
    await recordAlarms(env, t0 + 9 * MIN);
    await at(10 * MIN, one, 0);
    expect((await kept()).at).toBe(t0 + 9 * MIN);
  });
  it("of two reports that come together, one reads the line", async () => {
    const t = Date.now();
    await recordAlarms(env, t);
    const prepared = vi.spyOn(env.DB, "prepare");
    const lines = () => prepared.mock.calls.filter(([q]) => q.includes("FROM requests r WHERE r.status IN")).length;
    const both = await Promise.all([alarmsForReport(env, t + 5 * MIN), alarmsForReport(env, t + 5 * MIN)]);
    expect(lines()).toBe(1);
    expect(both.map(a => a.alarms.length)).toEqual([14, 14]);
    await alarmsForReport(env, t + 6 * MIN);
    expect(lines()).toBe(1);
  });
  it("a refused report writes no alarm", async () => {
    const [, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    expect((await send(token, queue(20, { lane: "second" }))).status).toBe(400);
    expect(await all("SELECT * FROM alarms")).toEqual([]);
  });
  it("the Board's timer writes it too: an ask that is a week old, with no machine", async () => {
    const id = await request({ status: "accepted" });
    await run("UPDATE requests SET asked = 'logs', asked_at = ? WHERE id = ?", Date.now() - 8 * DAY, id);
    const waits = [];
    await worker.scheduled({ scheduledTime: Date.UTC(2026, 11, 22, 12) }, { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil: p => waits.push(p) });
    await Promise.all(waits);
    expect((await openAlarms(env.DB)).get("reporter")).toMatchObject({ machine_id: null, off_at: null });
  });
  it("Review waits is on when it is on for any maintainer, with that one's drafts only", async () => {
    const [, a] = await maint(), [, b] = await maint("ana", "ana"), [, dev] = await signedIn("dev", { github: "dev" });
    const drafts = (p, n) => env.DB.batch(Array.from({ length: n }, () => env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, created_at) VALUES (?, 'x', 'comment', '{}', 's', 1)").bind(p)));
    const on = async () => (await recordAlarms(env)).alarms.find(x => x.key === "review").on;
    await drafts(a, 5); await drafts(b, 5); await drafts(dev, 9);
    expect(await on()).toBe(false);
    await drafts(b, 3);
    expect(await on()).toBe(true);
  });
  it("one row is open at a time, and an alarm that comes on later than 15 minutes is a new one", async () => {
    const later = 3000 + AGAIN_MS + 1;
    await write(1000, "held"); await write(2000, "held"); await write(3000); await write(later, "held");
    expect(await all("SELECT on_since, off_at FROM alarms ORDER BY id")).toEqual([{ on_since: 1000, off_at: 3000 }, { on_since: later, off_at: null }]);
    await expect(run("INSERT INTO alarms (key, on_since) VALUES ('held', 5000)")).rejects.toThrow();
  });
  it("one that comes on again within 15 minutes goes on: its start, its holder and its notes", async () => {
    const [, id] = await maint(), t = Date.now(), p = { id };
    await write(t, "queue");
    await takeAlarm(env, p, "Claude Code", "queue", "Reading the queue", t + MIN);
    for (const at of [2, 20]) { await write(t + at * MIN); await write(t + at * MIN + AGAIN_MS, "queue"); }
    const rows = await all("SELECT * FROM alarms");
    expect(rows).toHaveLength(1);
    expect(rows[0]).toMatchObject({ on_since: t, off_at: null, taken_by: id, taken_client: "Claude Code", note: "Reading the queue", note_at: t + MIN });
    expect(await alarmNotes(env.DB, t)).toHaveLength(1);
    expect(await noteAlarm(env, p, "Claude Code", "queue", "Still at it", t + 36 * MIN)).toMatchObject({ on: true, note: "Still at it" });
  });
  it("a read that ends late undoes nothing that a later one wrote", async () => {
    const before = await openAlarms(env.DB);
    await write(2000, "held");
    // Read at 1000, written after: neither a second row nor an end
    await writeAlarms(env.DB, tiles("held"), before, 1000);
    await writeAlarms(env.DB, tiles(), await openAlarms(env.DB), 1000);
    expect(await all("SELECT on_since, off_at FROM alarms")).toEqual([{ on_since: 2000, off_at: null }]);
    await write(3000);
    await writeAlarms(env.DB, tiles("held"), new Map(), 2500);
    expect(await all("SELECT on_since, off_at FROM alarms")).toEqual([{ on_since: 2000, off_at: 3000 }]);
  });
  it("a removed machine leaves its alarm's row, with no machine", async () => {
    const [c, id] = await maint();
    const { token, id: mid } = await newMachine(env, id, "Mac");
    await send(token, queue(20));
    expect((await call(`/board/control-room/machines/${mid}/remove`, { method: "POST", cookie: c })).status).toBe(303);
    expect((await openAlarms(env.DB)).get("queue").machine_id).toBeNull();
  });
  it("what went off long ago is dropped with its notes; what is on stays", async () => {
    const [, id] = await maint(), t = Date.now(), old = t - (KEEP_DAYS + 2) * DAY;
    await write(old, "held", "disk");
    await takeAlarm(env, { id }, "Claude Code", "held", "Old work", old);
    await write(old + 1000, "disk");
    await dropOldAlarms(env.DB, t);
    expect((await all("SELECT key FROM alarms")).map(x => x.key)).toEqual(["disk"]);
    expect(await all("SELECT * FROM alarm_notes")).toEqual([]);
  });
});

describe("who handles an alarm", () => {
  const T = Date.now();
  let tarik, ana;
  beforeEach(async () => { tarik = { id: (await maint())[1] }; ana = { id: (await maint("ana", "ana"))[1] }; await write(T, "held"); });
  it("one tool holds it: another is refused until 30 minutes pass with no note", async () => {
    expect(await takeAlarm(env, tarik, "Claude Code", "held", "Reading the queue", T)).toEqual({ key: "held", on: true, since: new Date(T).toISOString(), taken_by: "tarik", taken_client: "Claude Code", note: "Reading the queue" });
    // Another tool of the same person, and another person's tool of the same name
    expect((await takeAlarm(env, tarik, "Cursor", "held", "Me", T + QUIET_MS - 1)).error).toBe('Claude Code (tarik) holds this alarm. Its last note is 29 minutes old: "Reading the queue". You can take it after 30 minutes with no note.');
    expect((await takeAlarm(env, ana, "Claude Code", "held", "Me", T + MIN)).error).toMatch(/holds this alarm\. Its last note is 1 minute old/);
    // A note starts the 30 minutes again
    await noteAlarm(env, tarik, "Claude Code", "held", "The head ticket wants every slot", T + 20 * MIN);
    expect((await takeAlarm(env, ana, "Claude Code", "held", "Me", T + 40 * MIN)).error).toMatch(/20 minutes old/);
    expect(await takeAlarm(env, ana, "Claude Code", "held", "It was quiet", T + 20 * MIN + QUIET_MS)).toMatchObject({ taken_by: "ana", note: "It was quiet" });
    // Refused tries left no note
    expect((await alarmNotes(env.DB, T + DAY)).map(n => [n.step, n.note])).toEqual([["take", "It was quiet"], ["note", "The head ticket wants every slot"], ["take", "Reading the queue"]]);
  });
  it("its holder takes it again with a new note, and keeps the time it was taken", async () => {
    await takeAlarm(env, tarik, "Claude Code", "held", "First", T);
    await takeAlarm(env, tarik, "Claude Code", "held", "Again", T + MIN);
    expect((await openAlarms(env.DB)).get("held")).toMatchObject({ taken_at: T, note: "Again", note_at: T + MIN });
  });
  it("only its holder writes on it or lets it go; then another takes it at once", async () => {
    for (const f of [noteAlarm, releaseAlarm]) expect((await f(env, tarik, "Claude Code", "held", "x", T)).error).toMatch(/take_alarm/);
    await takeAlarm(env, tarik, "Claude Code", "held", "Mine", T);
    for (const f of [noteAlarm, releaseAlarm]) expect((await f(env, ana, "Claude Code", "held", "x", T + 1)).error).toMatch(/^Claude Code \(tarik\) holds/);
    expect(await releaseAlarm(env, tarik, "Claude Code", "held", "It needs a maintainer: stop job 12?", T + 2)).toMatchObject({ on: true, taken_by: null, taken_client: null, note: "It needs a maintainer: stop job 12?" });
    expect(await takeAlarm(env, ana, "Cursor", "held", "Now me", T + 3)).toMatchObject({ taken_client: "Cursor" });
    expect((await all("SELECT step, via, person_id FROM alarm_notes ORDER BY id"))).toEqual([{ step: "take", via: "Claude Code", person_id: tarik.id }, { step: "release", via: "Claude Code", person_id: tarik.id }, { step: "take", via: "Cursor", person_id: ana.id }]);
  });
  it("after it went off its holder still says what was done; nobody takes it, and a new one is free", async () => {
    await takeAlarm(env, tarik, "Claude Code", "held", "Mine", T);
    await write(T + MIN);
    expect((await takeAlarm(env, ana, "Cursor", "held", "x", T + DAY)).error).toBe("This alarm is not on.");
    expect(await noteAlarm(env, tarik, "Claude Code", "held", "The train runs", T + 2 * MIN)).toMatchObject({ on: false });
    expect(await releaseAlarm(env, tarik, "Claude Code", "held", "Fixed", T + 3 * MIN)).toMatchObject({ on: false, taken_client: null });
    await write(T + MIN + AGAIN_MS + 1, "held");
    expect((await openAlarms(env.DB)).get("held")).toMatchObject({ taken_client: null, note: null });
  });
  it("a note is one line of 1 to 300 characters, and the key is one of the fourteen", async () => {
    expect((await takeAlarm(env, tarik, "Claude Code", "held", " \n ", T)).error).toMatch(/Write a note/);
    expect((await takeAlarm(env, tarik, "Claude Code", "held", "x".repeat(NOTE_MAX + 1), T)).error).toBe("A note is at most 300 characters.");
    expect((await takeAlarm(env, tarik, "Claude Code", "train", "x", T)).error).toMatch(/No such alarm\. The keys: queue, held/);
    expect((await takeAlarm(env, tarik, "Claude Code", "held", "🚂".repeat(NOTE_MAX), T)).error).toBeUndefined();
    expect((await noteAlarm(env, tarik, "Claude Code", "held", "two\n  lines", T)).note).toBe("two lines");
  });
});

describe("the MCP's tools for alarms", () => {
  it("run at once with no draft, with the tool's name, and control_room shows it", async () => {
    const [c, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    const now = Date.now();
    await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: [{ what: "make check", since: now - 200 * MIN, slots: 3, session: SES, folder: "study", lane: "first", place: 1 }, { what: "merge train g", since: now - 190 * MIN, slots: 3, place: 2 }] },
      { name: "Merge trains", kind: "train", running: [], waiting: [{ what: "Train g", since: now - 190 * MIN, prs: [1101], place: 2, held_by: { what: "make check", folder: "study", session: SES, since: now - 200 * MIN, slots: 3 } }] }] });
    const tok = await toolToken(c, { name: "Line keeper" }), s = await session(tok);
    const took = await tool(tok, s.id, "take_alarm", { key: "held", note: "Reading the queue" });
    expect(took.isError).toBeFalsy();
    expect(took.data).toMatchObject({ key: "held", taken_by: "tarik", taken_client: "Line keeper" });
    await tool(tok, s.id, "alarm_note", { key: "held", note: "Asked the owner of study" });
    expect(await all("SELECT * FROM mcp_drafts")).toEqual([]);
    let r = (await tool(tok, s.id, "control_room")).data;
    expect(r.alarms.find(a => a.key === "held")).toMatchObject({ title: "A train is held", on: true, machine: "Mac", since: new Date((await openAlarms(env.DB)).get("held").on_since).toISOString(), taken_by: "tarik", taken_client: "Line keeper", note: "Asked the owner of study" });
    expect(r.alarms.find(a => a.key === "disk")).toMatchObject({ on: false, since: null, taken_by: null, taken_client: null, note: null });
    const [build, trains] = r.machines[0].lanes;
    expect(build.waiting[0]).toMatchObject({ session: SES, folder: "study", lane: "first", place: 1 });
    expect(build.waiting[1]).toMatchObject({ session: "", folder: "", lane: "", place: 2 });
    expect(trains.waiting[0].held_by).toEqual({ what: "make check", folder: "study", session: SES, since: now - 200 * MIN, slots: 3 });
    expect(r.stations.find(x => x.id === "train").now[0].held_by).toBe("Behind study: it waits 3 hours and wants 3 slots.");
    await tool(tok, s.id, "release_alarm", { key: "held", note: "The train runs" });
    r = (await tool(tok, s.id, "control_room")).data;
    expect(r.alarms.find(a => a.key === "held")).toMatchObject({ taken_client: null, note: "The train runs" });
  });
  it("take_alarm takes an alarm that no timer or report wrote yet, and refuses one that is off", async () => {
    const [c] = await maint();
    const id = await request({ status: "accepted" });
    await run("UPDATE requests SET asked = 'logs', asked_at = ? WHERE id = ?", Date.now() - 8 * DAY, id);
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "take_alarm", { key: "reporter", note: "Looking" })).data).toMatchObject({ on: true, taken_client: "Claude Code" });
    expect((await tool(tok, s.id, "take_alarm", { key: "disk", note: "Looking" })).content[0].text).toBe("This alarm is not on.");
  });
  it("are for maintainers: a developer has none of them", async () => {
    const [dev] = await signedIn("dev", { github: "dev" });
    const tok = await toolToken(dev), s = await session(tok), names = ["take_alarm", "alarm_note", "release_alarm"];
    await write(Date.now(), "held");
    for (const n of names) expect((await tool(tok, s.id, n, { key: "held", note: "x" })).error, n).toBeTruthy();
    expect(await all("SELECT * FROM alarm_notes")).toEqual([]);
    const list = async t => (await (await rpc(t, "tools/list")).json()).result.tools.map(x => x.name);
    expect((await list(tok)).filter(n => names.includes(n))).toEqual([]);
    expect((await list(await toolToken((await maint())[0]))).filter(n => names.includes(n))).toEqual(names);
  });
});

describe("the page", () => {
  it("shows a job's session, the priority lane, what holds a train, and an alarm's owner and notes as data", async () => {
    const [c, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    const now = Date.now(), wait = (o = {}) => ({ what: "make check", since: now - 5 * MIN, ...o });
    await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [{ what: "make preflight", since: now - 9 * MIN, slots: 2, session: "11111111-2222-4333-8444-555555555555", folder: "app-shelf" }],
      waiting: [wait({ who: "late", since: now - 90 * MIN, place: 3 }), wait({ who: "study", folder: "study", session: SES, lane: "first", place: 1 }), wait({ who: "study", folder: "study", session: SES, place: 2 }), wait({ who: "study", folder: "study", session: "other", place: 4 })] },
      { name: "Merge trains", kind: "train", running: [], waiting: [{ what: "Train g", since: now - 190 * MIN, prs: [1101], held_by: { folder: "<b>study</b>", session: SES, since: now - 5 * MIN, slots: 1 } }] }] });
    const room = line({ now, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [{ n: 0 }], today: {}, planned: [], final: null, gh: null, events: [],
      machines: [{ id: 1, silent: false, state: JSON.parse((await all("SELECT state FROM machines"))[0].state) }] });
    // Together by folder and session, in the queue's order
    expect(room.rows.slots.slice(1).map(g => [g.who, g.session, g.n, g.lane])).toEqual([["study", SES, 2, "first"], ["late", "", 1, ""], ["study", "other", 1, ""]]);
    await takeAlarm(env, { id }, "Line <keeper>", "held", "Asked <the owner>");
    await noteAlarm(env, { id }, "Line <keeper>", "held", "It answered");
    const t = await (await call("/board/control-room?open=train", { cookie: c })).text();
    expect(t).toContain(`<span class="ses" title="${SES}">session 6d69abcd</span>`);
    expect(t).toContain('<span class="ses" title="11111111-2222-4333-8444-555555555555">session 11111111</span>');
    expect(t).toContain('<span class="ti">app-shelf<code>make preflight</code></span>');
    expect(t.match(/<span class="lane">Priority<\/span>/g)).toHaveLength(1);
    expect(t).toContain("Behind &lt;b&gt;study&lt;/b&gt;: it waits 5 minutes and wants 1 slot.");
    expect(t).toMatch(/<b>A train is held<\/b><span>for 3 hours<\/span><span class="since">Alarm on for under a minute<\/span><span class="since">Taken by Line &lt;keeper&gt;<\/span><span class="since nt">It answered<\/span>/);
    const sheet = t.split('data-sheet="train"')[1].split("</section>")[0];
    expect(sheet).toMatch(/<h3>Alarm notes<\/h3>.*Note by Line &lt;keeper&gt;.*It answered.*Taken by Line &lt;keeper&gt;.*Asked &lt;the owner&gt;/s);
    expect(t.match(/<h3>Alarm notes<\/h3>/g)).toHaveLength(1);
    // The notes stay to read after the alarm is off
    await write(Date.now());
    const after = await (await call("/board/control-room?open=train", { cookie: c, envOver: {} })).text();
    expect(after).toContain("It answered");
  });
});
