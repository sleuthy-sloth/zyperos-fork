// What goes first in the build queue: the Urgent mark and who may see it
// (src/urgent.js), the list in the answer to a machine's report, what a job
// declares, the jobs by class on the Control Room, the alarm for a wrong
// label, and what contributors wait for from us (src/github.js).
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool, rpc } from "./oauth-helpers.js";
import { checkPayload, newMachine } from "../src/machines.js";
import { line, firstWork, alarmsForReport, FIRST_MAX } from "../src/control-room.js";
import { githubState } from "../src/github.js";
import { controlRoomWords } from "../src/pages/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, HOUR = 60 * MIN, DAY = 24 * HOUR, T = Date.UTC(2026, 11, 22, 12);
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const maint = (name = "tarik", login = "tarikbc") => signedIn(name, { github: login, maint: true });
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const urgent = (cookie, id, form) => call(`/board/${id}/urgent`, { method: "POST", form, cookie });
const isUrgent = async id => (await all("SELECT urgent FROM requests WHERE id = ?", id))[0].urgent;
const WHY = "The card does not start";
const snap = (o = {}) => ({ now: T, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [{ n: 0 }], today: {}, planned: [], final: "1.1.2", gh: null, machines: [], events: [], ...o });
const item = (id, o = {}) => ({ id, status: "accepted", plan: null, urgent: false, who: [], prs: [], ...o });
const pr = (n, o = {}) => ({ n, title: "PR " + n, author: "ana", outside: true, waits: [], created: T - DAY, ...o });
const open = (n, state = "open", rel = "fixes") => ({ n, rel, state });

