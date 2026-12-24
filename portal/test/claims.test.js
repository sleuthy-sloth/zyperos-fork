import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, person } from "./helpers.js";
import { expireClaims } from "../src/claims.js";
import { toolToken, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const act = (id, what, cookie) => call(`/board/${id}/${what}`, { method: "POST", cookie });
const told = async id => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(id).all()).results.map(r => r.text);
const DAY = 86400000;

describe("claiming", () => {
  it("only developers; a claim starts the work and tells followers", async () => {
    const id = await request({ status: "accepted" });
    const fan = await person("fan");
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
    const [c] = await signedIn("nora");
    expect((await act(id, "claim", c)).status).toBe(403);
    const [d] = await signedIn("kai", { github: "kai-dev" });
    expect((await act(id, "claim", d)).status).toBe(303);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await told(fan)).toEqual(["kai is working on it."]);
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toMatch(/<b>kai<\/b> works on it/);
  });
  it("on Needs design, the claim waits for a maintainer", async () => {
    const id = await request({ status: "accepted" });
    await env.DB.prepare("UPDATE requests SET needs_design = 1 WHERE id = ?").bind(id).run();
    const [d] = await signedIn("kai", { github: "kai-dev" });
    await act(id, "claim", d);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await (await call(`/board/${id}`)).text()).toContain("waits for a maintainer");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await act(id, "claim/approve", d)).status).toBe(404);
    await act(id, "claim/approve", m);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await one("SELECT approved FROM claims WHERE request_id = ?", id)).toEqual({ approved: 1 });
  });
  it("join, then letting go by the last person opens it again", async () => {
    const id = await request({ status: "accepted" });
    const [a] = await signedIn("kai", { github: "kai-dev" });
    const [b] = await signedIn("lumen", { github: "lumen" });
    await act(id, "claim", a);
    await act(id, "join", b);
    expect(await one("SELECT COUNT(*) AS n FROM claim_people WHERE request_id = ?", id)).toEqual({ n: 2 });
    await act(id, "letgo", a);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    await act(id, "letgo", b);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
  });
});

describe("expiry", () => {
  let id, kai;
  beforeEach(async () => {
    id = await request({ status: "accepted" });
    let c; [c, kai] = await signedIn("kai", { github: "kai-dev" });
    await act(id, "claim", c);
    id = Number(id);
  });
  const age = days => env.DB.prepare("UPDATE claims SET last_activity = ?").bind(Date.now() - days * DAY).run();
  it("warns once at day 11", async () => {
    await age(11.1);
    await expireClaims(env, { waitUntil() {} }, Date.now());
    await expireClaims(env, { waitUntil() {} }, Date.now());
    expect(await told(kai)).toEqual([`Your claim on #${id} ends in 3 days. A PR, a comment or Still on it keeps it.`]);
  });
  it("ends at day 14 and opens it again", async () => {
    await age(14.1);
    await expireClaims(env, { waitUntil() {} }, Date.now());
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
    expect((await env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC").bind(id).first()).text).toBe("Open again");
  });
  it("Still on it starts the 14 days again", async () => {
    await age(13);
    const s = await signedInAs(kai);
    await act(id, "still", s);
    await expireClaims(env, { waitUntil() {} }, Date.now() + 2 * DAY);
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 1 });
  });
});

import { startSession } from "../src/auth/session.js";
async function signedInAs(id) { return "zb_s=" + (await startSession(env, id)).match(/zb_s=([^;]+)/)[1]; }

