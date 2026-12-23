// The Control Room's feature table: what the repository's file and the Board's
// own state make of each square, and what the page draws of it.
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { model, confirmed } from "../src/features.js";
import { view, label, OPEN } from "../public/board/features.mjs";
import { controlRoomData } from "../src/control-room.js";
import real from "../../docs/feature-matrix.json";

const FILE = { form: 2, handhelds: [{ id: "pixel2", name: "GKD Pixel 2", short: "Pixel 2", since: "1.0.0" }, { id: "g350", name: "BatleXP G350", short: "G350", since: "1.1.2" }, { id: "r46h", name: "R46H", short: "R46H", since: "1.1.2" }],
  rows: [
    { id: "rumble", group: "Controls", name: "Rumble", rule: "Yes where the profile's `rumble` is true", since: "1.1.1",
      how: [{ on: ["pixel2"], text: "its motor is on a line of the power chip (`src/device/pixel2_profile.c`, `.rumble`)" }, { on: ["r46h"], text: "nobody has felt it <yet>" }],
      cells: [{ on: ["pixel2"], state: "works" }, { on: ["g350"], state: "works", links: ["board/7"] }, { on: ["r46h"], state: "untried", why: "nobody has felt it yet", links: ["board/7"] }] },
    { id: "battery", group: "Power", name: "Saves before the battery cuts out", rule: "Yes where the profile has a voltage", since: "1.1.2",
      cells: [{ on: ["pixel2"], state: "waiting", why: "somebody measures how low its battery goes", links: ["board/9"] }, { on: ["g350"], state: "untried", why: "nobody tried", links: ["pull/40"] }, { on: ["r46h"], state: "none", why: "it has no gauge" }] },
  ] };
const room = (over = {}) => ({ pulls: [], items: [], said: [], final: "1.1.2", version: "1.1.3", by: { tests: { f: { rc: null } } }, newestMerge: 1, ...over });
const kind = (m, row, h) => m.rows.find(r => r.id === row).cells.find(c => c.on.includes(h)).kind;

describe("what a tester said on the Board", () => {
  it("a feature nobody tried is ready to test until somebody presses Works on its item", () => {
    expect(kind(model(FILE, room()), "rumble", "r46h")).toBe("today");
    const m = model(FILE, room({ said: [[7, 2]] }));
    expect(kind(m, "rumble", "r46h")).toBe("said");
    expect(m.rows[0].cells.find(c => c.on.includes("r46h")).links[0]).toMatchObject({ href: "/board/7", said: 2, says: "2 say it works" });
  });
  it("one that waits for a measurement turns too", () => {
    expect(kind(model(FILE, room()), "battery", "pixel2")).toBe("build");
    expect(kind(model(FILE, room({ said: [[9, 1]] })), "battery", "pixel2")).toBe("said");
  });
  it("a square that works stays as it is, and so does one whose link is a pull request", () => {
    const m = model(FILE, room({ said: [[7, 1], [40, 3]] }));
    expect(kind(m, "rumble", "g350")).toBe("works");
    expect(kind(m, "battery", "g350")).toBe("today");
    expect(kind(m, "battery", "r46h")).toBe("no");
  });
  it("is open work, counted first, and says who changes the table", () => {
    const m = model(FILE, room({ said: [[7, 1]] })), page = view(m, { show: "open", h: "r46h", row: "", cell: "", folds: [] });
    expect(OPEN[0]).toBe("said");
    expect(page).toContain('data-show="said" aria-pressed="false"><i class="fl k-said" aria-hidden="true"></i><span>A tester says it works</span><b>1</b>');
    expect(page).toContain("Somebody pressed Works on its item. Read what they wrote, then change the table.");
    expect(page).toContain('href="/board/7">Item #7 <span>1 says it works</span>');
  });
});

describe("How the table knows", () => {
  const open = u => view(model(FILE, room()), { show: "all", h: "", row: "rumble", cell: "", folds: [], ...u });
  it("gives the rule, then what the files say of each handheld", () => {
    const page = open();
    expect(page).toContain('<summary>How the table knows</summary><p lang="en">Yes where the profile&#39;s <code class="in">rumble</code> is true.</p><dl lang="en"><dt>Pixel 2</dt>');
    expect(page).toContain('<code class="in">src/device/pixel2_profile.c</code>');
  });
  it("never trusts the file's words as HTML", () => {
    expect(open()).toContain("Nobody has felt it &lt;yet&gt;");
    expect(open()).not.toContain("<yet>");
  });
  it("has no list for a row whose file gives none", () => {
    expect(view(model(FILE, room()), { show: "all", h: "", row: "battery", cell: "", folds: [] })).not.toContain("<dl");
  });
});