describe("the Urgent mark", () => {
  it("a maintainer sets it with a reason and takes it off; each step is in the history that maintainers see", async () => {
    const [c, me] = await maint(), id = await request({ status: "accepted" });
    const before = (await all("SELECT updated_at FROM requests WHERE id = ?", id))[0];
    expect(await (await call(`/board/${id}`, { cookie: c })).text()).toContain(`action="/board/${id}/urgent"`);
    const r = await urgent(c, id, { on: "1", why: `  ${WHY}\n now ` });
    expect(r.headers.get("set-cookie")).toContain("zb_ok=saved");
    expect(await isUrgent(id)).toBe(1);
    let t = await (await call(`/board/${id}`, { cookie: c })).text();
    expect(t).toMatch(/<b>tarik<\/b> marked it urgent: The card does not start now \(only maintainers see this\)/);
    expect(t).toContain("Not urgent any more");
    await urgent(c, id, {});
    await urgent(c, id, {});
    expect(await isUrgent(id)).toBe(0);
    expect(await all("SELECT is_on, why, person_id, via FROM urgent_marks ORDER BY id")).toEqual([{ is_on: 1, why: WHY + " now", person_id: me, via: null }, { is_on: 0, why: null, person_id: me, via: null }]);
    t = await (await call(`/board/${id}`, { cookie: c })).text();
    expect(t).toContain("<b>tarik</b> took Urgent off (only maintainers see this)");
    // Its time does not move, and no public step is written
    expect((await all("SELECT updated_at FROM requests WHERE id = ?", id))[0]).toEqual(before);
    expect((await all("SELECT text FROM events WHERE request_id = ?", id)).map(e => e.text)).toEqual(["Set by the test"]);
  });
  it("needs a reason of 1 to 300 characters, and an open item", async () => {
    const [c] = await maint(), id = await request({ status: "accepted" }), out = await request({ status: "released" });
    for (const why of ["", " \n ", "x".repeat(301)]) expect((await urgent(c, id, { on: "1", why })).headers.get("set-cookie")).toContain("zb_ok=urgent-why");
    expect(await isUrgent(id)).toBe(0);
    expect((await urgent(c, id, { on: "1", why: "🚂".repeat(300) })).headers.get("set-cookie")).toContain("zb_ok=saved");
    expect((await urgent(c, out, { on: "1", why: WHY })).status).toBe(404);
    expect((await urgent(c, 999, { on: "1", why: WHY })).status).toBe(404);
    expect(await all("SELECT request_id FROM urgent_marks")).toEqual([{ request_id: id }]);
    expect(await (await call(`/board/${out}`, { cookie: c })).text()).not.toContain("/urgent");
  });
  it("nobody else sets it or takes it off", async () => {
    const [c] = await maint(), [dev] = await signedIn("dev", { github: "dev" }), [mod, mid] = await signedIn("mod"), id = await request({ status: "accepted" });
    await run("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?", Date.now(), mid);
    for (const cookie of [undefined, dev, mod]) expect((await urgent(cookie, id, { on: "1", why: WHY })).status).toBe(404);
    expect(await isUrgent(id)).toBe(0);
    await urgent(c, id, { on: "1", why: WHY });
    for (const cookie of [undefined, dev, mod]) expect((await urgent(cookie, id, {})).status).toBe(404);
    expect(await isUrgent(id)).toBe(1);
  });
  it("nobody else sees it: each page, the card and each MCP read are the same with it and without it", async () => {
    const [c] = await maint(), [dev, did] = await signedIn("dev", { github: "dev" }), [mod, mid] = await signedIn("mod"), [author, aid] = await signedIn("sami");
    await run("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?", Date.now(), mid);
    const id = await request({ status: "accepted", title: "Marked one", person_id: aid });
    await run("UPDATE requests SET planned_for = '1.1.3' WHERE id = ?", id);
    await run("INSERT INTO follows (request_id, person_id) VALUES (?, ?)", id, did);
    const tok = await toolToken(dev), s = await session(tok);
    vi.spyOn(Date, "now").mockReturnValue(Date.now());
    // What differs with each draw is not what is asked about
    const text = async r => (await r.text()).replace(/nonce="[^"]*"/g, "");
    const seen = async () => {
      const out = {};
      for (const [who, cookie] of [["visitor", undefined], ["dev", dev], ["mod", mod], ["author", author]])
        for (const path of ["/board", "/board?sort=newest", "/board?q=marked", `/board/${id}`, `/board/${id}?show=comments`, "/board/v/1.1.3", "/board/me", "/board/inbox", "/board/updates", `/board/${id}/card.png`]) {
          const r = await call(path, { cookie });
          out[`${who} ${path}`] = [r.status, path.endsWith(".png") ? new Uint8Array(await r.arrayBuffer()).length : await text(r)];
        }
      for (const [name, args] of [["search", {}], ["similar", { text: "Marked one" }], ["get_item", { id }], ["my_work", {}], ["activity", { since: "2020-01-01" }], ["version", { version: "1.1.3" }]])
        out[`mcp ${name}`] = JSON.stringify((await tool(tok, s.id, name, args)).data);
      return out;
    };
    const without = await seen();
    expect(without[`visitor /board/${id}`][1]).toContain("Marked one");
    expect(without["mcp get_item"]).toContain("Marked one");
    await urgent(c, id, { on: "1", why: WHY });
    const mark = await seen();
    for (const k of Object.keys(without)) expect(mark[k], k).toEqual(without[k]);
    expect(JSON.stringify(mark)).not.toMatch(/urgent|The card does not start/i);
    // The same reads by a maintainer show it, in the history
    expect(await text(await call(`/board/${id}`, { cookie: c }))).toContain(WHY);
  });
  it("the MCP's set_urgent is a maintainer's: at once, with no draft, kept with the tool's name", async () => {
    const [c, me] = await maint(), [dev] = await signedIn("dev", { github: "dev" }), id = await request({ status: "accepted" });
    const tok = await toolToken(c, { name: "Line keeper" }), s = await session(tok), theirs = await toolToken(dev), ds = await session(theirs);
    expect((await tool(tok, s.id, "set_urgent", { id, on: true, why: WHY })).data).toMatchObject({ id, urgent: true, why: WHY });
    expect(await all("SELECT * FROM mcp_drafts")).toEqual([]);
    expect(await all("SELECT is_on, why, person_id, via FROM urgent_marks")).toEqual([{ is_on: 1, why: WHY, person_id: me, via: "Line keeper" }]);
    expect((await tool(tok, s.id, "get_item", { id })).data.item.history.at(-1)).toMatchObject({ text: `marked it urgent: ${WHY}`, by: "tarik", via: "mcp" });
    for (const [args, why] of [[{ id, on: true }, /1 to 300/], [{ id, on: true, why: "x".repeat(301) }, /1 to 300/], [{ id }, /true or false/], [{ on: true, why: "x" }, /number/], [{ id: 999, on: true, why: "x" }, /Not found/]])
      expect((await tool(tok, s.id, "set_urgent", args)).content[0].text).toMatch(why);
    expect((await tool(theirs, ds.id, "set_urgent", { id, on: false })).error).toBeTruthy();
    expect(await isUrgent(id)).toBe(1);
    expect((await tool(tok, s.id, "set_urgent", { id, on: false })).data).toMatchObject({ id, urgent: false });
    const names = async t => (await (await rpc(t, "tools/list")).json()).result.tools.map(x => x.name);
    expect(await names(tok)).toContain("set_urgent");
    expect(await names(theirs)).not.toContain("set_urgent");
  });
});

