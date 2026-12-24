// The sessions that work on ZyperOS on a maintainer's machine: the report's
// checks (src/machines.js), the Control Room's Sessions panel, the MCP's
// control_room, and the alarms for one that waits and one that is gone.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { checkPayload, newMachine, LIMITS } from "../src/machines.js";
import { line } from "../src/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, HOUR = 60 * MIN, T = Date.UTC(2026, 11, 22, 12);
const maint = (name = "tarik", login = "tarikbc") => signedIn(name, { github: login, maint: true });
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const iso = ms => new Date(ms).toISOString().replace(/\.\d+Z$/, "Z");
const ses = (o = {}, t = T) => ({ session: "0123abcd-1", host: "local_6d69abcd-1", folder: "my-fix", branch: "fix/lamp", title: "Mend the lamp", model: "a-model", app: "Desk", state: "working", why: "turn",
  since: iso(t - 5 * MIN), seen: iso(t), started: iso(t - HOUR), turns: 3, recap: "The lamp is mended.", ask: "", answers: [], blocked: false, background: 0, refused: 0, refused_what: "", ...o });
const one = (o, t = T) => checkPayload({ lanes: [], sessions: [ses(o)] }, t);

describe("a report's sessions", () => {
  it("are kept with only the fields the Board knows; a machine that sends none still reports", () => {
    expect(one({ transcript: "/Users/x/y.jsonl", pid: 7, cwd: "/Users/x", title: " Mend the lamp " }).state.sessions).toEqual([ses()]);
    expect(checkPayload({ lanes: [] }, T).state).toEqual({ lanes: [] });
    // Only its id, its state and its times are needed
    const { session, state, why, since, seen, started } = ses();
    expect(checkPayload({ lanes: [], sessions: [{ session, state, why, since, seen, started }] }, T).state.sessions[0]).toEqual(ses({ host: "", folder: "", branch: "", title: "", model: "", app: "", recap: "", turns: 0 }));
  });
  it("a value past its limit refuses the report, and names it", () => {
    for (const [o, why] of [[{ session: "" }, /"session"/], [{ session: "a b" }, /"session"/], [{ host: "<b>" }, /"host"/], [{ state: "dreams" }, /"state"/], [{ why: "because" }, /"why"/], [{ state: "ended", why: "turn" }, /"why"/], [{ state: "gone", why: "ended" }, /"why"/], [{ why: null }, /"why"/],
      [{ title: "x".repeat(121) }, /"title"/], [{ branch: "x".repeat(121) }, /"branch"/], [{ folder: "x".repeat(201) }, /"folder"/], [{ recap: "x".repeat(401) }, /"recap"/], [{ ask: "x".repeat(201) }, /"ask"/], [{ model: "x".repeat(61) }, /"model"/], [{ app: "x".repeat(41) }, /"app"/], [{ title: 7 }, /"title"/],
      [{ since: "now" }, /"since"/], [{ seen: iso(T + HOUR) }, /"seen"/], [{ started: T }, /"started"/], [{ since: "2026-12-22T09:00:00-03:00" }, /"since"/], [{ turns: -1 }, /"turns"/], [{ background: 1.5 }, /"background"/], [{ refused: -1 }, /"refused"/], [{ refused: "two" }, /"refused"/], [{ refused: 1e9 }, /"refused"/], [{ refused: 1, refused_what: "x".repeat(121) }, /"refused_what"/], [{ refused_what: 5 }, /"refused_what"/], [{ blocked: "yes" }, /"blocked"/],
      [{ answers: "Yes" }, /"answers"/], [{ answers: ["a", "b", "c", "d", "e"] }, /"answers"/], [{ answers: ["x".repeat(41)] }, /"answers"/], [{ answers: [1] }, /"answers"/]])
      expect(one(o).error, JSON.stringify(o).slice(0, 60)).toMatch(why);
    expect(checkPayload({ lanes: [], sessions: Array.from({ length: LIMITS.sessions + 1 }, () => ses()) }, T).error).toMatch(/at most 60/);
    expect(checkPayload({ lanes: [], sessions: {} }, T).error).toMatch(/"sessions" is a list/);
    expect(checkPayload({ lanes: [], sessions: ["a"] }, T).error).toMatch(/a session is an object/);
    // As people count: a picture letter is one
    expect(one({ title: "🚂".repeat(120), answers: ["🚂".repeat(40)] }).error).toBeUndefined();
  });
  it("sixty of the longest, in any script, are inside a report's size", async () => {
    const [, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    const long = Array.from({ length: 60 }, () => ses({ title: "漢".repeat(120), recap: "漢".repeat(400), ask: "漢".repeat(200), answers: Array(4).fill("漢".repeat(40)), branch: "漢".repeat(120), state: "waits", why: "answer" }, t));
    expect((await send(token, { lanes: [], sessions: long })).status).toBe(200);
  });
});

const machine = (sessions, o = {}) => ({ id: 1, name: "Mac", silent: false, state: { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: [] }], sessions }, ...o });
const snap = (...machines) => ({ now: T, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [{ n: 0 }], today: {}, planned: [], final: "1.1.2", gh: null, machines, events: [] });
const waits = (min, o = {}) => ses({ state: "waits", why: "answer", since: iso(T - min * MIN), ...o });
const alarm = (key, ...sessions) => line(snap(machine(sessions))).alarms.find(a => a.key === key);

