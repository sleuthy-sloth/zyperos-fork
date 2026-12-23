// The Control Room kept live: what GitHub's webhook marks as changed
// (src/github.js), when the kept answers are read again for it, the stamp an
// open page asks for (src/control-room.js), and the page script's watcher.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import "../public/board/board.js";
import { wipe, call, signedIn, request } from "./helpers.js";
import { newMachine } from "../src/machines.js";
import { CHANGED, githubMark, githubState } from "../src/github.js";
import { alarmsForReport, recordAlarms, stamp } from "../src/control-room.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

const ZB = globalThis.ZB, MIN = 60000, SECRET = "hook-secret";
const maint = (name = "tarik", login = "tarikbc") => signedIn(name, { github: login, maint: true });
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const changed = async () => { const r = await env.DB.prepare("SELECT value FROM settings WHERE key = ?").bind(CHANGED).first(); return r ? JSON.parse(r.value) : null; };
let n = 0;
async function hook(event, payload, { sig, envOver = {} } = {}) {
  const body = JSON.stringify(payload), k = await crypto.subtle.importKey("raw", new TextEncoder().encode(SECRET), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const hex = [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  return call("/board/hooks/github", { method: "POST", body, headers: { "X-GitHub-Event": event, "X-GitHub-Delivery": "live" + ++n, "X-Hub-Signature-256": sig || "sha256=" + hex }, envOver: { GITHUB_WEBHOOK_SECRET: SECRET, ...envOver } });
}
const pull = { action: "labeled", pull_request: { number: 5, body: "", state: "open", user: { id: 7, login: "ana" }, author_association: "OWNER" } };
const main = { ref: "refs/heads/main", repository: { default_branch: "main" } };

describe("what GitHub tells", () => {
  it("marks what the Control Room shows of it: the alarms too for what can move one", async () => {
    for (const [event, payload, alarms] of [["pull_request", pull, true], ["pull_request_review", { action: "submitted" }, true], ["pull_request_review_comment", { action: "created" }, true], ["issue_comment", { action: "created", issue: { number: 5, pull_request: {} } }, true],
      ["release", { action: "edited" }, true], ["push", main, true], ["workflow_run", { workflow_run: { conclusion: "action_required" } }, true], ["workflow_run", { workflow_run: { conclusion: "success" } }, false], ["check_suite", { action: "completed" }, false], ["check_run", { action: "created" }, false]]) {
      await run("DELETE FROM settings");
      const t = Date.now(), r = await hook(event, payload);
      expect(await r.json(), event).toEqual({ ok: true });
      const c = await changed();
      expect(c.read, event).toBeGreaterThanOrEqual(t);
      expect(c.alarms > 0, event + " " + JSON.stringify(payload).slice(0, 50)).toBe(alarms);
    }
  });
  it("marks nothing for another branch, an issue that is no pull request, an unknown event, a bad signature", async () => {
    for (const [event, payload] of [["push", { ...main, ref: "refs/heads/fix" }], ["issue_comment", { issue: { number: 3 } }], ["star", { action: "created" }], ["ping", {}]]) {
      const r = await hook(event, payload);
      expect([r.status, await r.json()], event).toEqual([200, { ok: true }]);
    }
    expect((await hook("check_run", {}, { sig: "sha256=00" })).status).toBe(401);
    expect(await changed()).toBeNull();
  });
  it("a check takes nothing back from the alarms' mark", async () => {
    await hook("pull_request_review", {});
    const { alarms } = await changed();
    await hook("check_run", {});
    expect((await changed()).alarms).toBe(alarms);
  });
  it("only what changes the Board's own pages makes the visitors' kept ones old", async () => {
    const v = async () => (await env.DB.prepare("SELECT value FROM settings WHERE key = 'page_v'").first() || {}).value, envOver = { PAGE_CACHE_SECONDS: "60" };
    for (const e of ["check_run", "workflow_run", "pull_request_review"]) await hook(e, {}, { envOver });
    expect(await v()).toBeUndefined();
    await hook("pull_request", pull, { envOver });
    expect(await v()).toBe("1");
  });
});

describe("the kept answers", () => {
  const T = Date.now(), mark = (read, alarms) => run("INSERT INTO settings (key, value) VALUES (?1, ?2) ON CONFLICT(key) DO UPDATE SET value = ?2", CHANGED, JSON.stringify({ read, alarms }));
  it("the alarms are read again after a minute when a change can move one, and not before", async () => {
    await recordAlarms(env, T);
    const at = async ms => (await alarmsForReport(env, T + ms)).at - T;
    await mark(T + 10, 0);
    expect(await at(2 * MIN)).toBe(0);
    await mark(T + 10, T + 10);
    expect(await at(MIN - 1)).toBe(0);
    expect(await at(MIN)).toBe(MIN);
    // The same change is read once; then 5 minutes as before
    expect(await at(3 * MIN)).toBe(MIN);
    expect(await at(6 * MIN)).toBe(6 * MIN);
  });
  it("GitHub is asked once a minute at most, however many events come", async () => {
    const E = { ...env, GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS" }, asked = [];
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
      if (!String(url).endsWith("/graphql")) return Response.json({ total_count: 0 });
      asked.push(url);
      return Response.json({ data: { repository: { open: { pageInfo: {}, nodes: [] }, merged: { nodes: [] }, releases: { nodes: [] } }, ...Object.fromEntries(Array.from({ length: 7 }, (_, i) => ["d" + i, { issueCount: 0 }])) } });
    });
    await githubState(E, T);
    for (let s = 1; s < 60; s++) { await mark(T + s * 1000, T + s * 1000); await githubState(E, T + s * 1000); }
    expect(asked).toHaveLength(1);
    // The stamp says that a read would give more only when it can be had
    expect(await githubMark(env, T + MIN - 1)).toBe(`${T}`);
    expect(await githubMark(env, T + MIN)).toBe(`${T}+`);
    await githubState(E, T + MIN);
    expect(asked).toHaveLength(2);
    expect(await githubMark(env, T + 3 * MIN)).toBe(`${T + MIN}`);
  });
});

describe("the stamp", () => {
  const ask = cookie => call("/board/control-room/stamp", { cookie });
  it("is for who may see the page; anyone else gets what the page gives them", async () => {
    const [dev] = await signedIn("dev", { github: "dev" }), [mod, mid] = await signedIn("mod");
    await run("UPDATE people SET is_mod = 1, mod_checked_at = ? WHERE id = ?", Date.now(), mid);
    for (const cookie of [undefined, dev, mod]) {
      const a = await ask(cookie), b = await call("/board/control-room", { cookie });
      expect([a.status, await a.text()]).toEqual([b.status, (await b.text()).replaceAll("/board/control-room", "/board/control-room/stamp").replaceAll("%2Fboard%2Fcontrol-room", "%2Fboard%2Fcontrol-room%2Fstamp")]);
      expect(a.status).toBe(404);
    }
    const [c] = await maint(), r = await ask(c);
    expect(r.status).toBe(200);
    expect(r.headers.get("cache-control")).toBe("no-store");
    expect((await r.text()).length).toBeLessThan(200);
  });
  it("is the page's own until something changes, and changes with each thing the page shows", async () => {
    const [c, me] = await maint(), { token, id: mid } = await newMachine(env, me, "Mac"), t0 = Date.now(), clock = vi.spyOn(Date, "now").mockReturnValue(t0);
    const id = await request({ status: "accepted" });
    const page = await (await call("/board/control-room", { cookie: c })).text(), get = async () => (await ask(c)).text();
    let was = page.match(/id="cr" data-stamp="([^"]+)"/)[1];
    expect(await get()).toBe(was);
    const moves = async (what, change) => { await change(); const now = await get(); expect(now, what).not.toBe(was); was = now; expect(await get(), what).toBe(was); };
    await moves("an event", () => run("INSERT INTO events (request_id, text, created_at) VALUES (?, 'x', 1)", id));
    await moves("a change of an item", () => run("UPDATE requests SET updated_at = ? WHERE id = ?", t0 + 5, id));
    await moves("a new item", () => request({ status: "new" }));
    await moves("an Urgent mark", () => run("UPDATE requests SET urgent = 1 WHERE id = ?", id));
    await moves("a machine's report", async () => { clock.mockReturnValue(t0 + 1000); await call("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token } }); });
    await moves("an alarm", () => run("INSERT INTO alarms (key, on_since) VALUES ('disk', 1)"));
    await moves("its note", () => run("INSERT INTO alarm_notes (alarm_id, step, via, note, created_at) VALUES ((SELECT MAX(id) FROM alarms), 'note', 'x', 'y', 1)"));
    await moves("its end", () => run("UPDATE alarms SET off_at = 2 WHERE key = 'disk'"));
    await moves("a draft of one's own", () => run("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, created_at) VALUES (?, 'x', 'comment', '{}', 's', 1)", me));
    await moves("a machine that is silent now", () => clock.mockReturnValue(t0 + 7 * MIN));
    await moves("a machine removed", () => run("DELETE FROM machines WHERE id = ?", mid));
  });
  it("draws no page and asks GitHub nothing", async () => {
    const [c, me] = await maint(), asked = vi.spyOn(globalThis, "fetch"), prepared = vi.spyOn(env.DB, "prepare");
    await stamp(env, { id: me });
    expect(prepared.mock.calls).toHaveLength(2);
    expect((await call("/board/control-room/stamp", { cookie: c, envOver: { GITHUB_TOKEN: "t" } })).status).toBe(200);
    expect(asked).not.toHaveBeenCalled();
    expect(prepared.mock.calls.some(([q]) => q.includes("FROM requests r"))).toBe(false);
  });
});

describe("the page script's watcher", () => {
  function setup(o = {}) {
    const s = { t: 0, hidden: false, busy: false, page: "a", board: "a", asked: 0, swaps: 0, ...o };
    s.tick = ZB.watcher({ hidden: () => s.hidden, busy: () => s.busy, stamp: () => s.page, now: () => s.t, ask: async () => { s.asked++; if (s.board === "down") throw new Error("down"); return s.board; }, swap: async () => { s.swaps++; s.page = s.board; } });
    return s;
  }
  it("swaps at once when the stamp is another, and once a minute when it is not", async () => {
    const s = setup();
    for (s.t = 15000; s.t < MIN; s.t += 15000) await s.tick();
    expect([s.asked, s.swaps]).toEqual([3, 0]);
    s.board = "b"; s.t = 50000;
    await s.tick();
    expect(s.swaps).toBe(1);
    // The minute starts again from a swap
    s.t = 109999; await s.tick();
    expect(s.swaps).toBe(1);
    s.t = 110000; await s.tick();
    expect(s.swaps).toBe(2);
  });
  it("asks nothing while the tab is hidden or a name is typed, and swaps once a minute when the stamp does not come", async () => {
    const s = setup({ hidden: true });
    s.t = 5 * MIN;
    await s.tick();
    s.hidden = false; s.busy = true;
    await s.tick();
    expect([s.asked, s.swaps]).toEqual([0, 0]);
    s.busy = false; s.board = "down";
    await s.tick();
    expect([s.asked, s.swaps]).toEqual([1, 1]);
    s.t += 1000; await s.tick();
    expect(s.swaps).toBe(1);
  });
  it("never runs two at once", async () => {
    const s = setup({ board: "b" });
    await Promise.all([s.tick(), s.tick(), s.tick()]);
    expect([s.asked, s.swaps]).toEqual([1, 1]);
  });
});
