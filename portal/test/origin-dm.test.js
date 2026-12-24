// A post from someone with no Board account, linked to their Discord
// account (Zyper's /bug and /idea forms, the imports): Zyper DMs them each
// step a reporter or a follower hears, with the link and how to follow it
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person } from "./helpers.js";
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const DID = "1194297103669796864";
let sent;
beforeEach(() => {
  sent = [];
  vi.spyOn(globalThis, "fetch").mockImplementation(async (url, init = {}) => {
    const u = String(url);
    if (u.endsWith("/users/@me/channels")) { sent.push({ to: JSON.parse(init.body).recipient_id }); return Response.json({ id: "dm1" }); }
    if (u.includes("/channels/dm1/messages")) { sent.at(-1).content = JSON.parse(init.body).content; return Response.json({ id: "m" }); }
    return Response.json({});
  });
});
const accept = (id, c) => call(`/board/inbox/${id}/accept`, { method: "POST", cookie: c, envOver: { DISCORD_TOKEN: "b" } });

describe("a reporter with no Board account hears on Discord", () => {
  it("is DMed on Accept, with the link and how to follow it", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "new", title: "Stream the screen", origin_provider: "discord", origin_id: DID, origin_name: "Superior" });
    expect((await accept(id, m)).status).toBe(303);
    expect(sent).toHaveLength(1);
    expect(sent[0].to).toBe(DID);
    expect(sent[0].content).toContain("Accepted. Your request is on the board now.");
    expect(sent[0].content).toContain(`https://zyperos.com/board/${id}`);
    expect(sent[0].content).toContain("Sign in to the Board with Discord to follow it, or to turn these messages off");
  });
  it("not when the post has a Board account (that one hears as before), nor from GitHub", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const p = await person("ben");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '555555555555555555', ?)").bind(p).run();
    const a = await request({ status: "new", person_id: p, origin_provider: "discord", origin_id: DID });
    await accept(a, m);
    expect(sent.map(x => x.to)).toEqual(["555555555555555555"]);
    const b = await request({ status: "new", origin_provider: "github", origin_id: "12345" });
    await accept(b, m);
    expect(sent).toHaveLength(1);
  });
  it("hears later steps that followers hear, too", async () => {
    const { notify } = await import("../src/notify.js");
    const id = await request({ status: "accepted", origin_provider: "discord", origin_id: DID });
    const waits = [];
    await notify({ ...env, DISCORD_TOKEN: "b", ORIGIN: "https://zyperos.com" }, { waitUntil: p => waits.push(p) }, id, "Released in 1.1.3.", { to: "followers", origin: true });
    await Promise.all(waits);
    expect(sent).toHaveLength(1);
    expect(sent[0].content).toContain("Released in 1.1.3.");
  });
  it("is DMed when a maintainer asks for something, but not when a developer does", async () => {
    const ask = (id, c) => call(`/board/${id}/ask`, { method: "POST", cookie: c, form: { need: "logs" }, envOver: { DISCORD_TOKEN: "b" } });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", kind: "bug", origin_provider: "discord", origin_id: DID });
    expect((await ask(id, m)).status).toBe(303);
    expect(sent).toHaveLength(1);
    expect(sent[0].to).toBe(DID);
    expect(sent[0].content).toContain(`asks you about \\#${id}: your logs. Open the page to answer.`);
    expect(sent[0].content).toContain(`https://zyperos.com/board/${id}`);
    const id2 = await request({ status: "accepted", kind: "bug", origin_provider: "discord", origin_id: DID });
    const [d, did] = await signedIn("dev", { github: "dev" });
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id2),
      env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id2, did)]);
    await ask(id2, d);
    expect((await env.DB.prepare("SELECT asked FROM requests WHERE id = ?").bind(id2).first()).asked).toBe("logs");
    expect(sent).toHaveLength(1);
  });
  it("never for a notice that names someone else, such as a claim", async () => {
    const id = await request({ status: "accepted", origin_provider: "discord", origin_id: DID });
    const [d] = await signedIn("dev", { github: "dev" });
    await call(`/board/${id}/claim`, { method: "POST", cookie: d, envOver: { DISCORD_TOKEN: "b" } });
    expect(sent).toHaveLength(0);
  });
});

