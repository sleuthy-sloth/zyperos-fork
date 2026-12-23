// "Planned for": a maintainer tags a request with the version it should come in.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { planChoices } from "../src/plans.js";

let m, rc, reporter;
beforeEach(async () => {
  await wipe();
  [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
  [rc, reporter] = await signedIn("dario");
});
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const plan = (id, v, cookie = m) => call(`/board/${id}/plan`, { method: "POST", cookie, form: { planned_for: v } });
const text = r => r.text();

describe("setting the version", () => {
  it("a maintainer plans a request for a version, and its history says so", async () => {
    const id = await request({ status: "accepted" });
    expect((await plan(id, "1.1.3")).status).toBe(303);
    expect((await one("SELECT planned_for FROM requests WHERE id = ?", id)).planned_for).toBe("1.1.3");
    expect((await one("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC", id)).text).toBe("Planned for 1.1.3");
  });
  it("takes a far version too, and a v in front", async () => {
    const id = await request({ status: "accepted" });
    await plan(id, "v1.2.0");
    expect((await one("SELECT planned_for FROM requests WHERE id = ?", id)).planned_for).toBe("1.2.0");
  });
  it("moving it says from where, and clearing it says it is no longer planned", async () => {
    const id = await request({ status: "accepted" });
    await plan(id, "1.1.3");
    await plan(id, "1.1.4");
    expect((await one("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC", id)).text).toBe("Moved from 1.1.3 to 1.1.4");
    await plan(id, "");
    expect((await one("SELECT planned_for FROM requests WHERE id = ?", id)).planned_for).toBe(null);
    expect((await one("SELECT text FROM events WHERE request_id = ? ORDER BY id DESC", id)).text).toBe("No longer planned for 1.1.4");
  });
  it("refuses what is not a version, and changes nothing", async () => {
    const id = await request({ status: "accepted" });
    await plan(id, "1.1.3");
    for (const bad of ["soon", "1.1", "1.1.3-rc.1", "1.1.3; DROP", "99999.1.1"]) await plan(id, bad);
    expect((await one("SELECT planned_for FROM requests WHERE id = ?", id)).planned_for).toBe("1.1.3");
  });
  it("is for maintainers only", async () => {
    const id = await request({ status: "accepted", person_id: reporter });
    expect((await plan(id, "1.1.3", rc)).status).toBe(404);
    expect((await call(`/board/${id}/plan`, { method: "POST", form: { planned_for: "1.1.3" } })).status).toBe(404);
    expect((await one("SELECT planned_for FROM requests WHERE id = ?", id)).planned_for).toBe(null);
  });
});

describe("the choices", () => {
  it("offers the next patches and the next minor after the newest release", async () => {
    expect(await planChoices({ ...env, VERSIONS: "1.1.2,1.1.3-rc.1" })).toEqual(["1.1.3", "1.1.4", "1.2.0"]);
  });
  it("adds versions already planned, in order", async () => {
    const id = await request({ status: "accepted" });
    await plan(id, "2.0.0");
    expect(await planChoices({ ...env, VERSIONS: "1.1.2" })).toEqual(["1.1.3", "1.1.4", "1.2.0", "2.0.0"]);
  });
});

describe("where people see it", () => {
  it("the request shows it to everyone, linked to the version's page", async () => {
    const id = await request({ status: "accepted" });
    await plan(id, "1.1.3");
    const page = await text(await call(`/board/${id}`));
    expect(page).toContain(`href="/board/v/1.1.3"`);
    expect(page).toContain("Planned for 1.1.3");
  });
  it("the board's rows show it, and the board narrows to one version", async () => {
    const a = await request({ status: "accepted", title: "Planned one" });
    await request({ status: "accepted", title: "Not planned" });
    await plan(a, "1.1.3");
    const all = await text(await call("/board"));
    expect(all).toContain("1.1.3");
    const only = await text(await call("/board?v=1.1.3"));
    expect(only).toContain("Planned one");
    expect(only).not.toContain("Not planned");
    expect(only).toContain(`<option value="1.1.3" selected`);
  });
  it("a released request shows the release, not the plan", async () => {
    const id = await request({ status: "accepted" });
    await plan(id, "1.1.3");
    await env.DB.prepare("UPDATE requests SET status = 'released', released_in = '1.1.3' WHERE id = ?").bind(id).run();
    const page = await text(await call(`/board/${id}`));
    expect(page).not.toContain(`class="chip plan"`);
  });
  it("the maintainer box has the field with the choices", async () => {
    const id = await request({ status: "accepted" });
    const page = await text(await call(`/board/${id}`, { cookie: m }));
    expect(page).toContain(`action="/board/${id}/plan"`);
    expect(page).toMatch(/<datalist id="plans">[^]*1\.2\.0/);
    expect(await text(await call(`/board/${id}`, { cookie: rc }))).not.toContain(`/board/${id}/plan`);
  });
});

describe("the board's link to the next version", () => {
  const links = async (versions, o = {}) => ((await text(await call("/board", { envOver: { VERSIONS: versions }, ...o }))).match(/<p class="boardlinks">.*?<\/p>/) || [""])[0];
  it("goes to the first planned version that is not out yet", async () => {
    for (const v of ["1.1.2", "1.1.10", "1.1.3"]) await plan(await request({ status: "accepted" }), v);
    expect(await links("1.1.2,1.1.3-rc.1")).toContain('<a href="/board/v/1.1.3">Coming in 1.1.3</a>');
    // The release moves it on by itself, in number order
    expect(await links("1.1.3")).toContain('<a href="/board/v/1.1.10">Coming in 1.1.10</a>');
    expect(await links("1.1.10")).toBe("");
  });
  it("needs something people can see on the version's page", async () => {
    await plan(await request({ title: "Still new" }), "1.1.3");
    expect(await links("1.1.2")).toBe("");
  });
  it("shows before the first release too, and in the visitor's language", async () => {
    await plan(await request({ status: "accepted" }), "1.1.3");
    expect(await links("")).toContain("Coming in 1.1.3");
    expect(await links("1.1.2", { cookie: "zy_lang=pt-BR" })).toContain("O que vem na 1.1.3");
  });
});

describe("the version's page", () => {
  it("lists what is planned, by step, with how much is done", async () => {
    const a = await request({ status: "accepted", title: "Waiting one" });
    const b = await request({ status: "ready", title: "Testing one" });
    const c = await request({ status: "accepted", title: "Done one" });
    for (const id of [a, b, c]) await plan(id, "1.1.3");
    await env.DB.prepare("UPDATE requests SET ready_in = '1.1.3-rc.1' WHERE id = ?").bind(b).run();
    await env.DB.prepare("UPDATE requests SET status = 'released', released_in = '1.1.3' WHERE id = ?").bind(c).run();
    const r = await call("/board/v/1.1.3", { envOver: { VERSIONS: "1.1.2" } });
    expect(r.status).toBe(200);
    const page = await r.text();
    expect(page).toContain("<h1>1.1.3</h1>");
    expect(page).toContain("1 of 3 done");
    expect(page.indexOf("Testing one")).toBeLessThan(page.indexOf("Waiting one"));
    expect(page).toContain("Done one");
  });
  it("after the release, what did not make it shows as not in it", async () => {
    const a = await request({ status: "accepted", title: "Late one" });
    await plan(a, "1.1.3");
    const page = await text(await call("/board/v/1.1.3", { envOver: { VERSIONS: "1.1.3" } }));
    expect(page).toContain("Not in 1.1.3");
    expect(page).toContain("Late one");
  });
  it("hides closed, hidden and new requests from people signed out", async () => {
    const n = await request({ title: "A new one" });
    const h = await request({ status: "accepted", title: "A hidden one" });
    await plan(n, "1.1.3"); await plan(h, "1.1.3");
    await env.DB.prepare("UPDATE requests SET status = 'hidden' WHERE id = ?").bind(h).run();
    const page = await text(await call("/board/v/1.1.3"));
    expect(page).not.toContain("A new one");
    expect(page).not.toContain("A hidden one");
    expect(page).toContain("Nothing is planned for 1.1.3 yet.");
  });
  it("answers 404 for what is not a version", async () => {
    expect((await call("/board/v/soon")).status).toBe(404);
  });
});

describe("a released version's page", () => {
  it("lists what came in it, planned or not", async () => {
    const a = await request({ status: "released", title: "Came without a plan" });
    await env.DB.prepare("UPDATE requests SET released_in = '1.1.2' WHERE id = ?").bind(a).run();
    const t = await (await call("/board/v/1.1.2")).text();
    expect(t).toContain("Came without a plan");
    expect(t).not.toContain("Nothing is planned for 1.1.2 yet.");
  });
});

describe("a released version's credits from the release notes", () => {
  const credit = (name, kind, item, pid) => env.DB.prepare("INSERT INTO past_credits (name, provider, provider_id, release, kind, item) VALUES (?, 'discord', ?, '1.1.2', ?, ?)").bind(name, pid, kind, item).run();
  it("lists each entry once, with a short title and who asked", async () => {
    await credit("Joshua", "idea", "LED Lights and the FN Switch", "1");
    await credit("Ben-Igel", "idea", "LED Lights and the FN Switch (above). Asked for by Joshua on Discord.", "2");
    await credit("Ben-Igel", "bug", "PortMaster's own menu moves at each press. Reported by Ben-Igel on Discord.", "2");
    await credit("JustPoweredOn", "code", "Korean", "3");
    await credit("Old", "idea", "Something from 1.1.1", "4");
    await env.DB.prepare("UPDATE past_credits SET release = '1.1.1' WHERE name = 'Old'").run();
    const t = await (await call("/board/v/1.1.2", { envOver: { VERSIONS: "1.1.2" } })).text();
    const notes = t.match(/<section class="vnotes"[\s\S]*?<\/section>/)[0];
    expect((notes.match(/LED Lights and the FN Switch/g) || []).length).toBe(1);
    expect(notes).toContain("Asked for by Joshua and Ben-Igel");
    expect(notes).toContain("own menu moves at each press</b>");
    expect(notes).not.toContain("Reported by Ben-Igel on Discord.");
    expect(notes).toContain("Reported by Ben-Igel");
    expect(notes).toContain("By JustPoweredOn");
    expect(notes).not.toContain("Something from 1.1.1");
    expect(notes).toContain('href="https://github.com/tarikbc/ZyperOS/releases/tag/v1.1.2"');
    expect(t).not.toContain("Nothing is planned for 1.1.2 yet.");
  });
  it("a version with no credits has no notes part", async () => {
    expect(await (await call("/board/v/1.1.3", { envOver: { VERSIONS: "1.1.3" } })).text()).not.toContain('class="vnotes"');
  });
});

describe("a notes line linked to its item", () => {
  it("shows once, as the item, even with another title", async () => {
    const id = await request({ status: "released", title: "A short press on POWER locks the screen while music plays" });
    await env.DB.prepare("UPDATE requests SET released_in = '1.1.2' WHERE id = ?").bind(id).run();
    await env.DB.prepare("INSERT INTO past_credits (name, provider, provider_id, release, kind, item, request_id) VALUES ('r00zxx', 'discord', '9', '1.1.2', 'idea', 'POWER while music or a video plays', ?), ('Jason3x', 'github', '7', '1.1.2', 'code', 'ZyperOS Installer for Android', NULL)").bind(id).run();
    const t = await (await call("/board/v/1.1.2", { envOver: { VERSIONS: "1.1.2" } })).text();
    const notes = t.match(/<section class="vnotes"[\s\S]*?<\/section>/)[0];
    expect(notes).not.toContain("POWER while music or a video plays");
    expect(notes).toContain("ZyperOS Installer for Android");
  });
});