describe("claims stay honest", () => {
  it("letting go of a claim you are not on changes nothing", async () => {
    const id = await request({ status: "accepted" });
    const [a] = await signedIn("kai", { github: "kai-dev" });
    const [b] = await signedIn("lumen", { github: "lumen" });
    await act(id, "claim", a);
    await act(id, "letgo", b);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 1 });
  });
  it("a blocked developer cannot claim, join or keep a claim", async () => {
    const id = await request({ status: "accepted" });
    const [a, aid] = await signedIn("kai", { github: "kai-dev" });
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(aid).run();
    expect((await act(id, "claim", a)).status).toBe(403);
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
  });
  it("blocking someone ends their claims", async () => {
    const id = await request({ status: "accepted" });
    const [a, aid] = await signedIn("kai", { github: "kai-dev" });
    await act(id, "claim", a);
    const spam = await request({ person_id: aid });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/${spam}/block`, { method: "POST", cookie: m });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
  });
  it("no claim or join on what is New, hidden, closed or released", async () => {
    const [a] = await signedIn("kai", { github: "kai-dev" });
    for (const status of ["new", "hidden", "closed", "released"]) {
      const id = await request({ status });
      await act(id, "claim", a);
      await act(id, "join", a);
    }
    expect(await one("SELECT COUNT(*) AS n FROM claim_people")).toEqual({ n: 0 });
  });
  it("closing or hiding a request ends its claim", async () => {
    const [a] = await signedIn("kai", { github: "kai-dev" });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted" });
    await act(id, "claim", a);
    await env.DB.prepare("UPDATE requests SET status = 'new' WHERE id = ?").bind(id).run();
    await call(`/board/inbox/${id}/hide`, { method: "POST", cookie: m });
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
  });
  it("a waiting claim ends after 14 days, or when a maintainer declines it", async () => {
    const [a] = await signedIn("kai", { github: "kai-dev" });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const x = await request({ status: "accepted" }), y = await request({ status: "accepted" });
    await env.DB.prepare("UPDATE requests SET needs_design = 1").run();
    await act(x, "claim", a); await act(y, "claim", a);
    await env.DB.prepare("UPDATE claims SET last_activity = ? WHERE request_id = ?").bind(Date.now() - 15 * DAY, x).run();
    await expireClaims(env, { waitUntil() {} }, Date.now());
    expect(await one("SELECT COUNT(*) AS n FROM claims WHERE request_id = ?", x)).toEqual({ n: 0 });
    expect((await act(y, "claim/decline", a)).status).toBe(404);
    await act(y, "claim/decline", m);
    expect(await one("SELECT COUNT(*) AS n FROM claims")).toEqual({ n: 0 });
  });
  it("a declined ask hears why: the design while it is needed, the maintainer once it is agreed", async () => {
    const [a, aid] = await signedIn("kai", { github: "kai-dev" }), [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const x = await request({ status: "accepted" }), y = await request({ status: "accepted" });
    await env.DB.prepare("UPDATE requests SET needs_design = 1").run();
    await act(x, "claim", a); await act(y, "claim", a);
    await act(x, "claim/decline", m);
    await act(y, "needs-design", m);
    await act(y, "claim/decline", m);
    expect(await told(aid)).toEqual([`Not yet: #${x} needs its design agreed before work starts.`, `Not yet: a maintainer did not approve the ask to work on #${y}.`]);
  });
});