describe("the work that goes first", () => {
  it("is what a contributor sent, then what is urgent, then the next release, with each open pull request", () => {
    const items = [item(1, { plan: "1.1.3", prs: [open(11), open(12, "draft", "part"), open(13, "merged")] }), item(2, { plan: "1.1.3" }), item(3, { plan: "1.2.0", prs: [open(14)] }), item(4, { urgent: true, plan: "1.1.3", prs: [open(15)] }),
      item(5, { urgent: true, status: "new" }), item(6, { plan: "1.1.3", status: "new" }), item(7, { plan: "1.1.3", status: "released", urgent: true }), item(8, { urgent: true, plan: "1.1.3", prs: [open(20), open(16)] })];
    const prs = [pr(20), pr(21), pr(22, { outside: false, bot: true }), pr(15, { outside: false })];
    expect(firstWork(items, "1.1.3", prs)).toEqual([
      { pr: 20, item: 8, why: "contributor" }, { pr: 21, item: null, why: "contributor" },
      { pr: 15, item: 4, why: "urgent" }, { pr: 16, item: 8, why: "urgent" }, { pr: null, item: 5, why: "urgent" },
      { pr: 11, item: 1, why: "release" }, { pr: 12, item: 1, why: "release" }, { pr: null, item: 2, why: "release" }]);
    expect(firstWork([item(1, { plan: "1.1.3" })], null, [])).toEqual([]);
    // The line finds the next version itself
    expect(line(snap({ items, planned: ["1.1.2", "1.1.3", "1.2.0"], gh: { at: T, open: prs, merged: [], days: [], releases: [] } })).first).toHaveLength(8);
  });
  it("holds 200 at most: the release's newest items with no pull request go first", () => {
    const items = [...Array.from({ length: FIRST_MAX }, (_, i) => item(i + 1, { plan: "1.1.3" })), item(900, { plan: "1.1.3", prs: [open(11)] }), item(901, { urgent: true })];
    const list = firstWork(items, "1.1.3", [pr(30)]);
    expect(list).toHaveLength(FIRST_MAX);
    expect(list.slice(0, 4)).toEqual([{ pr: 30, item: null, why: "contributor" }, { pr: null, item: 901, why: "urgent" }, { pr: 11, item: 900, why: "release" }, { pr: null, item: 1, why: "release" }]);
    expect(list.at(-1)).toEqual({ pr: null, item: FIRST_MAX - 3, why: "release" });
  });
  it("is in the answer to a report, from the same read as the alarms, once in 5 minutes", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac");
    const id = await request({ status: "accepted" });
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (77, ?, 'fixes', 'open')", id);
    const t0 = Date.now(), clock = vi.spyOn(Date, "now").mockReturnValue(t0), prepared = vi.spyOn(env.DB, "prepare");
    const lines = () => prepared.mock.calls.filter(([q]) => q.includes("FROM requests r WHERE r.status IN")).length;
    expect((await (await send(token, { lanes: [] })).json()).queue).toEqual({ first: [] });
    await urgent(c, id, { on: "1", why: WHY });
    clock.mockReturnValue(t0 + 4 * MIN);
    expect((await (await send(token, { lanes: [] })).json()).queue).toEqual({ first: [] });
    expect(lines()).toBe(1);
    clock.mockReturnValue(t0 + 5 * MIN);
    const r = await (await send(token, { lanes: [] })).json();
    expect(r.queue).toEqual({ first: [{ pr: 77, item: id, why: "urgent" }] });
    expect(r.alarms).toHaveLength(18);
    expect(lines()).toBe(2);
    // Never the reason: a machine needs the order only
    expect(JSON.stringify(r)).not.toContain(WHY);
  });
  it("an answer kept before the list existed says nothing of it", async () => {
    const t = Date.now();
    await run("INSERT INTO settings (key, value) VALUES ('control_room_alarms', ?)", JSON.stringify({ at: t, alarms: [] }));
    expect((await alarmsForReport(env, t + MIN)).queue).toBeUndefined();
  });
});

