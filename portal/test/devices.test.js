// The handhelds on a maintainer's cables and who uses them, and who uses the
// processor: the report's checks (src/machines.js), the Machines panel, the
// session's title beside its job, the MCP's control_room, and the alarm for
// two sessions on one handheld.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { checkPayload, newMachine } from "../src/machines.js";
import { line } from "../src/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, HOUR = 60 * MIN, T = Date.UTC(2026, 11, 22, 12);
const maint = () => signedIn("tarik", { github: "tarikbc", maint: true });
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const iso = ms => new Date(ms).toISOString().replace(/\.\d+Z$/, "Z");
const ses = (o = {}, t = T) => ({ session: "0123abcd-1", host: "local_1", folder: "my-fix", branch: "fix/lamp", title: "Mend the lamp", model: "", app: "", state: "working", why: "turn", since: iso(t - 5 * MIN), seen: iso(t), started: iso(t - HOUR), turns: 1, recap: "", ask: "", answers: [], blocked: false, background: 0, ...o });
const use = (o = {}, t = T) => ({ session: "0123abcd-1", host: "local_1", folder: "my-fix", n: 12, last: iso(t - MIN), ...o });
const hand = (o = {}) => ({ name: "GKD Pixel 2", kind: "device", free: 1, running: [], waiting: [], connected: true, uses: [], last_use: null, ...o });
const check = (lane, more = {}) => checkPayload({ lanes: [lane], ...more }, T);

describe("a report's handhelds and processor", () => {
  it("are kept with only the fields the Board knows; an old report has none", () => {
    const last = { session: "", host: "", folder: "home", at: iso(T - HOUR) };
    expect(check(hand({ uses: [use({ address: "10.42.8.5", first: iso(T - 5 * MIN) })], last_use: { ...last, path: "/Users/x" } })).state.lanes[0]).toEqual(hand({ uses: [use({ first: iso(T - 5 * MIN) })], last_use: last }));
    const { connected, uses, last_use, ...old } = hand();
    expect(check(old).state.lanes[0]).toEqual(old);
    // Only a handheld's lane has them
    expect(check({ ...hand(), kind: "build" }).state.lanes[0].connected).toBeUndefined();
    expect(check(hand(), { usage: [{ session: "a", host: "b", cpu: 295, mem_mb: 512, path: "/x" }, { name: " cc ", cpu: 5, mem_mb: 0 }], gauges: { load1: 12.34, cores: 16 } }).state).toMatchObject({ usage: [{ session: "a", host: "b", cpu: 295, mem_mb: 512 }, { name: "cc", cpu: 5, mem_mb: 0 }], gauges: { load1: 12.3, cores: 16 } });
  });
  it("a value past its limit refuses the report, and names it", () => {
    for (const [o, why] of [[{ connected: "yes" }, /"connected"/], [{ uses: {} }, /"uses"/], [{ uses: Array(9).fill(use()) }, /"uses".*8/], [{ uses: ["a"] }, /a use is an object/], [{ uses: [use({ n: 0 })] }, /"n"/], [{ uses: [use({ last: "now" })] }, /"last"/], [{ uses: [use({ last: iso(T + HOUR) })] }, /"last"/], [{ uses: [use({ first: "now" })] }, /"first"/], [{ uses: [use({ first: iso(T) })] }, /"first"/], [{ uses: [use({ first: 5 })] }, /"first"/],
      [{ uses: [use({ session: "a b" })] }, /"session"/], [{ uses: [use({ host: "<b>" })] }, /"host"/], [{ uses: [use({ folder: "x".repeat(201) })] }, /"folder"/], [{ last_use: "a" }, /"last_use"/], [{ last_use: { at: 5 } }, /"at"/], [{ last_use: { at: iso(T), host: "a/b" } }, /"host"/]])
      expect(check(hand(o)).error, JSON.stringify(o).slice(0, 60)).toMatch(why);
    for (const [u, why] of [[{ cpu: 5, mem_mb: 1 }, /"name"/], [{ name: "x".repeat(41), cpu: 5, mem_mb: 1 }, /"name"/], [{ name: "a", session: "b", cpu: 5, mem_mb: 1 }, /"name"/], [{ name: "a", cpu: 5.5, mem_mb: 1 }, /"cpu"/], [{ name: "a", cpu: 1e9, mem_mb: 1 }, /"cpu"/], [{ name: "a", cpu: 5, mem_mb: -1 }, /"mem_mb"/], ["a", /object/]])
      expect(check(hand(), { usage: [u] }).error, JSON.stringify(u)).toMatch(why);
    expect(check(hand(), { usage: Array(7).fill({ name: "a", cpu: 5, mem_mb: 1 }) }).error).toMatch(/at most 6/);
    expect(check(hand(), { gauges: { load1: "much" } }).error).toMatch(/load1/);
    expect(check(hand(), { gauges: { cores: 0 } }).error).toMatch(/cores/);
  });
});

