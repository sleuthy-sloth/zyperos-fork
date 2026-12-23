import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn } from "./helpers.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const DRAFT = { kind: "idea", title: "Cover art: box, screenshot or title", body: "Box art looks busy.", handheld: "GKD Pixel 2", area: "firmware",
  origin_provider: "github", origin_id: "1234", origin_name: "trebol", origin_url: "https://github.com/tarikbc/ZyperOS/issues/916" };
const send = (items, token = "imp") => worker.fetch(new Request("https://zyperos.com/board/admin/import", { method: "POST", body: JSON.stringify(items),
  headers: { Authorization: "Bearer " + token, "content-type": "application/json" } }), { ...env, ORIGIN: "https://zyperos.com", IMPORT_TOKEN: "imp" }, { waitUntil() {} });

describe("the import", () => {
  it("needs the token", async () => {
    expect((await send([DRAFT], "nope")).status).toBe(401);
    const r = await worker.fetch(new Request("https://zyperos.com/board/admin/import", { method: "POST", body: "[]", headers: { Authorization: "Bearer " } }), { ...env, IMPORT_TOKEN: "" }, { waitUntil() {} });
    expect(r.status).toBe(401);
  });
  it("makes drafts, once per source", async () => {
    expect(await (await send([DRAFT, DRAFT])).json()).toEqual({ created: 1, skipped: 1 });
    expect(await (await send([DRAFT])).json()).toEqual({ created: 0, skipped: 1 });
    expect(await one("SELECT status, origin_name FROM requests")).toEqual({ status: "draft", origin_name: "trebol" });
  });
  it("takes a GitHub source only by account id", async () => {
    const r = await send([{ ...DRAFT, origin_id: "trebol" }]);
    expect(r.status).toBe(400);
    expect(await one("SELECT COUNT(*) AS n FROM requests")).toEqual({ n: 0 });
  });
  it("drafts show to maintainers only, never in lists", async () => {
    await send([DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    const [c] = await signedIn("someone");
    expect((await call(`/board/${id}`, { cookie: c })).status).toBe(404);
    expect(await (await call("/board?f=new", { cookie: c })).text()).not.toContain("Cover art");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const t = await (await call("/board/inbox?drafts=1", { cookie: m })).text();
    expect(t).toContain("Cover art: box, screenshot or title");
    expect(t).toContain(`<p class="meta"><span class="itemno">#${id}</span> Idea`);
  });
  it("Tarik edits, then publishes: on the board, with where it came from", async () => {
    await send([DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { title: "Choose the cover art: box, screenshot or title", body: "Box art looks busy on a small screen.", action: "publish" } });
    expect(await one("SELECT status, title FROM requests WHERE id = ?", id)).toEqual({ status: "accepted", title: "Choose the cover art: box, screenshot or title" });
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toContain("from trebol on GitHub");
    // The repository's issues are off, so no link to the issue itself
    expect(t).not.toContain('href="https://github.com/tarikbc/ZyperOS/issues/916"');
    expect(t).toContain("Moved here from GitHub");
  });
  it("discard hides it", async () => {
    await send([DRAFT]);
    const id = (await one("SELECT id FROM requests")).id;
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: m, form: { action: "discard" } });
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "hidden" });
  });
});