describe("the line's sessions", () => {
  it("those that wait are first, the longest first, then at work, idle and gone; one that ended is not there", () => {
    const r = line(snap(machine([ses({ title: "gone", state: "gone", why: "working" }), ses({ title: "idle", state: "idle", why: "turn_end" }), ses({ title: "ended", state: "ended", why: "other" }), ses({ title: "older", seen: iso(T - HOUR) }), ses({ title: "works" }), waits(5, { title: "short" })]),
      machine([waits(130, { title: "long" })], { id: 2, name: "Second" }), machine([waits(500, { title: "silent" })], { id: 3, silent: true })));
    expect(r.sessions.map(s => [s.title, s.lamp, s.machine])).toEqual([["long", "bad", 2], ["short", "warn", 1], ["works", "ok", 1], ["older", "ok", 1], ["idle", "off", 1], ["gone", "bad", 1]]);
  });
  it("one that stopped after a refused step is with those that wait; one that works on, or is gone, is not", () => {
    const no = (o = {}) => ses({ refused: 2, refused_what: "Bash: [A rule]", since: iso(T - 20 * MIN), ...o });
    const r = line(snap(machine([ses({ title: "works", refused: 1, refused_what: "Edit: [A rule]" }), ses({ title: "idle", state: "idle", why: "turn_end" }), no({ title: "stopped", state: "idle", why: "turn_end" }), waits(5, { title: "asks" }), waits(90, { title: "asks long" }), no({ title: "gone", state: "gone", why: "idle" })])));
    expect(r.sessions.map(s => [s.title, s.lamp])).toEqual([["asks long", "warn"], ["stopped", "warn"], ["asks", "warn"], ["works", "ok"], ["idle", "off"], ["gone", "bad"]]);
    expect(line(snap(machine([no({ state: "idle", why: "turn_end", since: iso(T - 120 * MIN) })]))).sessions[0].lamp).toBe("bad");
    // A last step with no refusal counted is nothing
    expect(checkPayload({ lanes: [], sessions: [ses({ refused_what: "Bash" })] }, T).state.sessions[0].refused_what).toBe("");
  });
  it("a wait is amber, and red from 2 hours", () => {
    const lamp = min => line(snap(machine([waits(min)]))).sessions[0].lamp;
    expect([lamp(0), lamp(119), lamp(120)]).toEqual(["warn", "warn", "bad"]);
  });
  it("has its own jobs of the build queue on its machine, and the pull request of its branch", () => {
    const job = s => ({ what: "make", since: T - MIN, slots: 1, ...(s ? { session: s } : {}) });
    const m = machine([ses(), ses({ session: "cli-session-1", host: "", branch: "main" }), ses({ host: "other", branch: "theirs" })]);
    m.state.lanes[0].running = [job("local_6d69abcd-1"), job("")];
    m.state.lanes[0].waiting = [job("local_6d69abcd-1"), job("local_6d69abcd-1"), job("cli-session-1")];
    // A train is in both lanes and is one job
    m.state.lanes.push({ name: "Merge trains", kind: "train", running: [], waiting: [job("local_6d69abcd-1")] });
    const pr = (n, branch, outside = false) => ({ n, branch, outside, title: "PR", author: "a", created: T });
    const r = line({ ...snap(m, machine([], { id: 2 })), gh: { at: T, open: [pr(1, "fix/lamp", true), pr(2, "fix/lamp"), pr(3, "main", true), pr(4, "theirs", true)], merged: [], days: [], releases: [] } });
    expect(r.sessions.map(s => [s.jobs.running, s.jobs.waiting, s.pr])).toEqual([[1, 2, 2], [0, 1, null], [0, 0, 4]]);
  });
});