describe("what a job declares", () => {
  const one = r => checkPayload({ lanes: [{ name: "L", kind: "build", waiting: [{ what: "make", since: T - MIN, ...r }] }] }, T);
  it("is kept, and only what is there", () => {
    const said = { kind: "preflight", pr: 1101, item: 412, class: 3, kind_refused: "train", held_until: "2026-12-23T02:00:00Z" };
    expect(one(said).state.lanes[0].waiting[0]).toEqual({ what: "make", who: "", since: T - MIN, slots: 1, ...said });
    expect(one({ kind: "", pr: null, item: null, class: null, kind_refused: "", held_until: "" }).state.lanes[0].waiting[0]).toEqual({ what: "make", who: "", since: T - MIN, slots: 1 });
  });
  it("a value past its limit refuses the report", () => {
    for (const [r, why] of [[{ kind: "rocket" }, /"kind"/], [{ kind: ["build"] }, /"kind"/], [{ kind: 1 }, /"kind"/], [{ kind_refused: "<b>" }, /"kind_refused"/], [{ pr: 0 }, /"pr"/], [{ pr: "12" }, /"pr"/], [{ pr: 1e6 }, /"pr"/], [{ item: -1 }, /"item"/], [{ item: 1.5 }, /"item"/],
      [{ held_until: "soon" }, /"held_until"/], [{ held_until: "2026-13-41T00:00:00Z" }, /"held_until"/], [{ held_until: "2026-12-23T02:00:00-03:00" }, /"held_until"/], [{ held_until: T }, /"held_until"/], [{ class: 4 }, /"class"/], [{ class: "3" }, /"class"/], [{ class: 0 }, /"class"/]]) expect(one(r).error, JSON.stringify(r)).toMatch(why);
  });
});

const job = (o = {}) => ({ what: "make", who: "w", since: T - MIN, slots: 1, ...o });
const machine = (waiting, o = {}) => ({ id: 1, name: "Mac", silent: false, state: { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting, ...o }] } });

describe("the jobs by class", () => {
  it("each class with how many wait and its longest wait, in the queue's order", () => {
    const r = line(snap({ machines: [machine([job({ class: 5, kind: "checks", since: T - 2 * HOUR }), job({ since: T - 9 * HOUR }), job({ class: 3, kind: "preflight", pr: 1101 }), job({ class: 5, kind: "build", since: T - 5 * HOUR }), job({ class: 1, kind: "release" }),
      // The older script's priority lane is the trains' class
      job({ lane: "first", since: T - 3 * HOUR })])] }));
    expect(r.classes.map(c => [c.class, c.n, (T - c.since) / HOUR])).toEqual([[1, 1, 1 / 60], [2, 1, 3], [3, 1, 1 / 60], [5, 2, 5], [0, 1, 9]]);
    expect(r.unlisted).toBe(0);
    expect(line(snap({ machines: [machine([job()], { waiting_total: 41 })] })).unlisted).toBe(40);
  });
  it("the open station shows them, each job with its kind and links", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    const j = (o = {}) => ({ what: "make check", since: now - 5 * MIN, ...o });
    await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [j({ who: "runner", kind: "kit", item: 7 })], waiting: [j({ who: "shelf", kind: "preflight", pr: 1101, item: 412, class: 3, since: now - 2 * HOUR }), j({ who: "shelf", kind: "preflight", pr: 1102, class: 3 }), j({ who: "other" })], waiting_total: 5 }] });
    const t = await (await call("/board/control-room?open=slots", { cookie: c })).text(), sheet = t.split('data-sheet="slots"')[1].split("</section>")[0];
    const [now1, byClass] = sheet.split("Waiting, by class");
    expect(now1).toContain('<span class="tags"><span>Test kit</span><a href="/board/7" target="_blank" rel="noopener">Item #7<span class="sr"> Opens in a new tab</span></a></span>');
    expect(now1.split("In it now")[1]).not.toContain("shelf");
    expect(byClass).toMatch(/<b>Work that goes first<\/b> 2 jobs wait · the longest 2 hours.*<b>Everything else<\/b> 1 job waits · the longest 5 minutes/s);
    expect(byClass).toContain('<span class="tags"><span>Preflight</span><a href="https://github.com/tarikbc/ZyperOS/pull/1101" target="_blank" rel="noopener">Pull request #1101<span class="sr"> Opens in a new tab</span></a><a href="/board/412" target="_blank" rel="noopener">Item #412<span class="sr"> Opens in a new tab</span></a></span>');
    expect(byClass).toContain("2 more jobs wait that the report does not list");
  });
  it("the holds in force are listed with their end, the first to end first", async () => {
    const iso = ms => new Date(ms).toISOString();
    const r = line(snap({ machines: [machine([job({ who: "late", held_until: iso(T + 3 * HOUR) }), job({ who: "over", held_until: iso(T) }), job({ who: "free" }), job({ who: "soon", kind: "train", pr: 9, held_until: iso(T + MIN) })])] }));
    expect(r.holds.map(h => [h.who, h.until - T, h.pr])).toEqual([["soon", MIN, 9], ["late", 3 * HOUR, null]]);
    // On hold it still waits, in its class
    expect(r.classes[0]).toMatchObject({ n: 4 });
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), now = Date.now(), end = Math.floor((now + 2 * HOUR) / 1000) * 1000;
    const lanes = o => ({ lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: [{ what: "make release", who: "<gate>", since: now, ...o }] }] });
    const page = async () => (await (await call("/board/control-room?open=slots", { cookie: c })).text()).split('data-sheet="slots"')[1].split("</section>")[0];
    await send(token, lanes({}));
    expect(await page()).not.toContain("On hold");
    await send(token, lanes({ held_until: iso(end).replace(".000Z", "Z"), item: 7 }));
    expect(await page()).toMatch(new RegExp(`On hold <span class="cnt">1</span>.*&lt;gate&gt;<code>make release</code>.*/board/7.*until <time datetime="${iso(end)}" data-clock>`, "s"));
    expect((await controlRoomWords(env, { id: me, github: "tarikbc" })).machines[0].lanes[0].waiting[0].held_until).toBe(iso(end).replace(".000Z", "Z"));
  });
  it("control_room gives each job's kind, pull request, item and class, empty when it said none", async () => {
    const [, me] = await maint(), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: [{ what: "a", since: now, kind: "build", pr: 5, item: 6, class: 5 }, { what: "b", since: now }] }] });
    const [a, b] = (await controlRoomWords(env, { id: me, github: "tarikbc" })).machines[0].lanes[0].waiting;
    expect(a).toMatchObject({ kind: "build", pr: 5, item: 6, class: 5 });
    expect(b).toMatchObject({ kind: "", pr: null, item: null, class: null });
  });
});

