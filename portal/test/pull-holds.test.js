// "Not yet" on a contributor's pull request (src/pull-holds.js): what it takes
// out of whose lists, what brings it back, who may say it, and what the alarm,
// the station and the tools make of it.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { newMachine } from "../src/machines.js";
import { withContext } from "../src/ctx.js";
import { line, recordAlarms } from "../src/control-room.js";
import { holdPage, unholdPage, dropOldHolds, HOLD_MS } from "../src/pull-holds.js";
import { TOOLS } from "../src/mcp/tools.js";

const MIN = 60000, HOUR = 60 * MIN, DAY = 24 * HOUR;
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const iso = ms => new Date(ms).toISOString().replace(/\.\d+Z$/, "Z");
const pull = (n, waits, o = {}) => ({ n, title: "PR " + n, branch: "b" + n, author: "helper", outside: true, created: Date.now() - 9 * DAY, waits, ...o });
const github = (open, at = Date.now() - 1000) => run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ at, merged: [], releases: [], days: Array.from({ length: 7 }, () => ({ n: 0 })), open }));
const readAt = async () => JSON.parse((await env.DB.prepare("SELECT value FROM settings WHERE key = 'control_room_github'").first()).value).at;
const holds = async () => (await env.DB.prepare("SELECT person_id, pr, note FROM pull_holds WHERE undone = 0 ORDER BY pr").all()).results.map(h => [h.person_id, h.pr, h.note]);

let c, me;
const pageOf = async (q = "", cookie = c) => (await call("/board/control-room" + q, { cookie })).text();
const laneOf = t => t.split('id="for-you"')[1].split("</section>")[0];
// The lane's lists: the rows that wait, the answered ones and the coordinator's
const lists = t => { const l = laneOf(t), cut = ["fy-answered", "fy-aside"].map(id => l.indexOf(`id="${id}"`)), ids = s => [...s.matchAll(/ id="fy-((?:pr|alarm)-[\w-]+)"/g)].map(m => m[1]);
  const [a, b] = cut.map(x => (x < 0 ? l.length : x)); return { you: ids(l.slice(0, Math.min(a, b))), answered: ids(l.slice(Math.min(a, b), b)), aside: ids(l.slice(b)) }; };
const send = async (n, form = {}, { cookie = c, path = "hold", headers = {} } = {}) => call(`/board/control-room/pulls/${n}/${path}`, { method: "POST", cookie, form: { seen: String(await readAt()), ...form }, headers: { "x-zb-async": "1", ...headers } });
const hold = async (n, form, o) => { const r = await send(n, form, o); expect(r.status).toBe(200); return (await r.json()).ok; };
const undo = n => hold(n, {}, { path: "hold/undo" });
const onDuty = async (id = me) => { const { token } = await newMachine(env, id, "Mac"); expect((await call("/board/machine", { method: "POST", headers: { Authorization: "Bearer " + token }, body: JSON.stringify({ lanes: [], coordinator: { session: "co-1", host: "local_co", beat: iso(Date.now() - MIN) } }) })).status).toBe(200); };

beforeEach(async () => {
  await wipe();
  [c, me] = await signedIn("Tarik C", { github: "tarikbc", maint: true });
  await github([pull(5, [{ what: "review", since: Date.now() - 5 * HOUR, last: Date.now() - 2 * HOUR }]), pull(6, [{ what: "run", since: Date.now() - 3 * HOUR, last: Date.now() - 3 * HOUR }])]);
});