describe("the alarms", () => {
  it("a session that waits for a person: on at 15 minutes, red at 2 hours", () => {
    expect(alarm("asks", waits(14), ses({ since: iso(T - 5 * HOUR) }))).toMatchObject({ on: false, machine: null, f: { n: 0, since: null, sessions: [] } });
    expect(alarm("asks", waits(15))).toMatchObject({ on: true, level: "warn", machine: 1, st: "work" });
    expect(alarm("asks", waits(119)).level).toBe("warn");
    expect(alarm("asks", waits(16, { title: "" }), waits(120), waits(3))).toMatchObject({ on: true, level: "bad", f: { n: 2, since: T - 120 * MIN, sessions: [{ title: "Mend the lamp", since: T - 120 * MIN }, { title: "my-fix", since: T - 16 * MIN }] } });
    // One that stopped after a refused step waits too, and its kind says so
    const stopped = min => ses({ state: "idle", why: "turn_end", refused: 1, refused_what: "Bash: [A rule]", since: iso(T - min * MIN) });
    expect(alarm("asks", stopped(14)).on).toBe(false);
    expect(alarm("asks", stopped(30), waits(20))).toMatchObject({ on: true, level: "warn", f: { n: 2, since: T - 30 * MIN, sessions: [{ kind: "refused" }, { kind: "asks" }] } });
    expect(alarm("asks", stopped(120)).level).toBe("bad");
    // One that is gone waits for nobody
    expect(alarm("asks", ses({ state: "gone", why: "waits", since: iso(T - 3 * HOUR) })).on).toBe(false);
  });
  it("a session that is gone while it worked or waited, for a day; never red", () => {
    const gone = (why, h) => ses({ state: "gone", why, seen: iso(T - h * HOUR) });
    expect(alarm("lost", gone("working", 1), gone("waits", 23.9))).toMatchObject({ on: true, level: "warn", machine: 1, f: { n: 2 } });
    expect(alarm("lost", gone("idle", 1), gone("working", 24), ses({ state: "ended", why: "other" })).on).toBe(false);
  });
  it("are in a report's answer, name their sessions in control_room, and a tool may take them", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    const r = await (await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: [{ what: "make", since: t, session: "local_6d69abcd-1" }] }],
      sessions: [ses({ state: "waits", why: "question", since: iso(t - 3 * HOUR), ask: "Which way?", answers: ["Left", "Right"], blocked: true }, t), ses({ session: "0123abcd-2", host: "", state: "gone", why: "working" }, t)] })).json();
    expect(r.alarms.filter(a => ["asks", "lost"].includes(a.key)).map(a => [a.key, a.on, a.level])).toEqual([["asks", true, "bad"], ["lost", true, "warn"]]);
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "take_alarm", { key: "asks", note: "Looking" })).data).toMatchObject({ key: "asks", on: true });
    expect((await tool(tok, s.id, "take_alarm", { key: "lost", note: "Looking" })).data).toMatchObject({ key: "lost", on: true });
    const room = (await tool(tok, s.id, "control_room")).data;
    expect(room.alarms).toHaveLength(19);
    expect(room.alarms.find(a => a.key === "asks")).toMatchObject({ title: "A session waits for you", detail: "1 session, 3 hours", sessions: [{ title: "Mend the lamp", since: new Date(Date.parse(iso(t - 3 * HOUR))).toISOString() }] });
    expect(room.machines[0].sessions[0]).toMatchObject({ state: "waits", why: "question", ask: "Which way?", answers: ["Left", "Right"], blocked: true, recap: "The lamp is mended.", app: "Desk", jobs: { running: 0, waiting: 1 } });
    expect(room.machines[0].sessions[1].jobs).toEqual({ running: 0, waiting: 0 });
  });
  it("control_room has an empty list for a machine that sends no sessions", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac");
    await send(token, { lanes: [] });
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "control_room")).data.machines[0].sessions).toEqual([]);
  });
});