describe("the alarm for a wrong label", () => {
  const label = (...m) => line(snap({ machines: m })).alarms.find(a => a.key === "label");
  const wrong = (n, session = "local_6d69abcd-1") => Array.from({ length: n }, () => job({ session, kind_refused: "release" }));
  it("is on when a kind failed its check more than twice from one session", () => {
    expect(label(machine(wrong(2)))).toMatchObject({ on: false, machine: null });
    expect(label(machine(wrong(3)))).toMatchObject({ on: true, level: "warn", st: "slots", machine: 1, f: { n: 3, session: "local_6d69abcd-1" } });
    // Those that run count too; other sessions, and jobs with no session, do not
    expect(label(machine(wrong(1), { running: wrong(2) })).on).toBe(true);
    expect(label(machine([...wrong(2), ...wrong(2, "b")])).on).toBe(false);
    expect(label(machine(wrong(5, ""))).on).toBe(false);
    // A train is in both lanes and is one job
    const both = machine(wrong(2));
    both.state.lanes.push({ name: "Merge trains", kind: "train", running: [], waiting: wrong(2) });
    expect(label(both).on).toBe(false);
    // A machine that is silent says nothing
    expect(label({ ...machine(wrong(3)), silent: true }).on).toBe(false);
  });
  it("is a tile, in the report's answer, and a tool may take it", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), now = Date.now();
    const r = await (await send(token, { lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: wrong(3).map(j => ({ ...j, since: now })) }] })).json();
    expect(r.alarms.find(a => a.key === "label")).toMatchObject({ key: "label", on: true, level: "warn" });
    expect(await (await call("/board/control-room", { cookie: c })).text()).toMatch(/<b>A job&#39;s label is wrong<\/b><span>3 jobs of session 6d69abcd<\/span>/);
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "take_alarm", { key: "label", note: "Looking" })).data).toMatchObject({ key: "label", on: true });
  });
});

