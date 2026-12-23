// The Control Room's For you lane (src/for-you.js, src/pages/for-you.js): each
// source's row, the order, the open row, what is answered on the page, who may
// see it, and the MCP's for_you.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { newMachine } from "../src/machines.js";
import { asksFor } from "../src/for-you.js";
import { line } from "../src/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, HOUR = 60 * MIN, DAY = 24 * HOUR, T = Date.UTC(2026, 11, 22, 12);
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const iso = ms => new Date(ms).toISOString().replace(/\.\d+Z$/, "Z");
const maint = (name = "tarik", login = "tarikbc") => signedIn(name, { github: login, maint: true });
const send = (token, body) => call("/board/machine", { method: "POST", body: JSON.stringify(body), headers: { Authorization: "Bearer " + token } });
const pageOf = async (cookie, q = "") => (await call("/board/control-room" + q, { cookie })).text();
const laneOf = t => t.split('id="for-you"')[1].split("</section>")[0];
const rowOf = (t, id) => laneOf(t).split("<details ").find(x => x.includes(`id="fy-${id}"`)).split("</details>")[0];
const idsOf = t => [...laneOf(t).matchAll(/ id="fy-([\w-]+)"/g)].map(m => m[1]);
const ses = (o = {}, t = T) => ({ session: "s1", host: "local_1", folder: "my-fix", branch: "fix/lamp", title: "Mend the lamp", model: "a-model", app: "Desk", state: "waits", why: "answer",
  since: iso(t - 20 * MIN), seen: iso(t), started: iso(t - HOUR), turns: 3, recap: "The lamp is mended.", ask: "Push it?", answers: ["Push it", "Not now"], blocked: true, background: 0, ...o });
const pull = (n, waits = [], o = {}) => ({ n, title: "PR " + n, branch: "b" + n, author: "helper", outside: true, created: T - DAY, waits, ...o });
const github = (open, t = Date.now()) => run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ at: t - 1000, merged: [], releases: [], days: Array.from({ length: 7 }, () => ({ n: 0 })), open }));

// ---- the rows and their order, from one snapshot
const ME = { id: 7, name: "Tarik C", login: "tarikbc" };
const machine = (sessions, o = {}) => ({ id: 1, person_id: 7, name: "Mac", silent: false, state: { lanes: [], sessions }, ...o });
const snap = (o = {}) => ({ now: T, viewer: ME, forYou: { drafts: [], closes: [], decisions: [] }, items: [], states: new Map(), linked: new Set(), bot: { day: 0, cap: 40 }, drafts: 0, reports: 0, posts: [{ n: 0 }], today: {}, planned: [], final: "1.1.2", gh: null, machines: [], events: [], ...o });
const gh = open => ({ at: T, open, merged: [], days: [], releases: [] });
const rows = o => line(snap(o)).forYou;
const draft = (id, item, ago, o = {}) => ({ id, request_id: item, client: "Claude Code", tool: "comment", args: "{}", created_at: T - ago, ...o });
const item = (id, o = {}) => ({ id, kind: "bug", title: "Item " + id, status: "new", hh: "x", plan: null, created: T - HOUR, updated: T, votes: 0, who: [], prs: [], ...o });
const alarmsWith = (key, note, at = T - MIN) => ({ alarms: new Map([[key, { on_since: T - HOUR, note, note_at: at }]]), notes: [{ key, note, at, step: "release", via: "a-tool" }] });
const train = held_by => ({ name: "Merge trains", kind: "train", running: [], waiting: [{ what: "Train e", who: "gate", since: T - 45 * MIN, prs: [5], held_by }] });