describe("Not yet", () => {
  it("takes the row out of the list that waits and puts it with the answered ones, with the words and Undo", async () => {
    expect(lists(await pageOf())).toEqual({ you: ["pr-5", "pr-6"], answered: [], aside: [] });
    const r = await call("/board/control-room/pulls/5/hold", { method: "POST", cookie: c, form: { seen: String(await readAt()), thoughts: " Still <working>\r\non it " } });
    expect([r.status, r.headers.get("location")]).toEqual([303, "/board/control-room?row=pr-5"]);
    expect(await holds()).toEqual([[me, 5, "Still <working>\non it"]]);
    const t = await pageOf("?row=pr-5"), l = laneOf(t);
    expect(lists(t)).toEqual({ you: ["pr-6"], answered: ["pr-5"], aside: [] });
    expect(l).toContain('For you <span class="cnt some">1</span>');
    expect(l).toMatch(/id="fy-answered" open><summary>Answered, 1<\/summary><details class="fy did k-pull" name="for-you" id="fy-pr-5" open>/);
    expect(l).toContain('<b class="said">Not yet</b><button class="undo" form="undo-pr-5">Undo</button>');
    expect(l).toContain('<blockquote class="exact">Still &lt;working&gt;\non it</blockquote>');
    expect(laneOf(await pageOf())).toContain('id="fy-answered"><summary>');
    expect(await undo(5)).toBe("undone");
    expect(await holds()).toEqual([]);
    expect(lists(await pageOf())).toEqual({ you: ["pr-5", "pr-6"], answered: [], aside: [] });
    // The words are there again
    expect(laneOf(await pageOf())).toContain('maxlength="1000">\nStill &lt;working&gt;\non it</textarea>');
    expect(laneOf(await pageOf())).not.toContain("You said Not yet");
    expect(await undo(5)).toBe("not-same");
    expect(await hold(5)).toBe("held");
    expect(await holds()).toEqual([[me, 5, null]]);
  });
  it("says that nothing waits when all were answered", async () => {
    expect([await hold(5), await hold(6)]).toEqual(["held", "held"]);
    expect(laneOf(await pageOf())).toContain('For you <span class="cnt">0</span></h2><p>Nothing waits for you.</p>');
  });
  it("counts with a coordinator on duty too, and brings the row back to its list", async () => {
    await onDuty();
    expect(lists(await pageOf())).toEqual({ you: [], answered: [], aside: ["pr-5", "pr-6"] });
    await hold(5);
    expect(lists(await pageOf())).toEqual({ you: [], answered: ["pr-5"], aside: ["pr-6"] });
    await undo(5);
    expect(lists(await pageOf()).aside).toEqual(["pr-5", "pr-6"]);
  });
  it("is one maintainer's: another one still has the row", async () => {
    const [ana] = await signedIn("ana", { github: "ana", maint: true });
    await hold(5);
    expect(lists(await pageOf("", ana))).toEqual({ you: ["pr-5", "pr-6"], answered: [], aside: [] });
    // Hers does not touch his
    expect(await hold(5, { thoughts: "Hers" }, { cookie: ana })).toBe("held");
    expect((await holds()).map(h => h[2]).sort()).toEqual(["Hers", null]);
  });
});

describe("the row comes back", () => {
  const again = async waits => { await github([pull(5, waits)]); return laneOf(await pageOf()); };
  it("with each new word of the contributor, and says so with the old words", async () => {
    for (const what of ["review", "answer", "run"]) {
      await run("DELETE FROM pull_holds"); await github([pull(5, [{ what: "review", since: Date.now() - 5 * HOUR, last: Date.now() - 2 * HOUR }])]);
      await hold(5, { thoughts: "Not <done>" });
      // The same word, read again: still held
      expect(await again([{ what: "review", since: Date.now() - 5 * HOUR, last: Date.now() - 2 * HOUR }])).toContain("Answered, 1");
      const l = await again([{ what: "review", since: Date.now() - 5 * HOUR, last: Date.now() - 2 * HOUR }, { what, since: Date.now() - 5 * HOUR, last: Date.now() + 1000 }]);
      expect(l, what).not.toContain("Answered,");
      expect(l).toMatch(/<small>You said Not yet [^<]+ ago\. Something new came since\.<\/small>/);
      expect(l).toContain('<blockquote class="exact">Not &lt;done&gt;</blockquote>');
      expect(l).toContain('For you <span class="cnt some">1</span>');
    }
    // And it can be said again, about the new word
    await github([pull(5, [{ what: "answer", since: Date.now() - 5 * HOUR, last: Date.now() - 1000 }])], Date.now());
    await run("UPDATE pull_holds SET seen = ?", Date.now() - HOUR);
    expect(await hold(5, { thoughts: "Again" })).toBe("held");
    expect(await holds()).toEqual([[me, 5, "Again"]]);
  });
  it("with a word from after the page's read, though it came before the answer", async () => {
    const read = Date.now() - 50000, waits = last => [{ what: "review", since: Date.now() - 5 * HOUR, last }];
    await github([pull(5, waits(Date.now() - 2 * HOUR))], read);
    await hold(5);
    await github([pull(5, waits(read + 20000))]);
    expect(lists(await pageOf()).you).toEqual(["pr-5"]);
    // The Board knows it already and the page did not: read it first
    await run("DELETE FROM pull_holds");
    expect(await hold(5, { seen: String(read) })).toBe("not-same");
  });
  it("after 14 days, and says that", async () => {
    await hold(5);
    await run("UPDATE pull_holds SET at = ?", Date.now() - HOLD_MS + MIN);
    expect(lists(await pageOf()).answered).toEqual(["pr-5"]);
    await run("UPDATE pull_holds SET at = ?", Date.now() - HOLD_MS);
    expect(lists(await pageOf()).you).toContain("pr-5");
    expect(laneOf(await pageOf())).toContain("<small>You said Not yet more than two weeks ago.</small>");
    expect(await hold(5)).toBe("held");
    expect(lists(await pageOf()).answered).toEqual(["pr-5"]);
  });
  it("a read of GitHub kept from before the newest word was told goes by the oldest", async () => {
    const old = { what: "review", since: Date.now() - 5 * HOUR };
    await github([pull(5, [old])]);
    expect(await hold(5)).toBe("held");
    expect(lists(await pageOf()).answered).toEqual(["pr-5"]);
    // The first read after it has the newest one, which the page showed all the same
    await github([pull(5, [{ ...old, last: Date.now() - HOUR }])]);
    expect(lists(await pageOf()).answered).toEqual(["pr-5"]);
  });
});

