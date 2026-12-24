import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";

beforeEach(wipe);
const say = (id, cookie, body) => call(`/board/${id}/comment`, { method: "POST", cookie, form: { body } });
const count = async () => (await env.DB.prepare("SELECT COUNT(*) AS n FROM comments").first()).n;

describe("comments", () => {
  it("one thread, oldest first, developers tagged", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("nora");
    const [d] = await signedIn("kai", { github: "kai-dev" });
    expect((await say(id, c, "Please keep the hotkeys")).status).toBe(303);
    await say(id, d, "It goes in the input layer");
    const t = await (await call(`/board/${id}`)).text();
    expect(t.indexOf("Please keep the hotkeys")).toBeLessThan(t.indexOf("It goes in the input layer"));
    const dev = await env.DB.prepare("SELECT is_dev FROM comments ORDER BY id").all();
    expect(dev.results.map(r => r.is_dev)).toEqual([0, 1]);
    expect(t).toMatch(/kai<\/b><span class="tag">Developer<\/span>/);
  });
  it("a bare +1 is a vote, not a comment", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn();
    for (const b of ["+1", "Me too!", "same", "  + 1 "]) {
      const r = await say(id, c, b);
      const t = await r.text();
      expect(t).toContain("Vote instead: it counts, and you follow it");
      expect(t).toContain(`action="/board/${id}/vote"`);
    }
    expect(await count()).toBe(0);
  });
  it("30 a day", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn();
    for (let i = 0; i < 30; i++) await say(id, c, "note " + i);
    expect((await say(id, c, "one more")).status).toBe(429);
    expect(await count()).toBe(30);
  });
  it("a maintainer has no count", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    for (let i = 0; i < 31; i++) await say(id, c, "note " + i);
    expect(await count()).toBe(31);
  });
  it("a claimer's comment keeps the claim alive", async () => {
    const id = await request({ status: "progress" });
    const [d, pid] = await signedIn("kai", { github: "kai-dev" });
    await env.DB.batch([
      env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
      env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, pid),
    ]);
    await say(id, d, "Pushed a draft");
    expect((await env.DB.prepare("SELECT last_activity FROM claims").first()).last_activity).toBeGreaterThan(1);
  });
  it("closed and merged requests take no comments; signed out goes to sign-in", async () => {
    const closed = await request({ status: "closed" });
    const [c] = await signedIn();
    expect((await say(closed, c, "hello")).status).toBe(400);
    const open = await request({ status: "accepted" });
    expect((await say(open, null, "hello")).headers.get("location")).toBe(`/board/signin?return=%2Fboard%2F${open}`);
    expect(await count()).toBe(0);
  });
});