describe("the alarm for work with no version", () => {
  const tile = (...items) => line(snap({ items })).alarms.find(a => a.key === "unplanned");
  const going = (id, o = {}) => item(id, { status: "progress", kind: "bug", title: "Item " + id, ...o });
  it("is on, amber, with one item in progress that has no version, and off with none", () => {
    expect(tile()).toMatchObject({ on: false, f: { n: 0, ids: [] } });
    expect(tile(going(5))).toMatchObject({ on: true, level: "warn", st: "work", machine: null, f: { n: 1, ids: [5] } });
    // Planned for any version, one that is out too, or not in progress: none of these
    expect(tile(going(5, { plan: "1.1.3" }), going(6, { plan: "2.0.0" }), going(7, { plan: "1.0.0" }), ...["new", "accepted", "ready", "released"].map((status, i) => item(20 + i, { status }))).on).toBe(false);
  });
  it("never turns red, and names 50 at most, the lowest first, with the count of all", () => {
    const a = tile(...Array.from({ length: 60 }, (_, i) => going(60 - i)));
    expect(a).toMatchObject({ level: "warn", f: { n: 60 } });
    expect(a.f.ids).toEqual(Array.from({ length: 50 }, (_, i) => i + 1));
  });
  it("is a tile, in the report's answer, a tool may take it, and control_room lists the items", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac");
    const id = await request({ status: "progress", kind: "bug", title: "No <version>" }), planned = await request({ status: "progress", title: "Has one" });
    await run("UPDATE requests SET planned_for = '1.1.3' WHERE id = ?", planned);
    expect((await (await send(token, { lanes: [] })).json()).alarms.find(a => a.key === "unplanned")).toMatchObject({ key: "unplanned", on: true, level: "warn" });
    const t = await (await call("/board/control-room?open=work", { cookie: c })).text();
    expect(t).toMatch(/class="al on warn"[^>]*data-st="work"><b>Work has no version<\/b><span>1 item in progress<\/span>/);
    const list = t.split('data-sheet="work"')[1].split("</section>")[0].split("In progress with no version")[1];
    expect(list).toContain(`href="/board/${id}" target="_blank" rel="noopener"><span class="ti">No &lt;version&gt;</span>`);
    // Its number is in the line under it, and there only
    expect(list.split("</li>")[0].split(`#${id}`)).toHaveLength(2);
    expect(list).not.toContain("Has one");
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "take_alarm", { key: "unplanned", note: "Planning them" })).data).toMatchObject({ key: "unplanned", on: true });
    expect((await tool(tok, s.id, "control_room")).data.alarms.find(a => a.key === "unplanned")).toMatchObject({ on: true, detail: "1 item in progress", items: [{ id, title: "No <version>", kind: "bug" }] });
    await run("UPDATE requests SET planned_for = '1.1.4' WHERE id = ?", id);
    expect(await (await call("/board/control-room?open=work", { cookie: c })).text()).not.toContain("In progress with no version");
  });
});

// A contributor's pull request as GitHub's read gives it: opened two days
// ago by ana, pushed then, with nothing said
const at = h => new Date(T - h * HOUR).toISOString();
const by = (login, association, h, o = {}) => ({ createdAt: at(h), submittedAt: at(h), authorAssociation: association, author: { login, __typename: "User" }, ...o });
const suite = (h, conclusion = "SUCCESS", o = {}) => ({ createdAt: at(h), conclusion, workflowRun: { event: "pull_request" }, ...o });
const commit = (h, suites = [], login = "ana") => ({ nodes: [{ commit: { committedDate: at(h), author: { user: login ? { login } : null }, statusCheckRollup: null, checkSuites: { nodes: suites } } }] });
const pull = (o = {}) => ({ number: 5, title: "Hers", isDraft: false, mergeable: "MERGEABLE", createdAt: at(48), updatedAt: at(1), authorAssociation: "CONTRIBUTOR", headRefName: "b", author: { login: "ana", __typename: "User" }, commits: commit(48),
  comments: { nodes: [] }, reviews: { nodes: [] }, timelineItems: { nodes: [] }, ...o });