describe("the repository's own file", () => {
  it("draws whole: every square has a kind the page knows", () => {
    const m = model(real, room()), kinds = new Set([...OPEN, "works", "no"]);
    expect(m.handhelds.length).toBeGreaterThan(10);
    for (const r of m.rows) for (const c of r.cells) expect(kinds.has(c.kind), `${r.name}: ${c.kind}`).toBe(true);
    for (const h of ["", m.handhelds[0].id]) {
      const page = view(m, { show: "all", h, row: m.rows[0].id, cell: "", folds: ["works", "no"] });
      expect(page).not.toMatch(/undefined|\[object/);
    }
  });
});

describe("the label of a cell pointed at", () => {
  it("names the handheld and the feature, says the state in the page's words and gives the reason a press shows", () => {
    const m = model(FILE, room());
    const tip = label(m, "rumble", "r46h");
    expect(tip).toContain('<b>R46H, <span lang="en">Rumble</span></b>');
    expect(tip).toContain(`<span>${m.words.today}</span>`);
    expect(tip).toContain('<span class="fwhy" lang="en">Nobody has felt it yet.</span>');
    expect(label(model(FILE, room({ said: [[7, 1]] })), "rumble", "r46h")).toContain(`<span>${m.words.said}</span>`);
    // One that works has no reason: its state alone
    expect(label(m, "rumble", "pixel2")).toBe(`<div class="ftip" id="ftip" role="tooltip"><b>Pixel 2, <span lang="en">Rumble</span></b><span>${m.words.works}</span></div>`);
    expect(label(m, "rumble", "none")).toBe("");
  });
  it("is the cell's only words under the pointer: the browser's own tooltip is not there too", () => {
    expect(view(model(FILE, room()), { show: "all", h: "", row: "", cell: "", folds: [] })).not.toMatch(/class="fcell[^>]* title=/);
  });
});

describe("what is coming, and a port's material", () => {
  const SOON = { ...FILE, rows: [...FILE.rows,
    { id: "album", group: "Coming in 1.1.3", name: "Album", rule: "In work", coming: true, how: [],
      cells: [{ on: ["g350"], state: "coming", links: ["pull/1162", "board/57"] }, { on: ["pixel2"], state: "tried", why: "an earlier build was measured on one", links: ["pull/1162", "board/57"] }, { on: ["r46h"], state: "unbuilt", why: "its image cannot start it yet", links: ["pull/1162"] }] },
    { id: "meshnet", group: "Coming in 1.1.3", name: "Private Network", rule: "In work", coming: true, how: [], cells: [{ on: ["pixel2", "g350"], state: "coming", links: ["branch/mesh-net"] }, { on: ["r46h"], state: "works", text: "Has it already" }] },
    { id: "its-3d-model", group: "Material", name: "Its 3D model", rule: "Yes where its file is there", keep: true, how: [], cells: [{ on: ["pixel2", "g350", "r46h"], state: "works" }] }] };
  it("is in work while its pull request is open, waits for a build once that is merged, and a branch is in work", () => {
    expect(kind(model(SOON, room({ pulls: [{ n: 1162, draft: true }] })), "album", "g350")).toBe("work");
    expect(kind(model(SOON, room()), "album", "g350")).toBe("build");
    const m = model(SOON, room());
    expect(kind(m, "meshnet", "g350")).toBe("work");
    expect(m.rows.find(r => r.id === "meshnet").cells[0].links[0]).toMatchObject({ href: "https://github.com/tarikbc/ZyperOS/tree/mesh-net", text: "mesh-net", live: true });
    expect(kind(m, "meshnet", "r46h")).toBe("works");
  });
  it("a try on record is somebody's word, with its own words for what is left", () => {
    const m = model(SOON, room({ pulls: [{ n: 1162 }] }));
    expect(kind(m, "album", "pixel2")).toBe("said");
    expect(kind(m, "album", "r46h")).toBe("work");
    const page = view(m, { show: "open", h: "", row: "album", cell: "pixel2", folds: [] });
    expect(page).toContain(m.words.closeTried);
    expect(page).not.toContain(m.words.closeSaid);
  });
  it("a port's material is in sight with no open work, and each group names what it folds", () => {
    const m = model(SOON, room({ said: [[9, 1]] })), page = view(m, { show: "open", h: "", row: "", cell: "", folds: [] });
    expect(page).toContain('data-row="its-3d-model"');
    // Rumble works on two and is ready to test on one: open. Nothing here is folded but in a group of its own
    const calm = model({ ...SOON, rows: [...SOON.rows, { id: "speakers", group: "Sound", name: "Speakers", rule: "r", how: [], cells: [{ on: ["pixel2", "g350", "r46h"], state: "works" }] }] }, room());
    const quiet = view(calm, { show: "open", h: "", row: "", cell: "", folds: [] });
    expect(quiet).not.toContain('data-row="speakers"');
    expect(quiet).toMatch(new RegExp(`<tr class="fg"><th[^>]*>Sound</th></tr><tr class="fmore">.*${calm.words.folded}.*Speakers`));
    expect(view(calm, { show: "all", h: "", row: "", cell: "", folds: [] })).toContain('data-row="speakers"');
    expect(view(calm, { show: "all", h: "", row: "", cell: "", folds: [] })).not.toContain("fmore");
  });
});

describe("the Board's side", () => {
  beforeEach(wipe);
  it("the Control Room reads who pressed Works, and a press makes it read again", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), [c, sami] = await signedIn("sami");
    const id = await request({ status: "released" });
    expect((await controlRoomData(env, null)).said).toEqual([]);
    const before = (await env.DB.prepare("SELECT n FROM changes WHERE id = 1").first()).n;
    await call(`/board/${id}/works`, { method: "POST", cookie: c });
    expect((await env.DB.prepare("SELECT n FROM changes WHERE id = 1").first()).n).toBeGreaterThan(before);
    const data = await controlRoomData(env, null);
    expect(data.said).toEqual([[id, 1]]);
    expect(kind(model({ ...FILE, rows: [{ ...FILE.rows[0], cells: [{ on: ["r46h"], state: "untried", links: [`board/${id}`] }, { on: ["pixel2", "g350"], state: "works" }] }] }, data), "rumble", "r46h")).toBe("said");
    void m; void sami;
  });
  // Before the table is kept for this main: the Worker's cache outlives a test
  it("says nothing to keep when GitHub gives no file", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    vi.stubGlobal("fetch", async () => new Response("", { status: 404 }));
    const r = await call("/board/control-room/features?v=x", { cookie: c, envOver: { FEATURES_AT: "https://example.test/none" } });
    expect(await r.json()).toEqual({ none: true });
    expect(r.headers.get("cache-control")).toBe("no-store");
    vi.unstubAllGlobals();
  });
  it("the page has the panel's frame alone, and the table comes from its own address by its version", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true }), [other] = await signedIn("sami");
    const asked = [];
    vi.stubGlobal("fetch", async u => { asked.push(String(u)); return new Response(JSON.stringify(FILE)); });
    const page = await (await call("/board/control-room", { cookie: c })).text();
    const src = page.match(/<section class="panel feats" id="features" data-src="(\/board\/control-room\/features\?v=[a-z0-9]+)"/)[1];
    // The page did not wait for GitHub's file, and carries no table
    expect(asked.filter(u => u.includes("feature-matrix"))).toEqual([]);
    expect(page).not.toContain("fcell");
    const r = await call(src, { cookie: c }), data = await r.json();
    expect(r.headers.get("cache-control")).toBe("private, max-age=86400");
    expect(data.model.rows.map(x => x.id)).toEqual(["rumble", "battery"]);
    expect(data.note).toContain("2");
    expect(src.endsWith("v=" + data.v)).toBe(true);
    expect((await call(src, { cookie: other })).status).toBe(404);
    // A press of Works moves the version, so an open page asks again
    const id = await request({ status: "released" });
    await call(`/board/${id}/works`, { method: "POST", cookie: other });
    expect(await (await call("/board/control-room", { cookie: c })).text()).not.toContain(`data-src="${src}"`);
    vi.unstubAllGlobals();
  });
  it("lists them for the Control Room's tool, and nothing when GitHub gives no file", async () => {
    const answer = r => vi.stubGlobal("fetch", async () => r());
    answer(() => new Response("", { status: 404 }));
    expect(await confirmed(room({ newestMerge: 9001 }), env)).toEqual([]);
    answer(() => new Response(JSON.stringify(FILE)));
    expect(await confirmed(room({ newestMerge: 9002, said: [[7, 1]] }), env)).toEqual([{ feature: "Rumble", handhelds: ["R46H"], items: ["/board/7"] }]);
    vi.unstubAllGlobals();
  });
});
