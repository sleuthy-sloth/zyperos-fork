// Signed-out visitors' pages are kept for a moment; a signed-in person and
// one with a message to show always get a live page
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person, vote } from "./helpers.js";
import { addEvent } from "../src/db.js";
import { ASSET_V } from "../src/gen/assets.js";
import { translateComment } from "../src/translate.js";
beforeEach(wipe);
const ON = { envOver: { PAGE_CACHE_SECONDS: "300" } };
let n = 0;
const fresh = () => `?f=open&t=${Date.now()}${++n}`;
describe("the page cache", () => {
  it("has the build's styles and script in its key, so a deploy draws the pages again", async () => {
    const keys = [], put = vi.spyOn(caches.default, "put").mockImplementation(async k => { const v = new URL(k.url || k).searchParams.get("__pv"); if (v) keys.push(v); });
    await call("/board" + fresh(), ON);
    put.mockRestore();
    expect(keys).toEqual([`0.${(await env.DB.prepare("SELECT n FROM changes WHERE id = 1").first()).n}.${ASSET_V.css}.${ASSET_V.js}`]);
  });
  it("keeps a signed-out list for the next visitor, and tells the browser not to keep it", async () => {
    await request({ status: "accepted", title: "First one" });
    const q = fresh();
    const a = await call("/board" + q, ON);
    expect(await a.text()).toContain("First one");
    expect(a.headers.get("x-board-cache")).toBe(null);
    const b = await call("/board" + q, ON);
    expect(b.headers.get("x-board-cache")).toBe("hit");
    for (const r of [a, b]) expect(r.headers.get("cache-control")).toBe("private, no-store");
    expect(await b.text()).toContain("First one");
  });
  it("follows a write from any path, at once: a new item, a vote, a status, a claim, with no page asked to change it", async () => {
    const id = await request({ status: "accepted", title: "First one" }), who = await person("sami"), q = fresh();
    const list = async () => { const r = await call("/board" + q, ON); return [r.headers.get("x-board-cache"), await r.text()]; }, item = async () => { const r = await call(`/board/${id}${q}`, ON); return [r.headers.get("x-board-cache"), await r.text()]; };
    await list(); await item();
    for (const [what, change, seen] of [["an item", () => request({ status: "accepted", title: "Second one" }), async () => (await list())[1].includes("Second one")], ["a vote", () => vote(id, who), async () => /1 vote\b|>1</.test((await item())[1])],
      ["a status", () => env.DB.prepare("UPDATE requests SET status = 'progress' WHERE id = ?").bind(id).run(), async () => (await item())[1].includes("Someone is working on it.")], ["an event", () => addEvent(env.DB, id, "A step of the timer"), async () => (await item())[1].includes("A step of the timer")]]) {
      expect((await item())[0], what).toBe("hit");
      await change();
      expect(await seen(), what).toBe(true);
      await list(); await item();
      expect([(await list())[0], (await item())[0]], what).toEqual(["hit", "hit"]);
    }
  });
  it("is kept 5 minutes at most, whatever the setting says", async () => {
    const put = vi.spyOn(caches.default, "put");
    for (const [set, says] of [["300", "max-age=300"], ["86400", "max-age=300"], ["60", "max-age=60"]]) {
      await call("/board" + fresh(), { envOver: { PAGE_CACHE_SECONDS: set } });
      expect(put.mock.calls.at(-1)[1].headers.get("cache-control")).toBe(says);
    }
    put.mockRestore();
  });
  it("a comment that was translated after its page was kept is not the old one", async () => {
    const id = await request({ status: "accepted" }), who = await person("sami"), q = fresh();
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'Olá', 1)").bind(id, who).run();
    expect(await (await call(`/board/${id}${q}`, ON)).text()).toContain("Olá");
    const cid = (await env.DB.prepare("SELECT id FROM comments").first()).id;
    await translateComment({ ...env, ...ON.envOver, AI: { run: async () => ({ response: '{"lang":"pt","body":"Hello there"}' }) } }, cid);
    expect(await (await call(`/board/${id}${q}`, ON)).text()).toContain("Hello there");
  });
  it("with no answer about what changed, nothing is kept and the page is live", async () => {
    await request({ status: "accepted", title: "First one" });
    const q = fresh(), DB = { prepare: sql => (sql.includes("FROM changes") ? { first: async () => { throw new Error("no such table"); } } : env.DB.prepare(sql)), batch: l => env.DB.batch(l) };
    for (let i = 0; i < 2; i++) { const r = await call("/board" + q, { envOver: { ...ON.envOver, DB } }); expect(r.headers.get("x-board-cache")).toBe(null); expect(await r.text()).toContain("First one"); }
  });
  it("never serves a kept page to someone signed in, nor to one with a message", async () => {
    await request({ status: "accepted", title: "First one" });
    const q = fresh();
    await call("/board" + q, ON);
    await request({ status: "accepted", title: "Second one" });
    const [c] = await signedIn("sami");
    const live = await call("/board" + q, { ...ON, cookie: c });
    expect(live.headers.get("x-board-cache")).toBe(null);
    expect(await live.text()).toContain("Second one");
    const msg = await call("/board" + q, { ...ON, cookie: "zb_ok=saved" });
    expect(await msg.text()).toContain("Second one");
  });
  it("keeps only the list, items and the Pack, and nothing when it is off", async () => {
    const q = fresh();
    await call("/board/new" + q, ON);
    expect((await call("/board/new" + q, ON)).headers.get("x-board-cache")).toBe(null);
    const id = await request({ status: "accepted", title: "An item" });
    await call(`/board/${id}${q}`, ON);
    expect((await call(`/board/${id}${q}`, ON)).headers.get("x-board-cache")).toBe("hit");
    const q2 = fresh();
    await call("/board" + q2);
    expect((await call("/board" + q2)).headers.get("x-board-cache")).toBe(null);
  });
  it("a change anywhere makes every kept page stale at once: a hidden item is gone for visitors", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", title: "Spam to hide" });
    const q = fresh();
    expect(await (await call("/board" + q, ON)).text()).toContain("Spam to hide");
    expect(await (await call(`/board/${id}`, ON)).text()).toContain("Spam to hide");
    expect((await call(`/board/inbox/${id}/hide`, { ...ON, method: "POST", cookie: m })).status).toBe(303);
    const list = await call("/board" + q, ON);
    expect(list.headers.get("x-board-cache")).toBe(null);
    expect(await list.text()).not.toContain("Spam to hide");
    expect((await call(`/board/${id}`, ON)).status).toBe(404);
  });
  it("a refused change keeps the kept pages", async () => {
    const q = fresh();
    await call("/board" + q, ON);
    await call("/board/inbox/999/hide", { ...ON, method: "POST" });
    expect((await call("/board" + q, ON)).headers.get("x-board-cache")).toBe("hit");
  });
  it("a signed-out visitor's posts change nothing, so the kept pages stay", async () => {
    const id = await request({ status: "accepted", title: "An item" });
    const q = fresh();
    await call("/board" + q, ON);
    const vote = await call(`/board/${id}/vote`, { ...ON, method: "POST" });
    expect(vote.status).toBeLessThan(400);
    await call("/board/signin/email", { ...ON, method: "POST", form: { email: "someone@example.com" } });
    expect((await call("/board" + q, ON)).headers.get("x-board-cache")).toBe("hit");
    expect(await env.DB.prepare("SELECT value FROM settings WHERE key = 'page_v'").first()).toBe(null);
  });
});