describe("the alarm for two sessions on one handheld", () => {
  const alarm = (lanes, o = {}) => line({ now: T, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [], lastDay: {}, planned: [], final: null, gh: null, events: [],
    machines: [{ id: 1, name: "Mac", silent: false, state: { lanes, sessions: [ses()] }, ...o }] }).alarms.find(a => a.key === "device");
  const other = use({ session: "0123abcd-2", host: "", folder: "other", last: iso(T - 2 * MIN) });
  it("is on, amber, with both named, and off with one, or with a person's own terminal beside it", () => {
    expect(alarm([hand({ uses: [use(), other] })])).toMatchObject({ on: true, level: "warn", st: "slots", machine: 1, f: { n: 1, name: "GKD Pixel 2", sessions: [{ title: "Mend the lamp", since: T - MIN }, { title: "other", since: T - 2 * MIN }] } });
    expect(alarm([hand({ uses: [use()] }), hand({ name: "R36S", uses: [other] })])).toMatchObject({ on: false, machine: null });
    expect(alarm([hand({ uses: [use(), use({ session: "", host: "" })] })]).on).toBe(false);
    expect(alarm([hand({ uses: [use(), other] })], { silent: true }).on).toBe(false);
  });
  // Two sessions, each from its first call to its last, in minutes before now
  const span = (o, from, to) => ({ ...o, first: iso(T - from * MIN), last: iso(T - to * MIN) });
  const two = (a, b, o = {}) => alarm([hand({ uses: [span(use(), ...a), span(other, ...b)], ...o })]);
  it("is off for sessions that took turns, and on when their times overlap", () => {
    expect(two([9, 6], [5, 1])).toMatchObject({ on: false, machine: null, f: { n: 0, sessions: [] } });
    expect(two([5, 1], [9, 6]).on).toBe(false);
    // One began in the second the other ended
    expect(two([9, 5], [5, 1]).on).toBe(false);
    expect(two([9, 4], [6, 1])).toMatchObject({ on: true, f: { sessions: [{ title: "Mend the lamp" }, { title: "other" }] } });
    expect(two([9, 1], [6, 4]).on).toBe(true);
    // One call alone, in the other's time and beside it
    expect(two([9, 1], [5, 5]).on).toBe(true);
    expect(two([9, 6], [5, 5]).on).toBe(false);
  });
  it("names only the ones at once, of more", () => {
    const third = use({ session: "0123abcd-3", host: "", folder: "third" });
    expect(alarm([hand({ uses: [span(use(), 9, 7), span(other, 5, 2), span(third, 4, 1)] })]).f.sessions.map(s => s.title)).toEqual(["other", "third"]);
  });
  it("a lock is its holder's time, between its calls too: another's call in it is at once with it", () => {
    const lock = (who, min, o = {}) => ({ running: [{ what: "a test", who, since: T - min * MIN, ...o }] });
    // It holds it by its app's id, its own, or the folder its words begin with
    for (const l of [lock("local_1", 8), lock("0123abcd-1", 8), lock("my-fix PR 1091", 8), lock("a test", 8, { session: "local_1" })]) expect(two([7, 6], [4, 3], l).on, JSON.stringify(l)).toBe(true);
    // The other was done before the lock
    expect(two([2, 1], [9, 6], lock("my-fix PR 1091", 5)).on).toBe(false);
    // Nobody knows whose it is: the calls alone say
    expect(two([7, 6], [4, 3], lock("somebody", 8)).on).toBe(false);
    expect(two([7, 3], [4, 2], lock("somebody", 8)).on).toBe(true);
    expect(two([7, 6], [4, 3], lock("", 8)).on).toBe(false);
  });
  it("an older report, with no first call, lights it for two sessions as before", () => {
    expect(alarm([hand({ uses: [span(use(), 9, 6), other] })]).on).toBe(true);
    expect(alarm([hand({ uses: [use()] })]).on).toBe(false);
  });
  it("a person's own terminal beside a session is none, whatever their times", () => {
    expect(alarm([hand({ uses: [span(use(), 9, 1), span(use({ session: "", host: "" }), 8, 2)] })]).on).toBe(false);
  });
  it("the handheld's lamp is amber when the alarm is on, and its words stay", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now(), at = (o, a, b) => ({ ...o, first: iso(t - a * MIN), last: iso(t - b * MIN) });
    const lamp = async uses => { await send(token, { lanes: [hand({ uses })] }); const p = await (await call("/board/control-room", { cookie: c })).text(); expect(p).toContain("in use by a session in my-fix"); expect(p).toContain("in use by a session in other"); return p.match(/class="(unit \w+)"><span class="hd"><i class="lamp"><\/i><b>GKD Pixel 2/)[1]; };
    expect(await lamp([at(use(), 5, 1), at(other, 9, 6)])).toBe("unit ok");
    expect(await lamp([at(use(), 7, 1), at(other, 9, 6)])).toBe("unit warn");
  });
  it("is a tile that leads to the machines, in the report's answer and control_room, and a tool may take it", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    const r = await (await send(token, { lanes: [hand({ uses: [use({}, t), use({ session: "0123abcd-2", host: "", folder: "" }, t)] })], sessions: [ses({ title: "Mend <it>" }, t)] })).json();
    expect(r.alarms.find(a => a.key === "device")).toMatchObject({ on: true, level: "warn" });
    expect(await (await call("/board/control-room", { cookie: c })).text()).toContain('class="al on warn" href="#machines"><b>Two sessions on one handheld</b><span>GKD Pixel 2: Mend &lt;it&gt;, a session</span>');
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "take_alarm", { key: "device", note: "Asking both" })).data).toMatchObject({ key: "device", on: true });
    expect((await tool(tok, s.id, "control_room")).data.alarms.find(a => a.key === "device")).toMatchObject({ device: "GKD Pixel 2", detail: "GKD Pixel 2: Mend <it>, a session", sessions: [{ title: "Mend <it>" }, { title: "" }] });
  });
});