describe("who may say it, and to what", () => {
  it("a pull request that does not wait, one that is held, an old form and too many words are refused", async () => {
    await github([pull(5, [{ what: "review", since: 1000, last: 1000 }]), pull(7, []), { n: 8, title: "Ours", outside: false }]);
    for (const n of [7, 8, 99]) expect(await hold(n), n).toBe("not-waiting");
    for (const seen of ["", "x", "1.5", "500", String(Date.now() + HOUR)]) expect(await hold(5, { seen }), seen).toBe("not-same");
    expect(await hold(5, { thoughts: "x".repeat(1001) })).toBe("not-long");
    expect(await holds()).toEqual([]);
    const two = await Promise.all(["One", "Two"].map(thoughts => hold(5, { thoughts })));
    expect(two.sort()).toEqual(["held", "not-waiting"]);
  });
  it("only the person's own browser: no grant, token, other site, visitor, developer or player", async () => {
    const seen = String(await readAt()), form = () => new Request("https://zyperos.com/board/control-room/pulls/5/hold", { method: "POST", body: new URLSearchParams({ seen }), headers: { Origin: "https://zyperos.com" } });
    expect((await withContext({ actAs: me, via: "x" }, () => holdPage(form(), env, 5))).status).toBe(404);
    const [dev] = await signedIn("dev", { github: "dev" }), tok = await toolToken(c), { token } = await newMachine(env, me, "Mac");
    for (const [o, status] of [[{ cookie: dev }, 404], [{}, 303], [{ headers: { Authorization: "Bearer " + tok } }, 303], [{ headers: { Authorization: "Bearer " + token } }, 303], [{ cookie: c, headers: { Origin: "https://evil.example" } }, 403]])
      for (const p of ["hold", "hold/undo"]) expect((await call(`/board/control-room/pulls/5/${p}`, { method: "POST", form: { seen }, ...o })).status, JSON.stringify(o)).toBe(status);
    expect(await holds()).toEqual([]);
    await hold(5);
    await withContext({ actAs: me, via: "x" }, () => unholdPage(form(), env, 5));
    expect(await holds()).toHaveLength(1);
    // And no tool names it
    expect(TOOLS.filter(t => t.scope !== "read" && /not.?yet|hold/i.test([t.name, ...Object.keys(t.input.properties)].join())).map(t => t.name)).toEqual([]);
  });
});