describe("the lane's rows", () => {
  it("a contributor's pull request is one row, with all it waits for, from the oldest", () => {
    const r = rows({ gh: gh([pull(955, [{ what: "run", since: T - HOUR }, { what: "answer", since: T - 3 * DAY }]), pull(8), pull(9, [], { outside: false })]) });
    expect(r).toEqual([{ id: "pr-955", kind: "pull", rank: 0, since: T - 3 * DAY, pr: 955, title: "PR 955", author: "helper", waits: [{ what: "answer", since: T - 3 * DAY }, { what: "run", since: T - HOUR }] }]);
  });
  it("a session that waits is a row on its owner's lane only, and only while it waits", () => {
    const others = machine([ses({ session: "s2" })], { id: 2, person_id: 8 });
    expect(rows({ machines: [machine([ses(), ses({ session: "s3", state: "idle" }), ses({ session: "s4", state: "working" }), ses({ session: "s5", state: "gone", why: "waits" })]), others] }).map(r => [r.id, r.kind, r.rank, r.since])).toEqual([["session-s1", "session", 2, T - 20 * MIN]]);
    expect(rows({ machines: [machine([ses()], { silent: true })] })).toEqual([]);
  });
  it("a session that stopped after a refused step is a row too, and says which step", async () => {
    expect(rows({ machines: [machine([ses({ session: "s6", state: "idle", why: "turn_end", ask: "", answers: [], refused: 2, refused_what: "Deploy it" }), ses({ session: "s7", state: "idle", why: "turn_end", refused: 0 }), ses({ session: "s8", state: "working", why: "turn", refused: 1 })])] }).map(r => r.id)).toEqual(["session-s6"]);
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    expect((await send(token, { lanes: [], sessions: [ses({ state: "idle", why: "turn_end", ask: "", answers: [], refused: 1, refused_what: "Deploy <it>" }, t)] })).status).toBe(200);
    expect(rowOf(await pageOf(c), "session-s1")).toContain('<span class="q">A step was refused: Deploy &lt;it&gt;</span>');
  });
  it("a session's rank: a contributor's when its branch is theirs, the line's when a train waits behind its job", () => {
    const rank = (o, held) => rows({ gh: gh([pull(5, [], { branch: "theirs" })]), machines: [{ ...machine([ses(o)]), state: { lanes: held ? [train(held)] : [], sessions: [ses(o)] } }] })[0].rank;
    expect(rank({})).toBe(2);
    expect(rank({ branch: "theirs" })).toBe(0);
    expect(rank({}, { what: "make", since: T - HOUR, session: "local_1", slots: 3 })).toBe(1);
    expect(rank({ host: "" }, { what: "make", since: T - HOUR, session: "s1", slots: 3 })).toBe(1);
    expect(rank({}, { what: "make", since: T - HOUR, session: "other", slots: 3 })).toBe(2);
  });
  it("drafts are a row for each item, as the drafts page boxes them; a new post is a row of its own", () => {
    const r = rows({ forYou: { drafts: [draft(1, 40, HOUR), draft(2, null, MIN), draft(3, 40, 5 * MIN), draft(4, null, 2 * MIN)], closes: [], decisions: [] } });
    expect(r.map(x => [x.id, x.rank, x.since, x.box.drafts.map(d => d.id)])).toEqual([["item-40", 2, T - HOUR, [1, 3]], ["draft-4", 2, T - 2 * MIN, [4]], ["draft-2", 2, T - MIN, [2]]]);
  });
  it("the posts that wait in To review are one row with their count, less those with a step that waits as a draft", () => {
    const states = new Map([[1, { state: "review", at: T - 2 * HOUR }], [2, { state: "review", at: T - 3 * HOUR }], [3, { state: "bot" }], [4, { state: "reporter" }], [5, { state: "review", at: T - 9 * HOUR }], [6, { state: "review", at: T - HOUR }]]);
    const o = { items: [1, 2, 3, 4, 5, 6].map(id => item(id)), states, forYou: { drafts: [draft(1, 5, MIN, { tool: "accept" }), draft(2, 6, MIN)], closes: [], decisions: [] } };
    expect(rows(o).find(r => r.kind === "posts")).toEqual({ id: "posts", kind: "posts", rank: 2, since: T - 3 * HOUR, n: 3 });
    expect(rows({ ...o, items: [item(3), item(4), item(5)] }).some(r => r.kind === "posts")).toBe(false);
  });
  it("a reporter's ask to close is a row", () => {
    const c = { id: 261, kind: "bug", title: "Lamp", close_ask: "works", close_ask_note: null, close_ask_at: T - HOUR, name: "sami" };
    expect(rows({ forYou: { drafts: [], closes: [c], decisions: [] } })).toEqual([{ id: "close-261", kind: "close", rank: 2, since: T - HOUR, ask: c }]);
  });
  it("an alarm is a row while it is on and its last note asks this maintainer by name", () => {
    const conflicts = Array.from({ length: 5 }, (_, i) => pull(i + 1, [], { outside: false, mergeable: "CONFLICTING" }));
    const of = (note, open = conflicts) => rows({ gh: gh(open), ...alarmsWith("conflicts", note) });
    expect(of("needs Tarik: close the two old ones?")).toMatchObject([{ id: "alarm-conflicts", kind: "alarm", rank: 2, since: T - MIN, says: "close the two old ones?", by: "a-tool" }]);
    expect(of("It needs Tarik: soon")).toEqual([]);
    expect(of("I look at it")).toEqual([]);
    expect(of("needs Tarik: close them?", [])).toEqual([]);
  });
  it("an alarm's rank: contributors is a contributor, one with a red lamp's limit holds the line", () => {
    const m = machine([]); m.state = { lanes: [{ ...train(null), waiting: [{ what: "Train e", since: T - 3 * HOUR, prs: [5] }] }], gauges: { disk_free_gb: 20 } };
    expect(rows({ machines: [m], ...alarmsWith("held", "needs Tarik: stop it?") })[0]).toMatchObject({ id: "alarm-held", rank: 1 });
    expect(rows({ machines: [m], ...alarmsWith("disk", "needs Tarik: delete them?") })[0]).toMatchObject({ id: "alarm-disk", rank: 2 });
    expect(rows({ gh: gh([pull(955, [{ what: "run", since: T - DAY }])]), ...alarmsWith("contributors", "needs Tarik: approve the run?") }).map(r => [r.id, r.rank])).toEqual([["pr-955", 0], ["alarm-contributors", 0]]);
  });
  it("whom a note asks", () => {
    const me = { name: "Tarik C", login: "tbc" };
    for (const [note, says] of [["needs Tarik: merge it?", "merge it?"], ["Needs tarik, merge it?", "merge it?"], ["needs Tarik to merge it", "to merge it"], ["needs tbc: merge it?", "merge it?"], ["needs Tarik's yes: merge it", "needs Tarik's yes: merge it"], ["needs Tarik", "needs Tarik"],
      ["needs Tariko: merge it?", ""], ["needs Ana: merge it?", ""], ["needs a new build", ""], ["", ""], [null, ""]]) expect(asksFor(note, me), String(note)).toBe(says);
    expect(asksFor("needs : x", { name: "", login: null })).toBe("");
  });
  it("a contributor is first, then what holds the line, then the rest, the oldest first in each", () => {
    const m = machine([ses({ session: "old", host: "x", since: iso(T - 5 * DAY) }), ses({ session: "holds" })]);
    m.state.lanes = [{ ...train({ what: "make", since: T - HOUR, session: "local_1", slots: 3 }), waiting: [{ what: "Train e", since: T - 3 * HOUR, prs: [5], held_by: { what: "make", since: T - HOUR, session: "local_1", slots: 3 } }] }];
    const r = rows({ gh: gh([pull(1, [{ what: "review", since: T - HOUR }]), pull(2, [{ what: "review", since: T - 2 * HOUR }])]), machines: [m], ...alarmsWith("held", "needs Tarik: stop it?", T - 2 * MIN),
      forYou: { drafts: [draft(1, 40, 6 * DAY)], closes: [{ id: 3, kind: "bug", title: "x", close_ask: "works", close_ask_at: T - DAY, name: "a" }], decisions: [] } });
    expect(r.map(x => x.id)).toEqual(["pr-2", "pr-1", "session-holds", "alarm-held", "item-40", "session-old", "close-3"]);
  });
  it("with no viewer (the timer, a machine's report) there is no lane", () => {
    expect(line(snap({ viewer: {}, forYou: null, gh: gh([pull(1, [{ what: "review", since: T }])]) })).forYou).toEqual([]);
  });
});