describe("the Machines panel", () => {
  const page = async c => (await (await call("/board/control-room?open=slots", { cookie: c })).text());
  const panel = t => t.split('id="machines"')[1].split("</section>")[0];
  it("says of each handheld who uses it, or used it last, or that it is not there", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    const at = h => iso(t - h * HOUR);
    await send(token, { sessions: [ses({ title: "Old", state: "ended", why: "clear" }, t), ses({ session: "0123abcd-3", title: "Mend <the> lamp" }, t)], lanes: [hand({ uses: [use({}, t)] }), hand({ name: "R36S", uses: [use({ n: 1 }, t), use({ session: "zz", host: "", folder: "other", n: 3 }, t)] }),
      hand({ name: "Brick", last_use: { session: "", host: "local_1", folder: "x", at: at(3) } }), hand({ name: "Own", uses: [use({ session: "", host: "" }, t)] }), hand({ name: "Idle" }), hand({ name: "Away", connected: false, free: 0 }),
      hand({ name: "Locked", running: [{ what: "in use", who: "a test", since: t - 5 * MIN }] }), { name: "Older", kind: "device", running: [], waiting: [] }] });
    const p = panel(await page(c)), unit = name => p.split(`<b>${name}</b></span>`)[1].split("</div>")[0], lamp = name => p.split(`"><span class="hd"><i class="lamp"></i><b>${name}</b>`)[0].split('class="').at(-1);
    // The title of the one that did not end, of two with the same app's id
    expect(unit("GKD Pixel 2")).toBe('<span class="w">in use by Mend &lt;the&gt; lamp</span><span class="t">12 calls, the last 1 minute ago</span>');
    expect(unit("R36S")).toContain("in use by a session in other");
    expect(unit("R36S")).toContain("1 call, 1 minute ago");
    expect(unit("Brick")).toContain("connected, last used 3 hours ago by Mend &lt;the&gt; lamp");
    expect(unit("Own")).toContain("in use by a terminal");
    expect(unit("Idle")).toContain("connected, not used in the last day");
    expect(unit("Away")).toContain("not connected");
    expect(unit("Locked")).toContain("held by a test for 5 minutes");
    expect(["GKD Pixel 2", "R36S", "Brick", "Idle", "Away", "Locked"].map(lamp)).toEqual(["unit ok", "unit warn", "unit idle", "unit idle", "unit idle", "unit ok"]);
    // A report of the older script: its lock only, as before
    expect(p).toContain("<div><b>Free</b><span>Older</span></div>");
  });
  it("says who uses the processor, of all cores, and the session's title beside its job", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now(), job = o => ({ what: "make", since: t - MIN, ...o });
    await send(token, { sessions: [ses({}, t)], gauges: { cores: 16, load1: 20.5 }, usage: [{ session: "0123abcd-1", host: "local_1", cpu: 800, mem_mb: 2048 }, { name: "<cc>", cpu: 5, mem_mb: 300 }],
      lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [job({ who: "a", session: "local_1" })], waiting: [job({ who: "b", session: "0123abcd-1", held_until: iso(t + HOUR) }), job({ who: "c", session: "nobody-knows" })] }] });
    const all = await page(c), p = panel(all), sheet = all.split('data-sheet="slots"')[1].split("</section>")[0], title = '<span class="sname" title="Mend the lamp">Mend the lamp</span>';
    expect(p).toMatch(/Uses the processor now.*Mend the lamp<\/span><span class="minimeta">50% · 2 GB.*&lt;cc&gt;<\/span><span class="minimeta">&lt;1% · 300 MB/s);
    expect(p).toContain("<b>20.5</b><span>load, on 16 cores</span>");
    expect(p).toContain(title);
    // The job that runs, the one that waits, and the same one on hold; one nobody knows keeps its id
    expect(sheet.split(title)).toHaveLength(4);
    expect(sheet).toContain('<span class="ses" title="nobody-knows">session nobody-k</span>');
  });
  it("control_room gives them with titles, null when nobody knows", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    await send(token, { sessions: [ses({}, t)], gauges: { cores: 8, load1: 1 }, usage: [{ session: "x", host: "", cpu: 9, mem_mb: 1 }, { name: "cc", cpu: 6, mem_mb: 1 }], lanes: [hand({ uses: [use({}, t)], last_use: { session: "x", host: "", folder: "f", at: iso(t) } }), hand({ name: "Idle" })] });
    const tok = await toolToken(c), s = await session(tok), m = (await tool(tok, s.id, "control_room")).data.machines[0];
    expect(m.lanes[0]).toMatchObject({ connected: true, uses: [{ title: "Mend the lamp", n: 12 }], last_use: { title: null, session: "x", folder: "f" } });
    expect(m.lanes[1]).toMatchObject({ connected: true, uses: [], last_use: null });
    expect(m.usage).toEqual([{ session: "x", host: "", cpu: 9, mem_mb: 1, title: null }, { name: "cc", cpu: 6, mem_mb: 1 }]);
    expect(m.gauges).toMatchObject({ cores: 8, load1: 1 });
  });
});