describe("the Sessions panel", () => {
  const panel = t => t.split('id="sessions"')[1].split("</section>")[0];
  it("says how to turn the reports on when there is no session", async () => {
    const [c] = await maint();
    const t = await (await call("/board/control-room", { cookie: c })).text();
    expect(panel(t)).toContain('Claude Code&#39;s hooks report them with <code class="in">tools/session-state.py</code>.');
  });
  it("shows each session's state, words, question, branch, pull request and jobs, as data", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    await env.DB.prepare("INSERT INTO settings (key, value) VALUES ('control_room_github', ?)").bind(JSON.stringify({ at: t - 1000, merged: [], releases: [], days: Array.from({ length: 7 }, () => ({ n: 0 })),
      open: [{ n: 1134, title: "Lamp", branch: "fix/lamp", author: "tarikbc", outside: false, created: t, waits: [] }] })).run();
    await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [{ what: "make", since: t, session: "local_6d69abcd-1" }], waiting: [] }],
      sessions: [ses({ state: "waits", why: "answer", since: iso(t - 20 * MIN), title: "Mend <the> lamp", recap: "It is <b>mended</b>.", ask: "Push <it>?", answers: ["Push it", "Not <now>"] }, t), ses({ session: "0123abcd-2", host: "", title: "", branch: "", state: "idle", why: "error", ask: "", recap: "" }, t),
        ses({ session: "0123abcd-3", title: "Over", state: "ended", why: "other" }, t), ses({ session: "0123abcd-4", title: "Lost", state: "gone", why: "working" }, t)] });
    const all = await (await call("/board/control-room", { cookie: c })).text(), p = panel(all);
    expect(p).toContain('<span class="mini warn"><i class="lamp"></i><span class="ti">Mend &lt;the&gt; lamp<span class="tags"><span>Desk</span><span><code class="in">fix/lamp</code></span><a href="https://github.com/tarikbc/ZyperOS/pull/1134" target="_blank" rel="noopener">Pull request #1134<span class="sr"> Opens in a new tab</span></a><span>In the build queue: 1 run, 0 wait</span></span>');
    expect(p).toContain("It is &lt;b&gt;mended&lt;/b&gt;.");
    expect(p).toContain("<b>Push &lt;it&gt;?</b> Answers: Push it · Not &lt;now&gt;");
    expect(p).toContain("waits for an answer, 20 minutes");
    expect(p).toMatch(/<span class="mini off"><i class="lamp"><\/i><span class="ti">my-fix.*stopped on an error, 5 minutes ago/s);
    expect(p).toMatch(/<span class="mini bad">.*Lost.*gone with no end, last seen under a minute ago/s);
    expect(p).not.toContain("Over");
    // Its question is answered in the session: nothing here to press
    expect(p).not.toMatch(/<button|<form/);
    // One machine: its name is not said; the alarm's tile leads to the panel
    expect(p).not.toContain("Mac");
    expect(all).toContain('class="al on warn" href="#sessions"><b>A session waits for you</b><span>1 session, 20 minutes</span>');
    await newMachine(env, me, "Second");
    expect(panel(await (await call("/board/control-room", { cookie: c })).text())).toContain("<span>Desk · Mac</span>");
  });
  it("says which step was refused, as data, in the row and in control_room", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now(), at = { since: iso(t - 20 * MIN) };
    await send(token, { lanes: [], sessions: [ses({ state: "idle", why: "turn_end", refused: 2, refused_what: "Bash: [<Rule>]", ...at }, t), ses({ session: "0123abcd-2", host: "", title: "Goes on", refused: 1, refused_what: "Edit: [Other]" }, t), ses({ session: "0123abcd-3", host: "", state: "waits", why: "answer", ask: "Why?", refused: 1 }, t)] });
    const all = await (await call("/board/control-room", { cookie: c })).text(), p = panel(all);
    expect(p).toContain('<span class="cnt warn">3</span>');
    expect(p).toMatch(/<span class="mini warn">.*<b>a step was refused: Bash: \[&lt;Rule&gt;\]<\/b>.*idle for 20 minutes/s);
    expect(p).toMatch(/<b>a step was refused<\/b><\/span><span class="heldby"><b>Why\?<\/b>/);
    expect(p).not.toContain("[Other]");
    expect(all).toContain("<b>A session waits for you</b><span>1 session, 20 minutes</span>");
    const tok = await toolToken(c), s = await session(tok), room = (await tool(tok, s.id, "control_room")).data;
    expect(room.machines[0].sessions[0]).toMatchObject({ state: "idle", refused: 2, refused_what: "Bash: [<Rule>]" });
    expect(room.alarms.find(a => a.key === "asks").sessions).toEqual([{ title: "Mend the lamp", since: new Date(Date.parse(at.since)).toISOString(), kind: "refused" }]);
  });
  it("is for maintainers: a developer and a visitor get none of it", async () => {
    const [, me] = await maint(), { token } = await newMachine(env, me, "Mac"), [dev] = await signedIn("dev", { github: "dev" });
    await send(token, { lanes: [], sessions: [ses({}, Date.now())] });
    for (const cookie of [undefined, dev]) for (const path of ["/board/control-room", "/board"]) expect(await (await call(path, { cookie })).text(), path).not.toContain("Mend the lamp");
    const tok = await toolToken(dev), s = await session(tok);
    expect((await tool(tok, s.id, "control_room")).error).toBeTruthy();
  });
});