describe("votes and follows from the old threads", () => {
  const D = { ...DRAFT, origin_provider: "discord", origin_id: "111", origin_url: "https://discord.com/channels/1/22" };
  it("wait for each person, and come at their first sign-in: a reaction is a vote and a follow, a reply a follow", async () => {
    await send([{ ...D, voters: [{ provider: "discord", id: "555" }, { provider: "discord", id: "111" }], followers: [{ provider: "discord", id: "777" }] }]);
    const id = (await one("SELECT id FROM requests")).id;
    // The author's own id is left out: the author already owns and follows it
    expect((await one("SELECT COUNT(*) AS n FROM pending_interest")).n).toBe(2);
    const { applyInterest } = await import("../src/imports.js");
    const [, p] = await signedIn("fan");
    await applyInterest(env.DB, p, "discord", "555");
    expect(await one("SELECT COUNT(*) AS n FROM votes WHERE request_id = ? AND person_id = ?", id, p)).toEqual({ n: 1 });
    expect(await one("SELECT COUNT(*) AS n FROM follows WHERE request_id = ? AND person_id = ?", id, p)).toEqual({ n: 1 });
    const [, q] = await signedIn("asker");
    await applyInterest(env.DB, q, "discord", "777");
    expect(await one("SELECT COUNT(*) AS n FROM votes WHERE person_id = ?", q)).toEqual({ n: 0 });
    expect(await one("SELECT COUNT(*) AS n FROM follows WHERE person_id = ?", q)).toEqual({ n: 1 });
    expect((await one("SELECT COUNT(*) AS n FROM pending_interest")).n).toBe(0);
  });
  it("someone already on the Board gets it at the import", async () => {
    const [, p] = await signedIn("early");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('github', '9001', ?)").bind(p).run();
    await send([{ ...DRAFT, voters: [{ provider: "github", id: "9001" }] }]);
    expect(await one("SELECT COUNT(*) AS n FROM votes WHERE person_id = ?", p)).toEqual({ n: 1 });
    expect((await one("SELECT COUNT(*) AS n FROM pending_interest")).n).toBe(0);
  });
  it("a second run adds new people to the same item, once", async () => {
    await send([{ ...D, voters: [{ provider: "discord", id: "555" }] }]);
    await send([{ ...D, voters: [{ provider: "discord", id: "555" }, { provider: "discord", id: "556" }] }]);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(1);
    expect((await one("SELECT COUNT(*) AS n FROM pending_interest")).n).toBe(2);
  });
  it("refuses a person that is not a Discord or GitHub account number", async () => {
    expect((await send([{ ...D, voters: [{ provider: "email", id: "a@b.co" }] }])).status).toBe(400);
    expect((await send([{ ...D, followers: [{ provider: "discord", id: "12; DROP" }] }])).status).toBe(400);
    expect((await one("SELECT COUNT(*) AS n FROM requests")).n).toBe(0);
  });
});

describe("a source on GitHub", () => {
  it("names the person, without a link to the issue (the repository's issues are off)", async () => {
    const { originLine } = await import("../src/imports.js");
    const gh = String(originLine({ origin_provider: "github", origin_name: "Trebolero", origin_url: "https://github.com/tarikbc/ZyperOS/issues/916" }));
    expect(gh).toContain("from Trebolero on GitHub");
    expect(gh).not.toContain("github.com/tarikbc/ZyperOS/issues");
    const dc = String(originLine({ origin_provider: "discord", origin_name: "megamind", origin_url: "https://discord.com/channels/1/2/3" }));
    expect(dc).toContain('href="https://discord.com/channels/1/2/3"');
  });
});

describe("items from a release's notes", () => {
  const notesItem = o => ({ kind: "idea", title: "Same Buttons", body: "Same Buttons: in a two-player game... Asked for by Davistoa on Discord.", origin_provider: "discord", origin_id: "123456789012345678",
    origin_name: "Davistoa", origin_url: "https://github.com/tarikbc/ZyperOS/releases/tag/v1.1.2#:~:text=Same%20Buttons", released_in: "1.1.2", voters: [{ provider: "discord", id: "223456789012345678" }], ...o });
  it("come in released in that version, credited to the notes, with their votes", async () => {
    expect(await (await send([notesItem()])).json()).toEqual({ created: 1, skipped: 0 });
    const r = await env.DB.prepare("SELECT id, status, released_in, person_id, origin_name FROM requests").first();
    expect(r).toMatchObject({ status: "released", released_in: "1.1.2", person_id: null, origin_name: "Davistoa" });
    const ev = (await env.DB.prepare("SELECT text FROM events WHERE request_id = ? ORDER BY id").bind(r.id).all()).results.map(e => e.text);
    expect(ev).toEqual(["From the 1.1.2 release notes", "Released in 1.1.2"]);
    expect(await env.DB.prepare("SELECT COUNT(*) AS n FROM pending_interest WHERE request_id = ? AND vote = 1").bind(r.id).first()).toEqual({ n: 1 });
    expect(await (await send([notesItem()])).json()).toEqual({ created: 0, skipped: 1 });
  });
  it("refuses a released_in that is not a version", async () => {
    expect((await send([notesItem({ released_in: "soon" })])).status).toBe(400);
  });
  it("a notes line with its own item shows once, as the item", async () => {
    await send([notesItem()]);
    await env.DB.prepare("INSERT INTO past_credits (name, provider, provider_id, release, kind, item) VALUES ('Davistoa', 'discord', '123456789012345678', '1.1.2', 'idea', 'Same Buttons'), ('Jason3x', 'github', '7', '1.1.2', 'code', 'ZyperOS Installer for Android')").run();
    const t = await (await call("/board/v/1.1.2", { envOver: { VERSIONS: "1.1.2" } })).text();
    const notes = t.match(/<section class="vnotes"[\s\S]*?<\/section>/)[0];
    expect(notes).not.toContain("Same Buttons");
    expect(notes).toContain("ZyperOS Installer for Android");
    expect(t).toMatch(/<b>Same Buttons<\/b>|<\/span> Same Buttons</);
  });
});