describe("when the design is agreed", () => {
  const DESIGN = id => env.DB.prepare("UPDATE requests SET needs_design = 1 WHERE id = ?").bind(id).run();
  const lines = async id => (await env.DB.prepare("SELECT text, step FROM events WHERE request_id = ? ORDER BY id").bind(id).all()).results.map(e => [e.text, e.step]);
  const inbox = async cookie => (await call("/board/inbox", { cookie })).text();
  let m, id;
  beforeEach(async () => { [m] = await signedIn("tarik", { github: "tarikbc", maint: true }); id = await request({ status: "accepted", title: "The <lamp>" }); await DESIGN(id); });
  it("a maintainer's own claim starts at once: approved, in progress, one line in the history, and followers hear it once", async () => {
    const fan = await person("fan");
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
    await act(id, "claim", m);
    expect(await one("SELECT approved FROM claims WHERE request_id = ?", id)).toEqual({ approved: 0 });
    const before = (await lines(id)).length;
    await act(id, "needs-design", m);
    expect(await one("SELECT status, needs_design FROM requests WHERE id = ?", id)).toEqual({ status: "progress", needs_design: 0 });
    expect(await one("SELECT approved FROM claims WHERE request_id = ?", id)).toEqual({ approved: 1 });
    expect((await lines(id)).slice(before)).toEqual([["Design is agreed. tarik works on it", "progress"]]);
    expect(await told(fan)).toEqual(["tarik is working on it."]);
    expect(await inbox(m)).not.toContain("Asks to work on an item");
    expect(await (await call(`/board/${id}`, { headers: { "accept-language": "pt-BR" } })).text()).toContain("Design definido. tarik trabalha nisso");
  });
  it("it is the same whichever maintainer agreed the design, and that is one they hear of", async () => {
    const [b, bid] = await signedIn("ana", { github: "ana", maint: true });
    await act(id, "claim", b); await act(id, "needs-design", m);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "progress" });
    expect((await lines(id)).at(-1)[0]).toBe("Design is agreed. ana works on it");
    expect(await told(bid)).toEqual(["ana is working on it."]);
  });
  it("another person's claim stays an ask, which To review lists until it is approved", async () => {
    const [d] = await signedIn("kai", { github: "kai-dev" });
    await act(id, "claim", d);
    // Before that it waits for the design, not for an OK
    expect(await inbox(m)).not.toContain("Asks to work on an item");
    await act(id, "needs-design", m);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await one("SELECT approved FROM claims WHERE request_id = ?", id)).toEqual({ approved: 0 });
    expect((await lines(id)).at(-1)[0]).toBe("Design is agreed");
    const t = await inbox(m), list = t.split("Asks to work on an item")[1].split("</section>")[0];
    expect(list).toContain(`<a class="mini" href="/board/${id}"><span class="ti">The &lt;lamp&gt;</span><span class="minimeta">#${id} · kai asked to work on it · `);
    expect(t).not.toContain("Nothing to review");
    expect(await (await call(`/board/${id}`)).text()).toContain("Asked to work on it. It waits for a maintainer's OK.".replaceAll("'", "&#39;"));
    await act(id, "claim/approve", m);
    expect(await inbox(m)).not.toContain("Asks to work on an item");
  });
  it("with no claim, or turned on, it is its own line and nothing starts", async () => {
    await act(id, "needs-design", m);
    expect((await lines(id)).at(-1)[0]).toBe("Design is agreed");
    await act(id, "needs-design", m);
    expect((await lines(id)).at(-1)[0]).toBe("Needs design");
    expect(await one("SELECT status, needs_design FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", needs_design: 1 });
  });
  it("claimed again while it waits, the answer says since when it waits, on the page and to the tool", async () => {
    const [d, did] = await signedIn("kai", { github: "kai-dev" }), [e] = await signedIn("lumen", { github: "lumen" });
    await act(id, "claim", d);
    await env.DB.prepare("UPDATE claims SET created_at = ?").bind(Date.UTC(2026, 11, 22, 9)).run();
    const says = "Your request from 22 Dec waits for a maintainer's approval.";
    const r = await act(id, "claim", d);
    expect([r.status, (await r.text()).includes(says.replaceAll("'", "&#39;"))]).toEqual([409, true]);
    const tok = await toolToken(d), s = await session(tok), a = await tool(tok, s.id, "claim", { id });
    expect(JSON.stringify(a)).toContain("Your request from 22 Dec waits for a maintainer");
    expect(JSON.stringify(a)).not.toContain("did not change anything");
    // Another's claim is not theirs: as before
    expect((await act(id, "claim", e)).status).toBe(303);
    expect((await env.DB.prepare("SELECT person_id FROM claim_people").all()).results).toEqual([{ person_id: did }]);
  });
  it("an item with no Needs design is claimed as before, by a maintainer and a developer", async () => {
    const [d] = await signedIn("kai", { github: "kai-dev" });
    for (const [c, name] of [[m, "tarik"], [d, "kai"]]) {
      const x = await request({ status: "accepted" });
      await act(x, "claim", c);
      expect(await one("SELECT status FROM requests WHERE id = ?", x)).toEqual({ status: "progress" });
      expect((await lines(x)).slice(-1)).toEqual([[`${name} works on it`, "progress"]]);
      expect((await act(x, "claim", c)).status).toBe(403);
    }
  });
});
