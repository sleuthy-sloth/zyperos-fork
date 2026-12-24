// The Control Room (src/control-room.js, src/machines.js, src/pages/control-room.js):
// a machine's report and its token, GitHub's kept read, the line's stages,
// lamps, limits and alarms, the page and who may see it, and the MCP's tool.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { checkPayload, newMachine, tokenHash, machinesNow, LIMITS, SILENT_MS } from "../src/machines.js";
import { githubState } from "../src/github.js";
import { line, snapshot, stageOf, nextVersion, endOf, STATION_IDS } from "../src/control-room.js";
import { relBlocks } from "../src/pages/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const MIN = 60000, DAY = 86400000, T = Date.UTC(2026, 11, 22, 12);
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const maint = (name = "tarik", login = "tarikbc") => signedIn(name, { github: login, maint: true });
const job = (o = {}) => ({ what: "make preflight", who: "app-shelf", since: T - 10 * MIN, ...o });
const report = (o = {}) => ({ lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [job({ slots: 3 })], waiting: [job({ who: "gate-main", since: T - 30 * MIN })] }], ...o });
const send = (token, body, headers = {}) => call("/board/machine", { method: "POST", body: typeof body === "string" ? body : JSON.stringify(body), headers: { Authorization: "Bearer " + token, ...headers } });