// Rows of every kind, for one maintainer
async function everyKind() {
  const t = Date.now(), [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), tok = await toolToken(c), s = await session(tok);
  await github([pull(955, [{ what: "answer", since: t - 3 * DAY }, { what: "run", since: t - HOUR }], { title: "Cable <serial>" })]);
  await send(token, { lanes: [], sessions: [ses({ title: "Mend <the> lamp", ask: "Push <it>?" }, t)] });
  const id = await request({ status: "accepted", title: "Sound <crackles>" });
  await tool(tok, s.id, "comment", { id, body: "Which game, <friend>?" });
  await request({ title: "New one" });
  const [, sami] = await signedIn("sami"), shared = await request({ status: "accepted", title: "Old bug", kind: "bug", person_id: sami });
  await run("UPDATE requests SET close_ask = 'works', close_ask_note = 'Fine since rc.3', close_ask_at = ? WHERE id = ?", t - HOUR, shared);
  await tool(tok, s.id, "take_alarm", { key: "contributors", note: "Looking" });
  await tool(tok, s.id, "release_alarm", { key: "contributors", note: "needs Tarik: approve the run of 955?" });
  return { c, me, tok, sid: s.id, id, shared, token };
}

describe("the lane on the page", () => {
  it("is the first thing on it, with the count and one closed row for each", async () => {
    const { c, id, shared } = await everyKind(), t = await pageOf(c);
    expect(t).toMatch(/<h1 class="sr">Control Room<\/h1>\s*<section class="foryou" id="for-you"><div class="fyh"><h2>For you <span class="cnt some">6<\/span><\/h2><p>Each one waits for your answer. Contributors come first.<\/p>/);
    expect(t.indexOf('id="for-you"')).toBeLessThan(t.indexOf('class="crtop"'));
    expect(idsOf(t)).toEqual(["pr-955", "alarm-contributors", `close-${shared}`, "session-s1", expect.stringMatching(/^(posts|item-\d+)$/), expect.stringMatching(/^(posts|item-\d+)$/)]);
    expect(idsOf(t)).toContain(`item-${id}`);
    // One open at a time, with no script: they share a name
    expect(laneOf(t).match(/<details class="fy k-\w+" name="for-you" /g)).toHaveLength(6);
    expect(laneOf(t)).not.toContain('" open>');
  });
  it("?row= opens that row; another value opens none", async () => {
    const { c } = await everyKind();
    expect(laneOf(await pageOf(c, "?row=pr-955")).match(/id="fy-([\w-]+)" open>/g)).toEqual(['id="fy-pr-955" open>']);
    expect(laneOf(await pageOf(c, "?row=%22%3E%3Cb%3E"))).not.toContain('" open>');
  });
  it("a contributor's row says who, since when and what for, and opens GitHub", async () => {
    const r = rowOf(await pageOf((await everyKind()).c), "pr-955");
    expect(r).toContain('<span class="who">helper<small>waits 3 days</small></span><span class="q">Pull request #955 waits for: an answer, a run to approve<small>Cable &lt;serial&gt;</small></span>');
    expect(r).toContain('<span class="tg contributor">Contributor</span><span class="tg">GitHub</span>');
    expect(r).toContain('<a class="btn pri" href="https://github.com/tarikbc/ZyperOS/pull/955">Open on GitHub</a>');
    expect(r).not.toMatch(/<form|<button/);
  });
  it("a session's question shows its facts and is answered in its session: nothing to press", async () => {
    const r = rowOf(await pageOf((await everyKind()).c), "session-s1");
    expect(r).toContain('<span class="q">Push &lt;it&gt;?</span>');
    expect(r).toContain('<span class="tg">In a session</span><span class="by">from Desk</span>');
    for (const [a, b] of [["Its last words", "The lamp is mended."], ["Answers it offers", "Push it · Not now"], ["Can it wait?", "No, its work stops until you answer."], ["Branch", "fix/lamp"]]) expect(r).toContain(`<dt>${a}</dt><dd>${b}</dd>`);
    expect(r).toContain('<p class="lv">Answer it in its session: Mend &lt;the&gt; lamp, in Desk.</p>');
    expect(r).not.toMatch(/<form|<button|class="btn/);
  });
  it("a session with no words of its own still says what it waits for", async () => {
    const [c, me] = await maint(), { token } = await newMachine(env, me, "Mac"), t = Date.now();
    await send(token, { lanes: [], sessions: [ses({ why: "permission", ask: "", answers: [], title: "", app: "", recap: "", branch: "", blocked: false }, t)] });
    const r = rowOf(await pageOf(c), "session-s1");
    expect(r).toContain('<span class="q">It asks for a permission.</span>');
    expect(r).toContain("<dd>Yes, the session says so.</dd>");
    expect(r).toContain("Answer it in its session: my-fix.");
  });
  it("a draft's row has its words once, in their edit box, with the drafts page's own answers", async () => {
    const { c, id } = await everyKind(), r = rowOf(await pageOf(c), `item-${id}`), d = await env.DB.prepare("SELECT id FROM mcp_drafts").first();
    expect(r).toContain(`<span class="who">Item #${id}<small>`);
    expect(r).toContain('<span class="q">Comment<small>Sound &lt;crackles&gt;</small></span>');
    expect(r).toContain('<form method="post" action="/board/inbox/sessions" class="stack drafts">\n<input type="hidden" name="back" value="control-room">');
    expect(r.split("Which game, &lt;friend&gt;?")).toHaveLength(2);
    expect(r).toContain(`name="action" value="approve:${d.id}">Approve</button>`);
    expect(r).toContain(`name="action" value="drop:${d.id}">Drop</button>`);
  });
  it("approve and drop on the row run as on the drafts page, come back here, and the row goes with its source", async () => {
    const { c, id, tok, sid } = await everyKind(), first = await env.DB.prepare("SELECT id FROM mcp_drafts").first();
    const answer = form => call("/board/inbox/sessions", { method: "POST", cookie: c, form: { back: "control-room", ...form } });
    let r = await answer({ action: `approve:${first.id}`, [`body:${first.id}`]: "Which core?" });
    expect([r.status, r.headers.get("location")]).toEqual([303, "/board/control-room"]);
    expect((await env.DB.prepare("SELECT body FROM comments").first()).body).toBe("Which core?");
    expect(idsOf(await pageOf(c))).not.toContain(`item-${id}`);
    const { data } = await tool(tok, sid, "comment", { id, body: "Never mind" });
    r = await answer({ action: `drop:${data.draft}` });
    expect(r.headers.get("location")).toBe("/board/control-room");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM comments").first()).n).toBe(1);
    expect(idsOf(await pageOf(c))).not.toContain(`item-${id}`);
  });
  it("a draft that could not run stays, and its row says why", async () => {
    const { c, id } = await everyKind(), d = await env.DB.prepare("SELECT id FROM mcp_drafts").first();
    await run("UPDATE requests SET status = 'hidden' WHERE id = ?", id);
    const r = await call("/board/inbox/sessions", { method: "POST", cookie: c, form: { back: "control-room", action: `approve:${d.id}` }, headers: { "x-zb-async": "1" } });
    expect(await r.json()).toEqual({ ok: "not-done", to: "/board/control-room" });
    expect(rowOf(await pageOf(c), `item-${id}`)).toContain('<p class="small warn">Last try: ');
  });
  it("the page's script posts to the form's own address, which a button named action hides", async () => {
    const js = await (await call("/board/board.js")).text();
    expect(js).toContain('fetch(f.getAttribute("action"), { method: "POST", body, headers: { "x-zb-async": "1" } })');
  });
  it("the posts' row opens To review", async () => {
    const r = rowOf(await pageOf((await everyKind()).c), "posts");
    expect(r).toContain('<span class="who">1 new post<small>');
    expect(r).toContain("Review the posts that ZyperBot could not decide");
    expect(r).toContain('<a class="btn pri" href="/board/inbox">Open To review</a>');
  });
  it("a close ask says who and why, and is decided on the row", async () => {
    const { c, shared } = await everyKind(), r = rowOf(await pageOf(c), `close-${shared}`);
    expect(r).toContain(`<span class="who">sami<small>waits 1 hour</small></span><span class="q">Asks to close #${shared}<small>Old bug</small></span>`);
    expect(r).toContain("<dt>Why</dt><dd>it works now</dd>");
    expect(r).toContain("<dt>Note</dt><dd>Fine since rc.3</dd>");
    expect(r.match(/name="decide" value="(\w+)"/g)).toEqual(['name="decide" value="close"', 'name="decide" value="keep"']);
    const a = await call(`/board/${shared}/close-ask`, { method: "POST", cookie: c, form: { back: "control-room", decide: "keep" } });
    expect(a.headers.get("location")).toBe("/board/control-room");
    expect(idsOf(await pageOf(c))).not.toContain(`close-${shared}`);
    // From the item's own page it goes back there, as before
    await run("UPDATE requests SET close_ask = 'works', close_ask_at = 1 WHERE id = ?", shared);
    expect((await call(`/board/${shared}/close-ask`, { method: "POST", cookie: c, form: { decide: "close" } })).headers.get("location")).toBe(`/board/${shared}`);
  });
  it("an alarm's row has the decision and leads to its tile", async () => {
    const t = await pageOf((await everyKind()).c), r = rowOf(t, "alarm-contributors");
    expect(r).toContain('<span class="who">Contributors wait<small>');
    expect(r).toContain('<span class="q">Approve the run of 955?</span>');
    expect(r).toContain('<a class="btn pri" href="#al-contributors">Open the alarm</a>');
    expect(t).toContain('<a id="al-contributors" class="al on bad"');
  });
  it("is one short row when nothing waits, and does not say so for a source that gave nothing", async () => {
    const [c, me] = await maint();
    expect(laneOf(await pageOf(c))).toMatch(/For you <span class="cnt">0<\/span><\/h2><p> <span class="gap">GitHub did not answer yet\.<\/span><\/p><\/div>\s*$/);
    await github([]);
    expect(laneOf(await pageOf(c))).toContain("<p>Nothing waits for you.</p>");
    const { id } = await newMachine(env, me, "My <Mac>");
    await run("UPDATE machines SET seen_at = 1 WHERE id = ?", id);
    expect(laneOf(await pageOf(c))).toContain('<p> <span class="gap">My &lt;Mac&gt; is silent, so its sessions are not here.</span></p>');
  });
  it("on a phone a row is one column, before anything else on the page", async () => {
    const css = await (await call("/board/board.css")).text(), phone = css.slice(css.indexOf("@media (max-width: 760px) {\n  .foryou"));
    expect(phone).toMatch(/^@media \(max-width: 760px\) \{\n  \.foryou \{[^}]+\}\n  \.fy > summary \{ grid-template-columns: minmax\(0, 1fr\); \}/);
    expect(await pageOf((await everyKind()).c)).toMatch(/<div class="cr" id="cr" data-stamp="[^"]*"><h1 class="sr">[^<]+<\/h1>\s*<section class="foryou"/);
  });
});

describe("who gets it", () => {
  it("a signed-out visitor, a player and a developer get nothing of it", async () => {
    const { shared } = await everyKind(), [dev] = await signedIn("dev", { github: "dev" }), [player] = await signedIn("player");
    for (const cookie of [undefined, dev, player]) {
      const r = await call("/board/control-room?row=pr-955", { cookie });
      expect(r.status).toBe(404);
      const t = await r.text();
      for (const x of ["for-you", "For you", "Push &lt;it&gt;", "Which game", "pprove the run"]) expect(t, x).not.toContain(x);
      expect((await call(`/board/${shared}/close-ask`, { method: "POST", cookie, form: { back: "control-room", decide: "close" } })).status).toBe(404);
    }
    const tok = await toolToken(dev), s = await session(tok);
    expect((await tool(tok, s.id, "control_room")).error).toBeTruthy();
  });
  it("another maintainer has their own: not my drafts, my sessions or a note that asks me", async () => {
    const { shared } = await everyKind(), [other] = await maint("ana", "ana");
    expect(idsOf(await pageOf(other))).toEqual(["pr-955", `close-${shared}`, "posts"]);
  });
});

describe("control_room", () => {
  it("has the same rows in the same order, as for_you", async () => {
    const { c, tok, sid, id, shared } = await everyKind(), { data } = await tool(tok, sid, "control_room"), by = Object.fromEntries(data.for_you.map(r => [r.id, r]));
    expect(data.for_you.map(r => r.id)).toEqual(idsOf(await pageOf(c)));
    expect(by["pr-955"]).toMatchObject({ kind: "pull", rank: "contributor", who: "helper", question: "Pull request #955 waits for: an answer, a run to approve", about: "Cable <serial>", from: null, level: null, answered_in: "github", pr: 955, url: "/board/control-room?row=pr-955" });
    expect(Date.now() - Date.parse(by["pr-955"].since)).toBeGreaterThan(3 * DAY - MIN);
    expect(by["session-s1"]).toMatchObject({ kind: "session", rank: "rest", who: "Mend <the> lamp", question: "Push <it>?", from: "Desk", level: 3, answered_in: "session", session: "local_1", answers: ["Push it", "Not now"], blocked: true });
    expect(by[`item-${id}`]).toMatchObject({ kind: "draft", level: 1, answered_in: "page", item: id, drafts: [expect.any(Number)], facts: [{ label: "Comment", value: "Text: Which game, <friend>?" }] });
    expect(by.posts).toMatchObject({ level: 1, answered_in: "review", posts: 1 });
    expect(by[`close-${shared}`]).toMatchObject({ level: 1, answered_in: "page", item: shared, who: "sami" });
    expect(by["alarm-contributors"]).toMatchObject({ rank: "contributor", answered_in: "alarm", alarm: "contributors", question: "Approve the run of 955?" });
  });
  it("its description says to read it before a question", async () => {
    const { TOOLS } = await import("../src/mcp/tools.js");
    expect(TOOLS.find(t => t.name === "control_room").description).toContain("Read for_you before you ask this maintainer anything");
  });
});