async function read(...list) {
  vi.restoreAllMocks();
  await run("DELETE FROM settings");
  const asked = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    if (!String(url).endsWith("/graphql")) return Response.json({ total_count: 0 });
    asked.push(init.body);
    return Response.json({ data: { repository: init.body.includes("timelineItems") ? Object.fromEntries(list.map(p => ["p" + p.number, p])) : { open: { pageInfo: { hasNextPage: false }, nodes: list }, merged: { nodes: [] }, releases: { nodes: [] } },
      ...Object.fromEntries(Array.from({ length: 7 }, (_, i) => ["d" + i, { issueCount: 0 }])) } });
  });
  return { gh: await githubState({ ...env, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS" }, T), asked };
}
const waits = async o => (await read(pull(o))).gh.open[0].waits.map(w => [w.what, (T - w.since) / HOUR]);

describe("what a contributor waits for", () => {
  it("a review, from the opening, while nobody here said a word", async () => {
    expect(await waits({})).toEqual([["review", 48]]);
    // Their own comment and a bot's change nothing
    expect(await waits({ comments: { nodes: [by("ana", "CONTRIBUTOR", 40), by("coderabbitai", "NONE", 39, { author: { login: "coderabbitai", __typename: "Bot" } }), by("bo", "NONE", 3)] } })).toEqual([["review", 48]]);
  });
  it("nothing once an inside account commented or reviewed, for each kind of inside account", async () => {
    for (const a of ["OWNER", "MEMBER", "COLLABORATOR"]) {
      expect(await waits({ comments: { nodes: [by("tarikbc", a, 2)] } }), a).toEqual([]);
      expect(await waits({ reviews: { nodes: [by("tarikbc", a, 2)] } }), a).toEqual([]);
    }
  });
  it("again a review after their push, and an answer after their comment or reply, from the first word we did not answer", async () => {
    const said = { nodes: [by("tarikbc", "OWNER", 30)] };
    expect(await waits({ comments: said, commits: commit(29, [suite(20), suite(19)]) })).toEqual([["review", 20]]);
    expect(await waits({ comments: { nodes: [...said.nodes, by("ana", "CONTRIBUTOR", 10), by("ana", "CONTRIBUTOR", 4)] } })).toEqual([["answer", 10]]);
    expect(await waits({ comments: said, reviews: { nodes: [by("ana", "CONTRIBUTOR", 6)] } })).toEqual([["answer", 6]]);
    expect(await waits({ comments: said, timelineItems: { nodes: [{ __typename: "ReviewRequestedEvent", createdAt: at(7), actor: { login: "ana" } }] } })).toEqual([["review", 7]]);
    // Ours asked somebody for a review: not their word
    expect(await waits({ comments: said, timelineItems: { nodes: [{ __typename: "ReviewRequestedEvent", createdAt: at(7), actor: { login: "tarikbc" } }] } })).toEqual([]);
  });
  it("a push is when its checks began; a commit that a maintainer made is not their word", async () => {
    const comments = { nodes: [by("tarikbc", "OWNER", 30)] };
    // Written before our comment, pushed after it
    expect(await waits({ comments, commits: commit(40, [suite(8)]) })).toEqual([["review", 8]]);
    expect(await waits({ comments, commits: commit(9, [suite(8)], "tarikbc") })).toEqual([]);
    expect(await waits({ comments, commits: commit(9, [suite(8)], null) })).toEqual([["review", 8]]);
    // No checks at all: the commit's own date
    expect(await waits({ comments, commits: commit(9) })).toEqual([["review", 9]]);
  });
  it("each wait says its newest word too: a push, a comment, a review request, ready for review, or the newest held run", async () => {
    const last = async o => { const r = await read(pull(o)); return r.gh.open[0].waits.map(w => [w.what, (T - w.last) / HOUR]); };
    expect(await last({ commits: commit(40, [suite(8)]) })).toEqual([["review", 8]]);
    expect(await last({ comments: { nodes: [by("tarikbc", "OWNER", 30), by("ana", "CONTRIBUTOR", 20), by("ana", "CONTRIBUTOR", 5)] } })).toEqual([["answer", 5]]);
    expect(await last({ isDraft: true, commits: commit(9, [suite(8, "ACTION_REQUIRED"), suite(3, "ACTION_REQUIRED")]) })).toEqual([["run", 3]]);
    for (const __typename of ["ReviewRequestedEvent", "ReadyForReviewEvent"]) expect(await last({ timelineItems: { nodes: [{ __typename, createdAt: at(2), actor: { login: "ana" } }] } })).toEqual([["review", 2]]);
  });
  it("a draft asks for nothing, and the wait starts when it leaves draft", async () => {
    expect(await waits({ isDraft: true })).toEqual([]);
    expect(await waits({ timelineItems: { nodes: [{ __typename: "ReadyForReviewEvent", createdAt: at(5), actor: { login: "ana" } }] } })).toEqual([["review", 5]]);
  });
  it("a run to approve, on a draft too, only from GitHub's own checks", async () => {
    expect(await waits({ isDraft: true, commits: commit(9, [suite(8, "ACTION_REQUIRED"), suite(7, "ACTION_REQUIRED"), suite(9)]) })).toEqual([["run", 8]]);
    expect(await waits({ isDraft: true, commits: commit(9, [suite(8, "ACTION_REQUIRED", { workflowRun: null })]) })).toEqual([]);
    expect(await waits({ commits: commit(48, [suite(48, "ACTION_REQUIRED")]) })).toEqual([["run", 48], ["review", 48]]);
  });
  it("is asked of contributors' pull requests only: not ours, not a bot's; and with none there is no second question", async () => {
    const mine = pull({ number: 6, authorAssociation: "OWNER", author: { login: "tarikbc", __typename: "User" } }), bot = pull({ number: 7, author: { login: "dependabot", __typename: "Bot" } });
    let r = await read(pull(), mine, bot);
    expect(r.asked).toHaveLength(2);
    expect(r.asked[1]).toContain("p5: pullRequest(number: 5)");
    expect(r.asked[1]).not.toMatch(/p6:|p7:/);
    expect(r.gh.open.map(p => p.waits.length)).toEqual([1, 0, 0]);
    r = await read(mine, bot);
    expect(r.asked).toHaveLength(1);
  });
  const room = (...prs) => line(snap({ gh: { at: T, open: prs, merged: [], days: [], releases: [] } }));
  const w = (what, h) => ({ what, since: T - h * HOUR });
  const tile = (...prs) => room(...prs).alarms.find(a => a.key === "contributors");
  it("the alarm is on with one, and red at 24 hours, or at 1 hour for a run to approve", () => {
    expect(tile(pr(5)).on).toBe(false);
    expect(tile(pr(5, { waits: [w("review", 23.9)] }))).toMatchObject({ on: true, level: "warn" });
    expect(tile(pr(5, { waits: [w("review", 24)] })).level).toBe("bad");
    expect(tile(pr(5, { waits: [w("answer", 24)] })).level).toBe("bad");
    expect(tile(pr(5, { waits: [w("run", .9)] })).level).toBe("warn");
    expect(tile(pr(5, { waits: [w("run", 1)] })).level).toBe("bad");
    expect(tile(pr(5, { waits: [w("run", .5), w("review", 3)] }), pr(6, { waits: [w("answer", 9)] }))).toMatchObject({ level: "warn", f: { runs: 1, reviews: 1, answers: 1, since: T - 9 * HOUR } });
  });
  it("the station lists them first, the oldest first, and counts each pull request once", () => {
    const r = room(pr(4), pr(5, { waits: [w("run", 2), w("review", 3)] }), pr(6, { waits: [w("answer", 9)], mergeable: "CONFLICTING" }), pr(7, { outside: false, mergeable: "CONFLICTING" }));
    expect(r.rows.prs.map(x => [x.pr, x.waits_for || (x.conflict ? "conflict" : "")])).toEqual([[6, "answer"], [5, "review"], [5, "run"], [4, ""], [7, "conflict"]]);
    expect(r.by.prs).toMatchObject({ hands: 2, f: { outside: 2 } });
  });
  it("the page and the MCP say what each waits for", async () => {
    const [c] = await maint(), now = Date.now();
    await run("INSERT INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ at: now - 1000, merged: [], releases: [], days: Array.from({ length: 7 }, () => ({ n: 0 })),
      open: [pr(5, { title: "Hers", waits: [{ what: "run", since: now - 3 * HOUR }] }), pr(6, { title: "Hers too", waits: [{ what: "answer", since: now - 50 * HOUR }] })] }));
    const t = await (await call("/board/control-room?open=prs", { cookie: c })).text();
    expect(t).toMatch(/Hers too<span class="heldby">waits for: an answer, 2 days<\/span>.*#6 · by ana.*Hers<span class="heldby">waits for: a run to approve, 3 hours<\/span>.*#5 · by ana/s);
    expect(t).toContain("<b>Contributors wait</b><span>Runs to approve: 1. Reviews: 0. Answers: 1. The oldest waits 2 days.</span>");
    const tok = await toolToken(c), s = await session(tok);
    expect((await tool(tok, s.id, "control_room")).data.contributors_waiting).toEqual([{ pr: 6, author: "ana", waits_for: "an answer", since: new Date(now - 50 * HOUR).toISOString() }, { pr: 5, author: "ana", waits_for: "a run to approve", since: new Date(now - 3 * HOUR).toISOString() }]);
  });
});