describe("a machine's report", () => {
  it("a maintainer makes a machine and sees its token once; only its hash is kept", async () => {
    const [c, id] = await maint();
    const r = await call("/board/control-room/machines", { method: "POST", form: { name: "  Studio  Mac " }, cookie: c });
    expect(r.status).toBe(200);
    expect(r.headers.get("cache-control")).toBe("no-store");
    const token = (await r.text()).match(/<code>(zbm_[\w-]{43})<\/code>/)[1];
    const row = await env.DB.prepare("SELECT * FROM machines").first();
    expect(row).toMatchObject({ person_id: id, name: "Studio Mac", token_hash: await tokenHash(token), state: null, seen_at: null });
    expect(JSON.stringify(row)).not.toContain(token);
  });
  it("is for maintainers: a developer, a moderator and a signed-out person get no token", async () => {
    const [dev] = await signedIn("dev", { github: "dev" });
    const [mod, mid] = await signedIn("mod");
    await run("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?", Date.now(), mid);
    for (const cookie of [dev, mod, undefined]) expect((await call("/board/control-room/machines", { method: "POST", form: { name: "x" }, cookie })).status).toBe(404);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM machines").first()).n).toBe(0);
  });
  it("a person has five machines at most, and a machine needs a name", async () => {
    const [c, id] = await maint();
    expect((await call("/board/control-room/machines", { method: "POST", form: { name: "  " }, cookie: c })).headers.get("set-cookie")).toContain("zb_ok=machine-name");
    for (let i = 0; i < LIMITS.machines; i++) await newMachine(env, id, "m" + i);
    const r = await call("/board/control-room/machines", { method: "POST", form: { name: "one more" }, cookie: c });
    expect(r.status).toBe(303);
    expect(r.headers.get("set-cookie")).toContain("zb_ok=machine-max");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM machines").first()).n).toBe(LIMITS.machines);
  });
  it("is kept with its time, from any origin, with the machine's token as the proof", async () => {
    const [, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    const body = report({ lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: [{ what: "make check", who: "x", since: Date.now() - MIN, extra: "dropped" }] }], gauges: { disk_free_gb: 211.6, folders: 40 }, unknown: 1 });
    const r = await send(token, body, { Origin: "https://elsewhere.example" });
    expect(r.status).toBe(200);
    expect((await r.json()).ok).toBe(true);
    const [m] = await machinesNow(env);
    expect(m).toMatchObject({ name: "Mac", owner: "tarik", silent: false });
    expect(Date.now() - m.seen_at).toBeLessThan(5000);
    // Only the fields the Board knows are kept
    expect(m.state.lanes[0].waiting[0]).toEqual({ what: "make check", who: "x", since: body.lanes[0].waiting[0].since, slots: 1 });
    expect(m.state.gauges).toEqual({ disk_free_gb: 212, folders: 40 });
    expect(m.state.unknown).toBeUndefined();
  });
  it("is refused without a known token: none, a wrong one, a removed machine's, a lost role's", async () => {
    const [c, id] = await maint();
    const { token, id: mid } = await newMachine(env, id, "Mac");
    expect((await call("/board/machine", { method: "POST", body: "{}" })).status).toBe(401);
    expect((await send("zbm_" + "a".repeat(43), report())).status).toBe(401);
    expect((await send(token.slice(4), report())).status).toBe(401);
    // The owner is no maintainer any more
    await run("UPDATE role_cache SET role = 'dev'");
    expect((await send(token, report())).status).toBe(401);
    expect(await machinesNow(env)).toEqual([]);
    await run("UPDATE role_cache SET role = 'maint'");
    const gone = await call(`/board/control-room/machines/${mid}/remove`, { method: "POST", cookie: c });
    expect(gone.headers.get("set-cookie")).toContain("zb_ok=machine-removed");
    expect((await send(token, report())).status).toBe(401);
  });
  it("a maintainer removes a machine, their own or another's; nobody else does", async () => {
    const [, id] = await maint();
    const { id: mid } = await newMachine(env, id, "Mac");
    const [dev] = await signedIn("dev", { github: "dev" });
    for (const cookie of [dev, undefined]) expect((await call(`/board/control-room/machines/${mid}/remove`, { method: "POST", cookie })).status).toBe(404);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM machines").first()).n).toBe(1);
    const [other] = await maint("ana", "ana");
    expect((await call(`/board/control-room/machines/${mid}/remove`, { method: "POST", cookie: other })).headers.get("set-cookie")).toContain("zb_ok=machine-removed");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM machines").first()).n).toBe(0);
    expect((await call(`/board/control-room/machines/${mid}/remove`, { method: "POST", cookie: other })).status).toBe(404);
  });
  it("stops with its owner's access: blocked, or a role GitHub no longer gives", async () => {
    const [, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    expect((await send(token, { lanes: [] })).status).toBe(200);
    await run("UPDATE people SET blocked = 1 WHERE id = ?", id);
    expect((await send(token, { lanes: [] })).status).toBe(401);
    expect(await machinesNow(env)).toEqual([]);
    await run("UPDATE people SET blocked = 0 WHERE id = ?", id);
    // The role was last asked two days ago: it is asked again, and GitHub says read only
    await run("UPDATE role_cache SET checked_at = ?", Date.now() - 2 * DAY);
    const asked = [];
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => { asked.push(String(url)); return Response.json({ permission: "read" }); });
    const r = await call("/board/machine", { method: "POST", body: JSON.stringify({ lanes: [] }), headers: { Authorization: "Bearer " + token }, envOver: { GITHUB_TOKEN: "t" } });
    expect(r.status).toBe(401);
    expect(asked.some(u => u.includes("/collaborators/"))).toBe(true);
    expect((await env.DB.prepare("SELECT role FROM role_cache").first()).role).not.toBe("maint");
  });
  it("past a limit, or of the wrong shape, is refused whole and the kept report stays", async () => {
    const [, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    const now = Date.now(), ok = { lanes: [{ name: "Build slots", kind: "build", running: [], waiting: [{ what: "first", who: "a", since: now - MIN }] }] };
    expect((await send(token, ok)).status).toBe(200);
    const kept = (await env.DB.prepare("SELECT state, seen_at FROM machines").first());
    const rows = n => Array.from({ length: n }, (_, i) => ({ what: "job " + i, who: "w", since: now - MIN }));
    const bad = [
      [{ lanes: [{ name: "L", waiting: rows(LIMITS.rows + 1) }] }, /at most 100 rows a lane/],
      [{ lanes: Array.from({ length: LIMITS.lanes + 1 }, (_, i) => ({ name: "L" + i })) }, /at most 8 lanes/],
      [{ lanes: [{ name: "x".repeat(LIMITS.text + 1) }] }, /name/],
      [{ lanes: [{ name: "L", waiting: [{ what: "w".repeat(LIMITS.text + 1), since: now }] }] }, /what/],
      [{ lanes: [{ name: "L", waiting: [{ what: "w", since: now + DAY }] }] }, /since/],
      [{ lanes: [{ name: "L", waiting: [{ what: "w", since: "yesterday" }] }] }, /since/],
      [{ lanes: [{ name: "L", slots: -1 }] }, /slots/],
      [{ lanes: [{ name: "L", slots: 65 }] }, /64 at most/],
      [{ lanes: [{ name: "L", free: 1e9 }] }, /64 at most/],
      [{ lanes: [{ name: "L", waiting_total: 1e9 }] }, /waiting_total/],
      [{ lanes: [], gates: [{ at: now, ok: true, prs: 1e9 }] }, /gate/],
      [{ lanes: [], gauges: { folders: 1e9 } }, /folders/],
      [{ lanes: [], gauges: { disk_free_gb: 1e12 } }, /disk_free_gb/],
      [{ lanes: [{ name: "L", running: [["what", "who"]] }] }, /a row is an object/],
      [{ lanes: [{ name: "L", kind: "rocket" }] }, /kind/],
      [{ lanes: [{ name: "L", waiting: [{ what: "w", since: now, prs: rows(31).map((_, i) => i + 1) }] }] }, /prs/],
      [{ lanes: [{ name: "L", waiting: rows(2), waiting_total: 1 }] }, /waiting_total/],
      [{ lanes: [], gates: Array.from({ length: LIMITS.gates + 1 }, () => ({ at: now, ok: true })) }, /gates/],
      [{ lanes: [], gates: [{ at: now, ok: "yes" }] }, /gate/],
      [{ lanes: [], flaky: [{ check: "check-x", n: -1 }] }, /flaky/],
      [{ lanes: [], gauges: { disk_free_gb: "much" } }, /disk_free_gb/],
      [{ lanes: "none" }, /lanes/],
      [[1, 2], /a report is an object/],
    ];
    for (const [body, why] of bad) expect(checkPayload(body, now).error, JSON.stringify(body).slice(0, 80)).toMatch(why);
    const r = await send(token, bad[0][0]);
    expect(r.status).toBe(400);
    expect((await r.json()).error).toMatch(/100 rows/);
    expect((await send(token, "{not json")).status).toBe(400);
    expect((await send(token, JSON.stringify({ lanes: [], pad: "x".repeat(LIMITS.bytes) }))).status).toBe(413);
    expect(await env.DB.prepare("SELECT state, seen_at FROM machines").first()).toEqual(kept);
  });
  it("comes once a minute, or in 10 seconds when a job starts or ends: the eleventh in a minute is refused", async () => {
    const [, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    vi.spyOn(Date, "now").mockReturnValue(Math.floor(Date.now() / MIN) * MIN + 1000);
    const body = { lanes: [] };
    for (let i = 0; i < 10; i++) expect((await send(token, body)).status).toBe(200);
    expect((await send(token, body)).status).toBe(429);
  });
  it("moves no kept page: a visitor's cached Board is not made old each minute", async () => {
    const [, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    await call("/board/machine", { method: "POST", body: JSON.stringify({ lanes: [] }), headers: { Authorization: "Bearer " + token }, envOver: { PAGE_CACHE_SECONDS: "60" } });
    expect(await env.DB.prepare("SELECT value FROM settings WHERE key = 'page_v'").first()).toBeNull();
  });
  it("is silent after five minutes, and an account deleted takes its machines with it", async () => {
    const [c, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    await send(token, { lanes: [] });
    const seen = (await machinesNow(env))[0].seen_at;
    expect((await machinesNow(env, seen + SILENT_MS))[0].silent).toBe(false);
    expect((await machinesNow(env, seen + SILENT_MS + 1))[0].silent).toBe(true);
    await call("/board/me/delete", { method: "POST", form: { confirm: "delete" }, cookie: c });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM machines").first()).n).toBe(0);
  });
});

// GitHub's GraphQL answer, as small as the read needs
const pull = (n, o = {}) => ({ number: n, title: "PR " + n, isDraft: false, mergeable: "MERGEABLE", createdAt: "2026-12-20T10:00:00Z", updatedAt: "2026-12-22T10:00:00Z", authorAssociation: "OWNER", headRefName: "b" + n,
  author: { login: "tarikbc", __typename: "User" }, commits: { nodes: [{ commit: { statusCheckRollup: { state: "SUCCESS" } } }] }, ...o });
const answer = (open, o = {}) => ({ data: { repository: { open: { pageInfo: { hasNextPage: false, endCursor: null }, nodes: open },
  merged: { nodes: [{ number: 900, title: "Merged one", createdAt: "2026-12-22T01:00:00Z", mergedAt: "2026-12-22T07:00:00Z" }, { number: 899, title: "Older", createdAt: "2026-12-20T00:00:00Z", mergedAt: "2026-12-21T12:00:00Z" }] },
  releases: { nodes: [{ tagName: "v1.1.2", isPrerelease: false, isDraft: false, publishedAt: "2026-12-18T21:14:48Z" }, { tagName: "test/v1.1.2-clones.2", isPrerelease: true, isDraft: false, publishedAt: "2026-12-22T15:00:00Z" },
    { tagName: "test/v1.1.2-clones.1", isPrerelease: true, isDraft: false, publishedAt: "2026-12-21T15:00:00Z" }, { tagName: "v1.1.3-rc.1", isPrerelease: true, isDraft: true, publishedAt: null }] } },
  // The first page of the merges, of two
  out: { pageInfo: { hasNextPage: true, endCursor: "c" }, nodes: ["2026-12-22T02:35:00Z", "2026-12-15T02:35:00Z"].map(mergedAt => ({ mergedAt })) }, ...o } });
function github(open, { fail = false } = {}) {
  const calls = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    calls.push(String(url));
    if (fail) throw new Error("GitHub is down");
    if (String(url).endsWith("/graphql")) return Response.json(init.body.includes("after: ") ? { data: { repository: { id: "r" }, out: { pageInfo: { hasNextPage: false }, nodes: [{ mergedAt: "2026-12-21T23:00:00Z" }] } } } : init.body.includes("timelineItems") ? { data: { repository: Object.fromEntries(open.map(p => ["p" + p.number, p])) } } : answer(open));
    if (String(url).includes("/actions/runs")) return Response.json({ total_count: String(url).includes("in_progress") ? 11 : 4 });
    return new Response("?", { status: 404 });
  });
  return calls;
}

describe("GitHub's read", () => {
  const E = () => ({ ...env, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS" });
  it("is one read, shaped for the line, and kept for a minute", async () => {
    const calls = github([pull(1), pull(2, { isDraft: true, mergeable: "CONFLICTING", authorAssociation: "CONTRIBUTOR", author: { login: "ana", __typename: "User" }, commits: { nodes: [{ commit: { statusCheckRollup: { state: "FAILURE" } } }] } }),
      pull(3, { authorAssociation: "NONE", author: { login: "dependabot", __typename: "Bot" }, commits: { nodes: [{ commit: { statusCheckRollup: null } }] } }), pull(4, { commits: { nodes: [{ commit: { statusCheckRollup: { state: "PENDING" } } }] } })]);
    const g = await githubState(E(), T);
    expect(g).toMatchObject({ at: T, failed: false, runs: { running: 11, queued: 4 } });
    expect(g.open.map(p => [p.n, p.draft, p.mergeable, p.ci, p.outside, p.bot, p.author])).toEqual([[1, false, "MERGEABLE", "green", false, false, "tarikbc"], [2, true, "CONFLICTING", "red", true, false, "ana"],
      [3, false, "MERGEABLE", null, false, true, "dependabot"], [4, false, "MERGEABLE", "running", false, false, "tarikbc"]]);
    // Each merge's time, of eight days of UTC, so the seven of any zone are in it
    expect(g.out.map(x => new Date(x).toISOString().slice(5, 16))).toEqual(["12-22T02:35", "12-15T02:35", "12-21T23:00"]);
    expect(g.merged[0]).toEqual({ n: 900, title: "Merged one", created: Date.parse("2026-12-22T01:00:00Z"), merged: Date.parse("2026-12-22T07:00:00Z") });
    // A draft release is not out
    expect(g.releases.map(r => r.tag)).toEqual(["v1.1.2", "test/v1.1.2-clones.2", "test/v1.1.2-clones.1"]);
    // One more for the second page of the merges, and one for what was said on the contributor's
    expect(calls.filter(u => u.endsWith("/graphql"))).toHaveLength(3);
    const n = calls.length;
    expect((await githubState(E(), T + 59000)).at).toBe(T);
    expect(calls).toHaveLength(n);
  });
  it("asks for the merges of the days that the last read did not have whole, and keeps the others", async () => {
    const asked = [], at = s => Date.parse(s), found = [];
    vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
      if (!String(url).endsWith("/graphql")) return Response.json({ total_count: 0 });
      if (found[0] === "fail") throw new Error("GitHub is down");
      asked.push(init.body.match(/merged:>=([\d-]+)/)[1]);
      return Response.json({ data: { ...answer([]).data, out: { pageInfo: { hasNextPage: false }, nodes: found.map(mergedAt => ({ mergedAt })) } } });
    });
    const read = async (now, ...merges) => { found.splice(0, found.length, ...merges); return (await githubState(E(), at(now))).out.map(x => new Date(x).toISOString().slice(5, 16)); };
    expect(await read("2026-12-22T12:00:00Z", "2026-12-15T09:00:00Z", "2026-12-21T10:00:00Z", "2026-12-22T11:00:00Z")).toEqual(["12-15T09:00", "12-21T10:00", "12-22T11:00"]);
    // The same day: its own merges only, each once
    expect(await read("2026-12-22T12:02:00Z", "2026-12-22T11:00:00Z", "2026-12-22T12:01:00Z")).toEqual(["12-15T09:00", "12-21T10:00", "12-22T11:00", "12-22T12:01"]);
    // The first of the next day asks for both: the last read had the 22nd to 12:02 only. The 15th is no day of any zone's week now
    expect(await read("2026-12-23T00:10:00Z", "2026-12-22T11:00:00Z", "2026-12-22T12:01:00Z", "2026-12-22T23:59:00Z")).toEqual(["12-21T10:00", "12-22T11:00", "12-22T12:01", "12-22T23:59"]);
    // For an hour a day that is over is asked for still: the search can be late
    await read("2026-12-23T01:05:00Z", "2026-12-22T11:00:00Z", "2026-12-22T12:01:00Z", "2026-12-22T23:59:00Z");
    // No answer: what the last read had
    expect(await read("2026-12-23T03:00:00Z", "fail")).toEqual(["12-21T10:00", "12-22T11:00", "12-22T12:01", "12-22T23:59"]);
    await read("2026-12-23T03:02:00Z");
    // After a long time with no read, all eight days
    await read("2027-02-01T12:00:00Z");
    expect(asked).toEqual(["2026-12-15", "2026-12-22", "2026-12-22", "2026-12-22", "2026-12-23", "2027-01-25"]);
  });
  it("when GitHub does not answer, the kept read stands, marked, with its own time", async () => {
    github([pull(1)]);
    await githubState(E(), T);
    vi.restoreAllMocks();
    github([], { fail: true });
    const g = await githubState(E(), T + 10 * MIN);
    expect(g).toMatchObject({ at: T, failed: true });
    expect(g.open).toHaveLength(1);
  });
  it("with nothing kept and no answer, or no token, there is no read", async () => {
    const calls = github([], { fail: true });
    expect(await githubState(E(), T)).toBeNull();
    const n = calls.length;
    expect(await githubState({ ...env, GITHUB_TOKEN: "" }, T)).toBeNull();
    expect(calls).toHaveLength(n);
  });
});

// A snapshot by hand, for the pure line
const item = (id, o = {}) => ({ id, kind: "bug", title: "Item " + id, status: "accepted", hh: "GKD Pixel 2", plan: null, asked: false, askedAt: null, design: false, created: T - 3 * DAY, updated: T - DAY, votes: 0, who: [], act: null, warned: false, prs: [], ...o });
const many = (n, o = {}, from = 1) => Array.from({ length: n }, (_, i) => item(from + i, typeof o === "function" ? o(i) : o));
const machine = (state, o = {}) => ({ id: 1, person_id: 1, name: "Mac", owner: "tarik", seen_at: T - 20000, silent: false, state, ...o });
const ghRead = (o = {}) => ({ at: T - 30000, failed: false, open: [], merged: [], form: 2, out: [], releases: [], runs: { running: 0, queued: 0 }, ...o });
const openPr = (n, o = {}) => ({ n, title: "PR " + n, draft: false, mergeable: "MERGEABLE", ci: "green", created: T - DAY, updated: T, author: "tarikbc", outside: false, bot: false, branch: "b", ...o });
const snap = (o = {}) => ({ now: T, viewer: { id: 1, login: "tarikbc" }, items: [], states: new Map(), linked: new Set(), bot: { day: 3, cap: 40, stopped: false, week: 10, acted: 6, undone: 1 }, drafts: 0, reports: 0,
  posts: [], lastDay: { bugs: 0, ideas: 0, tickets: 0 }, planned: [], final: "1.1.2", gh: ghRead(), machines: [], events: [], ...o });
const lanes = (waiting, o = {}) => ({ lanes: [{ name: "Build slots", kind: "build", slots: 3, running: [], waiting: Array.from({ length: waiting }, (_, i) => job({ who: "w" + i })) },
  { name: "Merge trains", kind: "train", running: [], waiting: [] }], ...o });
const st = (s, id) => line(s).by[id];
const alarm = (s, key) => line(s).alarms.find(a => a.key === key).on;

describe("the line", () => {
  it("knows each stage of an item, with a train as a stage of its own", () => {
    const tr = new Set([7]);
    expect(stageOf(item(1), tr)).toBe("none");
    expect(stageOf(item(1, { who: [2] }), tr)).toBe("claimed");
    expect(stageOf(item(1, { who: [2], prs: [{ n: 5, rel: "fixes", state: "draft" }] }), tr)).toBe("draft");
    expect(stageOf(item(1, { prs: [{ n: 5, rel: "fixes", state: "open" }] }), tr)).toBe("review");
    expect(stageOf(item(1, { prs: [{ n: 7, rel: "part", state: "open" }] }), tr)).toBe("train");
    // A part of it still open, or a draft: not merged yet. A merged part alone is no fix
    expect(stageOf(item(1, { prs: [{ n: 5, rel: "fixes", state: "merged" }, { n: 6, rel: "part", state: "open" }] }), tr)).toBe("review");
    expect(stageOf(item(1, { prs: [{ n: 5, rel: "fixes", state: "merged" }, { n: 6, rel: "part", state: "draft" }] }), tr)).toBe("draft");
    expect(stageOf(item(1, { prs: [{ n: 5, rel: "part", state: "merged" }] }), tr)).toBe("none");
    expect(stageOf(item(1, { prs: [{ n: 5, rel: "fixes", state: "merged" }, { n: 6, rel: "part", state: "merged" }] }), tr)).toBe("merged");
    // One Fixes pull request still open: not merged yet
    expect(stageOf(item(1, { prs: [{ n: 5, rel: "fixes", state: "merged" }, { n: 6, rel: "fixes", state: "open" }] }), tr)).toBe("review");
    expect(stageOf(item(1, { status: "ready" }), tr)).toBe("ready");
  });
  it("names the next release: the lowest planned version above the newest final", () => {
    expect(nextVersion(["1.2.0", "1.1.3", "1.1.2", "1.1.10"], "1.1.2")).toBe("1.1.3");
    expect(nextVersion(["1.1.2"], "1.1.2")).toBeNull();
    expect(nextVersion(["1.0.1"], null)).toBe("1.0.1");
  });
  it("has eleven stations in the order work flows, three of them on Auto", () => {
    const r = line(snap());
    expect(r.stations.map(s => s.id)).toEqual(STATION_IDS);
    expect(r.autoN).toBe(3);
    expect(r.stations.filter(s => s.mode === "auto").map(s => s.id)).toEqual(["reports", "slots", "main"]);
    expect(r.alarms).toHaveLength(19);
  });
  it("Triage: amber at 12 posts, red at 25, its level against 25", () => {
    const at = n => st(snap({ items: many(n, { status: "new" }) }), "triage");
    expect(at(11)).toMatchObject({ n: 11, lamp: "ok" });
    expect(at(12)).toMatchObject({ lamp: "warn", lvl: 12 / 25 });
    expect(at(24).lamp).toBe("warn");
    expect(at(25)).toMatchObject({ lamp: "bad", lvl: 1 });
    // "For you" is what is ready for review, not what ZyperBot still has
    const s = snap({ items: many(3, { status: "new" }), states: new Map([[1, { state: "bot" }], [2, { state: "reporter" }]]) });
    expect(st(s, "triage")).toMatchObject({ hands: 1, f: { ready: 1, withBot: 1, onReporter: 1 } });
  });
  it("Build slots: amber at 8 jobs waiting, red at 20, from the machines that report", () => {
    const at = n => line(snap({ machines: [machine(lanes(n))] }));
    expect(at(7).by.slots).toMatchObject({ n: 7, lamp: "ok" });
    expect(at(8).by.slots.lamp).toBe("warn");
    expect(at(19).alarms[0].on).toBe(false);
    expect(at(20).by.slots).toMatchObject({ lamp: "bad", lvl: 1 });
    expect(at(20).alarms[0]).toMatchObject({ key: "queue", on: true, level: "bad", st: "slots" });
    // A reporter that cut its rows still says how many wait
    const cut = lanes(2); cut.lanes[0].waiting_total = 44;
    expect(st(snap({ machines: [machine(cut)] }), "slots").n).toBe(44);
    // Two machines add up
    expect(st(snap({ machines: [machine(lanes(5)), machine(lanes(6), { id: 2, name: "Second" })] }), "slots").n).toBe(11);
  });
  it("a red station holds the line: it is named, and the pipes beside it stand still", () => {
    const r = line(snap({ machines: [machine(lanes(20))] }));
    expect(r.held.id).toBe("slots");
    expect(r.by.prs.out).toBe("held");
    expect(r.by.slots.out).toBe("held");
    expect(r.by.work.out).toBe("run");
    expect(line(snap()).held).toBeNull();
  });
  it("Merge train: red when a train waits more than 2 hours or 3 gates failed in a row", () => {
    const train = (min, gates = []) => snap({ machines: [machine({ lanes: [{ name: "Merge trains", kind: "train", running: [], waiting: [job({ what: "train e", since: T - min * MIN, prs: [1009, 1005] })] }], gates })] });
    expect(st(train(120), "train")).toMatchObject({ n: 2, lamp: "ok", lvl: 1 });
    expect(st(train(121), "train").lamp).toBe("bad");
    expect(alarm(train(120), "held")).toBe(false);
    expect(alarm(train(121), "held")).toBe(true);
    const g = (...ok) => ok.map((x, i) => ({ at: T - (ok.length - i) * 3600000, ok: x, prs: 2 }));
    expect(st(train(5, g(false, true, false, false)), "train")).toMatchObject({ lamp: "ok", f: { failRun: 2, pass: 1, gates: 4 } });
    expect(st(train(5, g(true, false, false, false)), "train").lamp).toBe("bad");
    expect(alarm(train(5, g(true, false, false)), "gates")).toBe(false);
    expect(alarm(train(5, g(false, false, false)), "gates")).toBe(true);
    // A train that runs is not held, and its pull requests are "In a train"
    const running = snap({ items: [item(1, { status: "progress", who: [1], prs: [{ n: 1009, rel: "fixes", state: "open" }] })],
      machines: [machine({ lanes: [{ name: "Merge trains", kind: "train", running: [job({ what: "train e", since: T - 300 * MIN, prs: [1009] })], waiting: [] }] })] });
    expect(st(running, "train")).toMatchObject({ n: 1, lamp: "ok", lvl: 0 });
    expect(st(running, "work").f.train).toBe(1);
  });
  it("Merge train: counts the trains when none says its pull requests, never 0 while one runs", () => {
    const rail = (running, waiting) => st(snap({ machines: [machine({ lanes: [{ name: "Merge trains", kind: "train",
      running: running.map(prs => job({ what: "Train a", since: T - 5 * MIN, prs })), waiting: waiting.map(prs => job({ what: "Train b", since: T - 5 * MIN, prs })) }] })] }), "train");
    expect(rail([[]], [[]])).toMatchObject({ n: 1, f: { byTrain: "run", trains: 2 } });
    expect(rail([], [[], []])).toMatchObject({ n: 2, f: { byTrain: "wait" } });
    // One that says them is enough for their count, and no train at all is 0
    expect(rail([[]], [[1009, 1005]])).toMatchObject({ n: 2, f: { byTrain: "" } });
    expect(rail([], [])).toMatchObject({ n: 0, f: { byTrain: "" } });
  });
  it("main: amber once, when more than half of the open pull requests have red checks", () => {
    const red = n => snap({ gh: ghRead({ open: Array.from({ length: 10 }, (_, i) => openPr(i + 1, { ci: i < n ? "red" : "green" })) }) });
    expect(st(red(5), "main").lamp).toBe("ok");
    expect(alarm(red(5), "checks")).toBe(false);
    expect(st(red(6), "main").lamp).toBe("warn");
    expect(alarm(red(6), "checks")).toBe(true);
    // No pull request carries a lamp of its own for it
    expect(st(red(6), "prs").lamp).toBe("ok");
  });
  it("Pull requests: conflicts, contributors and what has no Board item", () => {
    const open = [openPr(1, { mergeable: "CONFLICTING" }), openPr(2, { mergeable: "CONFLICTING", author: "ana", outside: true }), openPr(3, { author: "ana", outside: true }), openPr(4, { author: "bo", outside: true, draft: true }),
      openPr(5, { author: "bot", bot: true }), openPr(6, { mergeable: "CONFLICTING" }), openPr(7, { mergeable: "CONFLICTING" }), openPr(8, { mergeable: "CONFLICTING", author: "cy", outside: true })];
    const s = snap({ gh: ghRead({ open }), linked: new Set([1, 2]) });
    expect(st(s, "prs")).toMatchObject({ n: 8, lamp: "warn", hands: 0, f: { conflicts: 5, outside: 0, mine: 3, drafts: 1, noItem: 6 } });
    expect(alarm(s, "conflicts")).toBe(true);
    // A contributor's pull request that we answered waits for nothing here
    expect(alarm(s, "contributors")).toBe(false);
    // In it now: three from contributors, then two conflicts that are not among them
    expect(line(s).rows.prs.map(r => [r.pr, !!r.conflict])).toEqual([[2, false], [3, false], [8, false], [1, true], [6, true]]);
    expect(alarm(snap({ gh: ghRead({ open: open.slice(0, 4) }) }), "conflicts")).toBe(false);
  });
  it("Testers and the other alarms go on at their own line, and not under it", () => {
    const ask = days => snap({ items: [item(1, { asked: true, askedAt: T - days * DAY + 1000 })] });
    expect(st(ask(6.9), "testers")).toMatchObject({ n: 1, lamp: "ok" });
    expect(st(ask(7.1), "testers").lamp).toBe("warn");
    expect(alarm(ask(7.1), "reporter")).toBe(true);
    const review = (posts, drafts) => snap({ items: many(posts, { status: "new" }), drafts });
    expect(alarm(review(4, 3), "review")).toBe(false);
    expect(alarm(review(4, 4), "review")).toBe(true);
    const flaky = n => snap({ machines: [machine(lanes(0, { flaky: [{ check: "check-pkkeys", n }] }))] });
    expect(alarm(flaky(4), "flaky")).toBe(false);
    expect(alarm(flaky(5), "flaky")).toBe(true);
    const bot = o => snap({ bot: { day: 3, cap: 40, stopped: false, week: 0, acted: 0, undone: 0, ...o } });
    expect(alarm(bot({}), "bot")).toBe(false);
    expect(alarm(bot({ stopped: true }), "bot")).toBe(true);
    expect(alarm(bot({ day: 40 }), "bot")).toBe(true);
    const disk = gb => snap({ machines: [machine(lanes(0, { gauges: { disk_free_gb: gb } }))] });
    expect(alarm(disk(80), "disk")).toBe(false);
    expect(alarm(disk(79), "disk")).toBe(true);
    expect(line(snap()).alarms.every(a => !a.on)).toBe(true);
  });
  it("a silent machine's numbers leave the stations, and its alarm goes on", () => {
    const r = line(snap({ machines: [machine(lanes(30), { silent: true, seen_at: T - 6 * MIN })] }));
    expect(r.by.slots).toMatchObject({ n: null, lamp: "off", lvl: null });
    expect(r.by.train.lamp).toBe("off");
    expect(r.alarms.find(a => a.key === "machine")).toMatchObject({ on: true, f: { name: "Mac" } });
    expect(r.alarms.find(a => a.key === "queue").on).toBe(false);
    expect(r.held).toBeNull();
  });
  it("with no machine and no read of GitHub, their stations have no number and the rest stands", () => {
    const r = line(snap({ gh: null, items: many(3, { status: "new" }) }));
    for (const id of ["prs", "slots", "train", "main", "tests"]) expect(r.by[id], id).toMatchObject({ n: null, lamp: "off", lvl: null });
    expect(r.by.triage).toMatchObject({ n: 3, lamp: "ok" });
    expect(r.top.merges).toBeNull();
    expect(r.sources.github).toBeNull();
    expect(r.alarms.find(a => a.key === "checks").on).toBe(false);
  });
  it("the release: its planned items by stage, and no number when no version is planned", () => {
    const items = [item(1, { plan: "1.1.3", status: "ready" }), item(2, { plan: "1.1.3", prs: [{ n: 5, rel: "fixes", state: "merged" }] }), item(3, { plan: "1.1.3", who: [1], status: "progress" }), item(4, { plan: "1.1.3" }),
      item(5, { plan: "1.2.0" }), item(6, { plan: "1.1.3", status: "released" }), item(7, { plan: "1.1.3", status: "new" })];
    const r = line(snap({ items, planned: ["1.1.3", "1.2.0"], gh: ghRead({ releases: [{ tag: "v1.1.2", pre: false, at: T - 4 * DAY }, { tag: "v1.1.3-rc.2", pre: true, at: T }, { tag: "test/v1.1.3-usb.1", pre: true, at: T }] }) }));
    expect(r.version).toBe("1.1.3");
    expect(r.by.release).toMatchObject({ n: "1.1.3", lvl: 3 / 5, f: { done: 3, total: 5, nopr: 2, finalAt: T - 4 * DAY } });
    expect(r.top.rel.map(x => x.stage)).toEqual(["ready", "merged", "merged", "claimed", "none"]);
    expect(r.by.tests).toMatchObject({ n: 1, f: { rc: 2, wait: 1 } });
    expect(r.by.backlog.f.planned).toBe(1);
    const none = line(snap({ items, planned: ["1.1.2"] }));
    expect(none.version).toBeNull();
    expect(none.by.release).toMatchObject({ n: null, lamp: "off", lvl: null });
    expect(none.top.rel).toEqual([]);
  });
});

describe("the snapshot", () => {
  it("reads the Board's rows: who is on an item, its pull requests, posts a day, the viewer", async () => {
    const [, me] = await maint();
    const free = await request({ status: "accepted", kind: "bug", title: "Free bug" });
    const mine = await request({ status: "progress", title: "Mine" });
    await run("INSERT INTO claims (request_id, last_activity, created_at) VALUES (?, ?, ?)", mine, Date.now(), Date.now());
    await run("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)", mine, me);
    await run("INSERT INTO prs (number, request_id, rel, state) VALUES (77, ?, 'fixes', 'draft')", mine);
    await request({ title: "New today" });
    // A post too: one made with Zyper's form on Discord
    await request({ title: "From the form", origin_provider: "discord", origin_id: "77", origin_name: "sami" });
    // Not posts of the day: a draft, a hidden one, the tracker's import, an item moved
    // here or posted for someone (they carry the original's address)
    await request({ status: "draft" });
    await request({ status: "hidden" });
    await request({ status: "accepted", origin_provider: "tracker", origin_id: "n1" });
    await request({ status: "accepted", origin_provider: "discord", origin_id: "78", origin_url: "https://discord.com/channels/1/2/3" });
    await request({ status: "accepted", origin_provider: "github", origin_id: "79", origin_url: "https://github.com/tarikbc/ZyperOS/pull/951" });
    const s = await snapshot(env, { id: me, github: "tarikbc" });
    expect(s.viewer).toEqual({ id: me, login: "tarikbc" });
    expect(line(s).top.posts).toHaveLength(7);
    expect(line(s).top.posts.at(-1)).toEqual({ d: new Date().toISOString().slice(0, 10), n: 4 });
    expect(s.lastDay).toMatchObject({ bugs: 1, ideas: 3 });
    expect(s.linked.has(77)).toBe(true);
    const r = line(s);
    expect(r.rows.backlog.map(x => x.id)).toContain(free);
    expect(r.by.work).toMatchObject({ n: 1, f: { draft: 1, nopr: 0 } });
    expect(r.by.reports.n).toBe(4);
    expect(r.by.triage.n).toBe(2);
  });
});

describe("the page", () => {
  it("is for maintainers only", async () => {
    const [dev] = await signedIn("dev", { github: "dev" });
    const [mod, mid] = await signedIn("mod");
    await run("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?", Date.now(), mid);
    for (const cookie of [undefined, dev, mod]) {
      const r = await call("/board/control-room", { cookie });
      expect(r.status).toBe(404);
      expect(await r.text()).not.toContain("Build slots");
    }
    // The bar's pill too
    expect(await (await call("/board", { cookie: mod })).text()).not.toContain("/board/control-room");
    const [c] = await maint();
    // The team's places are one group, so that a phone can give them a line of their own
    expect(await (await call("/board", { cookie: c })).text()).toMatch(/<div class="places"><a class="pill" href="\/board\/control-room">Control Room<\/a><a class="pill" href="\/board\/inbox">To review[^<]*(<b>\d+<\/b>)?<\/a>/);
    expect(await (await call("/board/inbox", { cookie: c })).text()).toContain('<a class="pill" href="/board/control-room">Control Room</a>');
    expect(await (await call("/board", { cookie: mod })).text()).toMatch(/<div class="places"><a class="pill" href="\/board\/inbox">/);
    expect(await (await call("/board/inbox", { cookie: mod })).text()).not.toContain("/board/control-room");
  });
  it("draws on an empty Board: every station, every alarm, and no number made up", async () => {
    const [c] = await maint();
    const r = await call("/board/control-room", { cookie: c });
    expect(r.status).toBe(200);
    expect(r.headers.get("cache-control")).toBe("no-store");
    const t = await r.text();
    for (const name of ["Reports", "Triage", "Backlog", "Work", "Pull requests", "Build slots", "Merge train", "main", "Test builds", "Testers", "Release"]) expect(t, name).toContain(`<span class="nm">${name}</span>`);
    expect(t.match(/class="al[ "]/g)).toHaveLength(19);
    expect(t).toContain("3 of 11 stations run alone.");
    expect(t).toContain("GitHub did not answer yet.");
    expect(t).toContain("No machine reports its build slots.");
    expect(t).toContain("No version is planned after the newest release.");
    expect(t).not.toMatch(/NaN|undefined|Infinity|\[object/);
    expect(t).toContain('<a class="pill" href="/board/control-room" aria-current="page"');
    // A station's mark on whole cells: 2 px a cell on its card, 3 in its sheet, with its shaded tone
    expect(t).toMatch(/<span class="hd"><svg class="sx" width="30" height="22" viewBox="0 0 15 11"[^>]*><path fill="currentColor" d="[^"]+"\/><path fill="currentColor" fill-opacity=".55" d="[^"]+"\/><\/svg><span class="nm">Reports<\/span>/);
    expect(t).toContain('<span class="xg ok"><svg class="sx" width="45" height="33" viewBox="0 0 15 11"');
    expect(t.match(/<svg class="sx"/g)).toHaveLength(22);
    // The line, what is on it, then who works: the sessions are the longest list, so they are last
    const at = ['class="crtop"', 'class="deck"', 'class="sheets"', 'class="crgrid"', "<h2>Alarms", 'id="machines"', "<h2>Log", 'id="sessions"', 'class="crsrc"'].map(x => t.indexOf(x));
    expect(at.every((x, i) => x > (i ? at[i - 1] : 0)), at.join(" ")).toBe(true);
    // Closed: no sheet shows
    expect(t.match(/<section class="xp side" data-sheet="\w+" hidden/g)).toHaveLength(11);
  });
  it("a station is a link that opens its sheet, with no script", async () => {
    const [c] = await maint();
    await request({ title: "Waits for a look" });
    const t = await (await call("/board/control-room?open=triage", { cookie: c })).text();
    expect(t).toContain('<section class="xp side" data-sheet="triage" aria-label="Triage">');
    expect(t.match(/data-sheet="\w+" hidden/g)).toHaveLength(10);
    expect(t).toContain('href="/board/control-room" data-st="triage" aria-expanded="true"');
    expect(t).toContain("Waits for a look");
    expect(t).toContain('<a class="btn small" href="/board/inbox" target="_blank" rel="noopener">Open To review<span class="sr"> Opens in a new tab</span></a>');
    // A station nobody knows opens nothing
    expect((await (await call("/board/control-room?open=nope", { cookie: c })).text()).match(/data-sheet="\w+" hidden/g)).toHaveLength(11);
  });
  it("shows a machine's texts as data, its age, and GitHub's read with its age", async () => {
    const [c, id] = await maint();
    const { token } = await newMachine(env, id, "Studio <Mac>");
    const now = Date.now();
    await send(token, { lanes: [{ name: "<script>alert(1)</script>", kind: "device", running: [{ what: "x", since: now - MIN }] },
      { name: "Build slots", kind: "build", slots: 3, running: [{ what: "make <b>preflight</b>", who: "app-shelf", since: now - 9 * MIN, slots: 3 }], waiting: [{ what: "sh train-e.sh", who: "", since: now - 200 * MIN, slots: 3 }] },
      { name: "Merge trains", kind: "train", running: [], waiting: [{ what: "train e", who: "gate", since: now - 200 * MIN, prs: [1009, 1005] }] }], gauges: { disk_free_gb: 212, folders: 40, folders_changed: 3 }, gates: [{ at: now - 3600000, ok: false, prs: 2 }] });
    await run("INSERT INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify(ghRead({ at: now - 20000, open: [openPr(1009, { ci: "red" }), openPr(12, { author: "ana", outside: true, title: "From <ana>", waits: [{ what: "review", since: now - 3600000 }] })],
      merged: [{ n: 900, title: "Merged one", created: now - DAY, merged: now - 3600000 }], form: 2, out: [], releases: [{ tag: "v1.1.2", pre: false, at: now - 4 * DAY }] })));
    const t = await (await call("/board/control-room?open=slots", { cookie: c })).text();
    expect(t).not.toContain("<script>alert(1)</script>");
    expect(t).toContain("&lt;script&gt;alert(1)&lt;/script&gt;");
    expect(t).toContain("make &lt;b&gt;preflight&lt;/b&gt;");
    expect(t).toContain("Studio &lt;Mac&gt;");
    expect(t).toContain("sent under a minute ago");
    expect(t).toContain("GitHub: read under a minute ago.");
    expect(t).toContain("The line is held at Merge train");
    expect(t).toContain("1 for you");
    expect(t).toContain("Pull request #900 merged");
    // Its owner may remove it
    expect(t).toMatch(/action="\/board\/control-room\/machines\/\d+\/remove"/);
  });
  it("says that a train runs when nobody knows its pull requests", async () => {
    const [c, id] = await maint();
    const { token } = await newMachine(env, id, "Mac");
    await send(token, { lanes: [{ name: "Merge trains", kind: "train", running: [{ what: "Train a", who: "gate", since: Date.now() - 9 * MIN, prs: [] }], waiting: [] }] });
    const t = await (await call("/board/control-room?open=train", { cookie: c })).text();
    expect(t).toMatch(/<span class="nm">Merge train<\/span>.*?<b>1<\/b><span class="u">train runs<\/span>/s);
    expect(t).toContain("Its pull requests are not known.");
    expect(t).not.toContain("0 pull requests");
    // A report with no end says none
    expect(t).not.toMatch(/Ends about|Later than usual/);
  });
  it("lists the trains first in their station, each with its state, its end and its pull requests", async () => {
    const [c, id] = await maint(), { token } = await newMachine(env, id, "Mac"), now = Date.now(), eta = now + 47 * MIN, next = now + 170 * MIN;
    await run("INSERT INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify(ghRead({ at: now - 20000, open: [openPr(1009, { title: "A <b>fix</b>" }), openPr(1005)] })));
    const r = await send(token, { lanes: [{ name: "Merge trains", kind: "train", running: [{ what: "Train a", since: now - 40 * MIN, prs: [1009, 77], stage: "check", eta }],
      waiting: [{ what: "Train b", since: now - 9 * MIN, prs: [1005], eta: next }, { what: "Train c", since: now - 5 * MIN, prs: [], late: true }] }] });
    expect(r.status).toBe(200);
    const t = await (await call("/board/control-room?open=train", { cookie: c })).text(), sheet = t.split('data-sheet="train"')[1].split("</section>")[0], clock = at => `<time datetime="${new Date(at).toISOString()}" data-clock>`;
    expect(sheet.indexOf("Train a")).toBeGreaterThan(0);
    for (const [first, then] of [["<h3>Trains", "<h3>Readouts"], ["Train a", "Train b"], ["Train b", "Train c"], ["Train c", "<h3>Readouts"]]) expect(sheet.indexOf(first), first).toBeLessThan(sheet.indexOf(then));
    expect(sheet).toContain("runs for 40 minutes, all checks");
    expect(sheet).toContain(`Ends about ${clock(eta)}`);
    expect(sheet).toContain(`Ends about ${clock(next)}`);
    expect(sheet).toMatch(/href="https:\/\/github.com\/tarikbc\/ZyperOS\/pull\/1009"[^>]*><span class="trn">#1009<\/span><span>A &lt;b&gt;fix&lt;\/b&gt;<\/span>/);
    // One that GitHub's read does not have is a link with its number alone
    expect(sheet).toContain('pull/77"');
    expect(sheet.split("Train c")[1]).toContain("Later than usual");
  });
  it("never shows an end that is past, and refuses a wrong one", async () => {
    expect(endOf({ eta: T + 1 }, T)).toEqual({ eta: T + 1 });
    expect(endOf({ eta: T + 1, late: true }, T)).toEqual({ eta: T + 1, late: true });
    expect(endOf({ eta: T - MIN }, T)).toEqual({ late: true });
    expect(endOf({ late: true }, T)).toEqual({ late: true });
    expect(endOf({}, T)).toEqual({});
    const [, id] = await maint(), { token } = await newMachine(env, id, "Mac");
    for (const bad of [{ eta: "soon" }, { eta: Date.now() + 8 * DAY }, { stage: "lunch" }, { late: 1 }])
      expect((await send(token, { lanes: [{ name: "Merge trains", kind: "train", running: [job({ since: Date.now() - MIN, ...bad })], waiting: [] }] })).status, JSON.stringify(bad)).toBe(400);
  });
  it("draws the release in 20 blocks, however many items it has", async () => {
    expect([[0, 0], [0, 128], [1, 128], [41, 128], [127, 128], [128, 128], [1, 1], [0, 1], [10, 20], [499, 500]].map(([a, b]) => relBlocks(a, b))).toEqual([0, 0, 1, 6, 19, 20, 20, 0, 10, 19]);
  });
  it("still shows when GitHub does not answer, and says how old its read is", async () => {
    const [c] = await maint();
    await request({ title: "A new post" });
    await run("INSERT INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify(ghRead({ at: Date.now() - 12 * MIN, open: [openPr(1)] })));
    github([], { fail: true });
    const r = await call("/board/control-room", { cookie: c, envOver: { GITHUB_TOKEN: "t" } });
    expect(r.status).toBe(200);
    const t = await r.text();
    expect(t).toContain("GitHub did not answer. This is its read of 12 minutes ago.");
    expect(t).toMatch(/<span class="nm">Triage<\/span>.*?<b>1<\/b>/s);
  });
  it("says when a machine was last seen, and lights its alarm", async () => {
    const [c, id] = await maint();
    const { id: mid } = await newMachine(env, id, "Mac");
    await run("UPDATE machines SET state = ?, seen_at = ? WHERE id = ?", JSON.stringify(lanes(30)), Date.now() - 6 * MIN, mid);
    const t = await (await call("/board/control-room", { cookie: c })).text();
    expect(t).toContain("last seen 6 minutes ago");
    expect(t).toMatch(/class="al on bad" href="\/board\/control-room\?open=slots" data-st="slots"><b>A machine is silent<\/b><span>Mac<\/span>/);
    expect(t).toContain("No machine reports its build slots.");
  });
  it("is in the reader's language", async () => {
    const [c] = await maint();
    const t = await (await call("/board/control-room", { cookie: c + "; zy_lang=pt-BR" })).text();
    expect(t).toContain('<html lang="pt-BR">');
    for (const en of ["Build slots", "Merge train", "The line runs", "Alarms", "No number yet"]) expect(t, en).not.toContain(`>${en}<`);
  });
});

describe("the MCP's control_room", () => {
  it("gives a maintainer the line as data, in English, and nobody else", async () => {
    const [c] = await maint();
    await request({ title: "A new post" });
    const tok = await toolToken(c), s = await session(tok);
    const r = await tool(tok, s.id, "control_room", {});
    expect(r.isError).toBeFalsy();
    expect(r.data.stations.map(x => x.id)).toEqual(STATION_IDS);
    expect(r.data.stations[1]).toMatchObject({ id: "triage", name: "Triage", mode: "Assist", lamp: "ok", value: 1, unit: "post waits" });
    expect(r.data.stations[1].readouts[0]).toEqual({ label: "Wait for you", value: 1 });
    expect(r.data.stations.find(x => x.id === "slots")).toMatchObject({ lamp: "off", value: null, line: "No machine reports its build slots." });
    expect(r.data.alarms).toHaveLength(19);
    expect(r.data).toMatchObject({ line: "The line runs", runs_alone: 3, machines: [], sources: { github: null } });
    const [dev] = await signedIn("dev", { github: "dev" });
    const dtok = await toolToken(dev), ds = await session(dtok);
    const refused = await tool(dtok, ds.id, "control_room", {});
    expect(refused.error).toBeTruthy();
    expect(refused.data).toBeUndefined();
  });
});