describe("the rest of the Control Room", () => {
  const T = Date.UTC(2026, 11, 22, 12);
  const room = (waits, holds, t = T) => line({ now: t, viewer: {}, forYou: null, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [{ n: 0 }], today: {}, planned: [], final: "1.1.2", machines: [], events: [], holds,
    gh: { at: t, merged: [], days: [], releases: [], open: [{ n: 5, title: "Hers", author: "ana", branch: "b", outside: true, created: 1, waits }] } });
  const W = last => [{ what: "review", since: T - 30 * HOUR, last }], H = (o = {}) => ({ person_id: 7, pr: 5, note: null, seen: T - HOUR, at: T - HOUR, ...o });
  it("the alarm leaves out a held one, whoever held it, until a new word or 14 days", () => {
    const tile = (...a) => room(...a).alarms.find(a => a.key === "contributors");
    expect(tile(W(T - 2 * HOUR), [])).toMatchObject({ on: true, level: "bad", f: { reviews: 1, since: T - 30 * HOUR } });
    expect(tile(W(T - 2 * HOUR), [H()])).toMatchObject({ on: false, level: "warn", f: { reviews: 0, since: null } });
    expect(tile(W(T - 2 * HOUR), [H({ pr: 6 })]).on).toBe(true);
    expect(tile(W(T - MIN), [H()]).on).toBe(true);
    expect(tile(W(T - 2 * HOUR), [H({ at: T - HOLD_MS })]).on).toBe(true);
    expect(room(W(T - 2 * HOUR), [H()]).by.prs).toMatchObject({ n: 1, hands: 0, f: { outside: 1, held: 1 } });
    // Two said it, and one of them before the new word
    expect(tile(W(T - MIN), [H(), H({ person_id: 8, seen: T })]).on).toBe(false);
  });
  it("the timer and a report see it too: the alarm goes off and comes back", async () => {
    const on = async () => (await recordAlarms(env)).alarms.find(a => a.key === "contributors").on;
    expect(await on()).toBe(true);
    await hold(5); await hold(6);
    expect(await on()).toBe(false);
    await github([pull(5, [{ what: "review", since: Date.now() - 5 * HOUR, last: Date.now() + 1000 }])]);
    expect(await on()).toBe(true);
  });
  it("the station still counts it and says how many are held; an open page hears of it", async () => {
    const stamp = async () => (await call("/board/control-room/stamp", { cookie: c })).text(), first = await stamp();
    expect(await pageOf()).not.toContain("Not yet: ");
    await hold(5);
    const second = await stamp(), t = await pageOf();
    expect(second).not.toBe(first);
    expect(t).toContain("Drafts: 0. Conflicts: 0. Not yet: 1.");
    expect(t).toContain("waiting for us: 2. In conflict with main: 0. Not yet: 1.");
    await undo(5);
    expect(await stamp()).not.toBe(second);
  });
  it("control_room and coordinator_rows have it as not_yet, for the maintainer who said it", async () => {
    await onDuty(); await hold(5, { thoughts: "Still at it" });
    const tok = await toolToken(c), s = await session(tok), a = (await tool(tok, s.id, "control_room")).data, b = (await tool(tok, s.id, "coordinator_rows")).data;
    expect(a.not_yet).toEqual([{ pr: 5, author: "helper", title: "PR 5", said_at: expect.stringMatching(/^20/), note: "Still at it", until: expect.stringMatching(/^20/) }]);
    expect(Date.parse(a.not_yet[0].until) - Date.parse(a.not_yet[0].said_at)).toBe(HOLD_MS);
    expect(b.not_yet).toEqual(a.not_yet);
    expect(b.rows.map(r => r.id)).toEqual(["pr-6"]);
    expect(a.for_you.map(r => r.id)).not.toContain("pr-5");
    expect(a.contributors_waiting.map(w => [w.pr, w.not_yet])).toEqual([[5, true], [6, undefined]]);
    const [ana] = await signedIn("ana", { github: "ana", maint: true }), t2 = await toolToken(ana), d = (await tool(t2, (await session(t2)).id, "control_room")).data;
    expect([d.not_yet, d.for_you.map(r => r.id).includes("pr-5"), d.contributors_waiting[0].not_yet]).toEqual([[], true, true]);
  });
  it("?kept draws the page from the read that is there, however old", async () => {
    await github([pull(5, [{ what: "review", since: 1000, last: 1000 }])], Date.now() - 10 * MIN);
    const t = await (await call("/board/control-room?kept", { cookie: c, envOver: { GITHUB_TOKEN: "t" } })).text();
    expect(t).toContain("GitHub: read 10 minutes ago.");
  });
  it("the daily run drops those of pull requests that are closed, and old ones; an account takes its own along", async () => {
    await hold(5); await hold(6);
    await github([pull(6, [])]);
    await dropOldHolds(env.DB);
    expect((await holds()).map(h => h[1])).toEqual([6]);
    await run("UPDATE pull_holds SET at = ?", Date.now() - 91 * DAY);
    await dropOldHolds(env.DB);
    expect(await holds()).toEqual([]);
    // With no read of GitHub nothing is known to be closed
    await run("INSERT INTO pull_holds (person_id, pr, seen, at) VALUES (?, 5, ?, ?)", me, Date.now(), Date.now());
    await run("DELETE FROM settings");
    await dropOldHolds(env.DB);
    expect(await holds()).toHaveLength(1);
    await call("/board/me/delete", { method: "POST", cookie: c, form: { confirm: "delete" } });
    expect(await holds()).toEqual([]);
  });
});
