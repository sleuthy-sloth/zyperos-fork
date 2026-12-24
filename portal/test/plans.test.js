// "Planned for": a maintainer tags a request with the version it should come in.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { planChoices, versionItems, builtOf } from "../src/plans.js";
import { inMain, requestById } from "../src/db.js";
import { controlRoomData } from "../src/control-room.js";
import { toolToken, session, tool } from "./oauth-helpers.js";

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
    // One is ready to test and one is out: both are built
    expect(page).toContain("2 of 3 built");
    expect(page.indexOf("Testing one")).toBeLessThan(page.indexOf("Waiting one"));
    expect(page).toContain("Done one");
    expect(page).toContain("</span>Waiting one</span>");
    expect(page).toContain(` · #${a}</span><span class="pmeta">`);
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

describe("what is built of a version", () => {
  const NEXT = { envOver: { VERSIONS: "1.1.2" } };
  let number = 900;
  // An item planned for 1.1.3, with its pull requests as "fixes merged"
  async function planned(title, status, ...prs) {
    const id = await request({ status, title });
    await env.DB.prepare("UPDATE requests SET planned_for = '1.1.3', ready_in = ? WHERE id = ?").bind(status === "ready" ? "1.1.3-rc.1" : null, id).run();
    for (const x of prs) { const [rel, state] = x.split(" "); await env.DB.prepare("INSERT INTO prs (number, request_id, rel, state) VALUES (?, ?, ?, ?)").bind(++number, id, rel, state).run(); }
    return id;
  }
  // The page's count, and the titles of each group
  async function page(cookie, o = NEXT) {
    const t = await text(await call("/board/v/1.1.3", { ...o, cookie }));
    const groups = Object.fromEntries([...t.matchAll(/<section class="vgroup"><h2>([^<]+) <span class="n">(\d+)<\/span><\/h2>(.*?)<\/section>/gs)].map(m => [m[1].trim(), [...m[3].matchAll(/<\/span>([^<]+)<\/span>\s*<span class="meta">/g)].map(x => x[1])]));
    return { t, says: (t.match(/<p class="vdone">.*?<b>([^<]+)<\/b>/s) || [])[1], width: (t.match(/<i style="width:(\d+)%"/) || [])[1], groups, order: Object.keys(groups) };
  }
  it("a merged fix is, with no linked pull request still open, a part of it too", async () => {
    await planned("Fix merged", "progress", "fixes merged");
    await planned("Fix and part merged", "accepted", "fixes merged", "part merged");
    await planned("Part still open", "progress", "fixes merged", "part open");
    await planned("Part a draft", "progress", "fixes merged", "part draft");
    await planned("Another fix open", "progress", "fixes merged", "fixes open");
    await planned("Only a part", "progress", "part merged");
    await planned("Nothing yet", "accepted");
    await planned("In a build", "ready", "fixes merged");
    await planned("Out already", "released");
    const p = await page();
    expect(p.says).toBe("4 of 9 built");
    expect(p.width).toBe("44");
    expect(p.t).toContain('aria-label="4 of 9 built"');
    expect(p.order).toEqual(["Ready to test", "In main", "In progress", "Accepted", "Released"]);
    expect(p.groups["In main"].sort()).toEqual(["Fix and part merged", "Fix merged"]);
    expect(p.groups["In progress"].sort()).toEqual(["Another fix open", "Only a part", "Part a draft", "Part still open"]);
    // Nothing is written for it
    expect((await one("SELECT COUNT(*) AS n FROM requests WHERE status = 'progress'")).n).toBe(5);
    expect((await one("SELECT COUNT(*) AS n FROM updates")).n).toBe(0);
  });
  it("is the same number for a visitor, a maintainer, the tool and the Control Room; New posts are in none", async () => {
    await planned("Fix merged", "progress", "fixes merged");
    await planned("Nothing yet", "accepted");
    await planned("A new one", "new", "fixes merged");
    const seen = await page(), all = await page(m);
    expect([seen.says, all.says]).toEqual(["1 of 2 built", "1 of 2 built"]);
    expect(seen.t).not.toContain("A new one");
    expect(all.groups.New).toEqual(["A new one"]);
    expect(all.groups["In main"]).toEqual(["Fix merged"]);
    // Only New ones: a visitor is told of nothing
    await env.DB.prepare("UPDATE requests SET status = 'new'").run();
    const none = await page();
    expect(none.says).toBeUndefined();
    expect(none.t).toContain("Nothing is planned for 1.1.3 yet.");
    await env.DB.prepare("UPDATE requests SET status = 'progress' WHERE title != 'A new one'").run();
    const tok = await toolToken(m), s = await session(tok), v = (await tool(tok, s.id, "version", { version: "1.1.3" })).data;
    expect(v).toMatchObject({ out: false, built: 1, total: 2, done: 0, in_main: [{ title: "Fix merged" }] });
    expect(v.items).toHaveLength(3);
    expect((await controlRoomData({ ...env, VERSIONS: "1.1.2" }, null)).by.release.f).toMatchObject({ done: 1, total: 2 });
  });
  it("once the version is out, the page says what came in it, as before", async () => {
    await planned("Fix merged", "progress", "fixes merged");
    await planned("In a build", "ready", "fixes merged");
    const id = await planned("Out already", "released");
    await env.DB.prepare("UPDATE requests SET released_in = '1.1.3' WHERE id = ?").bind(id).run();
    const p = await page(undefined, { envOver: { VERSIONS: "1.1.3" } });
    expect(p.says).toBe("1 of 3 done");
    expect(p.order).toEqual(["In 1.1.3", "Not in 1.1.3"]);
    expect(p.t).not.toContain("In main");
  });
  it("a version of 84 items with 14 fixes in main, two of the rest half merged", async () => {
    for (let i = 1; i <= 84; i++) await planned("Item " + i, "progress", ...(i <= 14 ? ["fixes merged"] : i <= 16 ? ["fixes merged", i === 15 ? "part open" : "fixes open"] : i <= 40 ? ["fixes open"] : i <= 50 ? ["part draft"] : []));
    const p = await page();
    expect(p.says).toBe("14 of 84 built");
    expect(p.width).toBe("17");
    expect(p.groups["In main"]).toHaveLength(14);
    expect(p.groups["In progress"]).toHaveLength(70);
  });
  it("the rule is one: over an item's list of pull requests as in the database, on the list and the item", async () => {
    const rel = ["fixes", "part"], state = ["open", "draft", "merged"], kinds = rel.flatMap(r => state.map(x => `${r} ${x}`));
    const sets = [[], ...kinds.map(k => [k]), ...kinds.flatMap(a => kinds.map(b => [a, b]))];
    const ids = [];
    for (const x of sets) ids.push(await planned("x", "progress", ...x));
    const rows = new Map((await versionItems(env, "1.1.3", null)).map(r => [r.id, r]));
    for (const [i, x] of sets.entries()) expect(!!rows.get(ids[i]).merged, x.join(" + ")).toBe(inMain(x.map(k => { const [r, s] = k.split(" "); return { rel: r, state: s }; })));
    expect(builtOf([...rows.values()]).built).toBe(sets.filter(x => x.includes("fixes merged") && !x.some(k => /open|draft/.test(k))).length);
    const half = await planned("Half", "progress", "fixes merged", "part open"), whole = await planned("Whole", "progress", "fixes merged");
    expect(!!(await requestById(env.DB, half)).merged).toBe(false);
    expect(await text(await call(`/board/${half}`))).not.toContain("The fix is merged.");
    expect(await text(await call(`/board/${whole}`))).toContain("The fix is merged. It comes in the next test build.");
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

