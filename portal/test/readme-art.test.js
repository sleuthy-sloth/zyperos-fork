// The README's live pictures: what is on the Board now (light and dark), and
// the community's numbers, which the timer asks for once an hour and keeps
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, vote, person, signedIn } from "./helpers.js";
import { meter } from "./rows.js";
import { VOTES, allVotes, setStatus } from "../src/db.js";
import { boardNow, boardNowKept, boardNowSvg, layout, communitySvg, communityNumbers, refreshCommunity, fitLines, short, clean } from "../src/readme.js";
import { COMMUNITY_ART } from "../src/gen/readme-art.js";
import { RELEASE_IMAGES } from "../src/gen/devices.js";
import { cardImageDownloads } from "../src/github.js";
import worker from "../src/index.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const PNG = [0x89, 0x50, 0x4e, 0x47];
const HOUR = 3600000;
let voters = 0;
async function votes(id, n) { for (let i = 0; i < n; i++) await vote(id, await person(`voter${++voters}`)); }
// When the item came to its step
const stepAt = (id, t) => env.DB.prepare("UPDATE events SET created_at = ? WHERE request_id = ?").bind(t, id).run();
const keep = v => env.DB.prepare("INSERT INTO settings (key, value) VALUES ('community', ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(JSON.stringify(v)).run();
const isPng = async r => [...new Uint8Array(await r.arrayBuffer()).slice(0, 4)];

describe("the Board picture's items", () => {
  it("most wanted: the five open ideas with the most votes, public ones only", async () => {
    const ids = {};
    for (const [title, status, n] of [["Six", "accepted", 6], ["Five", "progress", 5], ["Four", "accepted", 4], ["Three", "accepted", 3], ["Two", "accepted", 2], ["One", "accepted", 1]]) {
      ids[title] = await request({ title, status, handheld: title === "Six" ? null : "GKD Pixel 2" });
      await votes(ids[title], n);
    }
    // Not public yet, not open any more, or not an idea
    for (const [title, status, kind] of [["New", "new", "idea"], ["Hidden", "hidden", "idea"], ["Ready", "ready", "idea"], ["Released", "released", "idea"], ["A bug", "accepted", "bug"]]) {
      await votes(await request({ title, status, kind }), 9);
    }
    const d = await boardNow(env.DB);
    expect(d.wanted.map(r => [r.title, r.votes])).toEqual([["Six", 6], ["Five", 5], ["Four", 4], ["Three", 3], ["Two", 2]]);
    const svg = boardNowSvg(d);
    expect(svg).toContain("Idea · Every handheld");
    expect(svg).toContain("Idea · GKD Pixel 2");
    // The first box in the accent
    expect(svg.match(/width="58" height="52" rx="12" fill="([^"]+)"/)[1]).toBe("#bef23c");
  });
  it("on its way: four in progress or ready to test, newest step first, then the latest released while there is room", async () => {
    const t = Date.now() - 10 * 86400000;
    const steps = [["P1", "progress", 1], ["R2", "ready", 5], ["P3", "progress", 3], ["P4", "progress", 4], ["P5", "progress", 2]];
    for (const [title, status, day] of steps) {
      const id = await request({ title, status, kind: title === "R2" ? "bug" : "idea" });
      if (status === "ready") await env.DB.prepare("UPDATE requests SET ready_in = '1.1.3-rc.1' WHERE id = ?").bind(id).run();
      await stepAt(id, t + day * 86400000);
    }
    for (const [title, day, v] of [["Old release", 1, "1.1.1"], ["New release", 2, "1.1.2"]]) {
      const id = await request({ title, status: "released" });
      await env.DB.prepare("UPDATE requests SET released_in = ? WHERE id = ?").bind(v, id).run();
      await stepAt(id, t + day * 86400000);
    }
    const d = await boardNow(env.DB);
    expect(d.going.map(r => r.title)).toEqual(["R2", "P4", "P3", "P5"]);
    expect(d.released.map(r => r.title)).toEqual(["New release", "Old release"]);
    const { right } = layout(d);
    expect(right.map(x => x.lines[0])).toEqual(["R2", "P4", "P3", "P5", "New release"]);
    expect(right.map(x => x.meta)).toEqual(["Bug · Ready to test in 1.1.3-rc.1", "Idea · In progress", "Idea · In progress", "Idea · In progress", "Released in 1.1.2"]);
    // Each tile ends inside its column
    expect(Math.max(...right.map(x => x.y + x.h))).toBeLessThanOrEqual(625);
  });
  it("a step taken again counts from the last time", async () => {
    const t = Date.now() - 10 * 86400000;
    const a = await request({ title: "Came back to work", status: "progress" });
    const b = await request({ title: "Started later", status: "progress" });
    await stepAt(a, t);
    await stepAt(b, t + 86400000);
    await env.DB.prepare("INSERT INTO events (request_id, text, created_at, step) VALUES (?, 'x', ?, 'accepted'), (?, 'y', ?, 'progress')").bind(a, t + 2 * 86400000, a, t + 3 * 86400000).run();
    expect((await boardNow(env.DB)).going.map(r => r.title)).toEqual(["Came back to work", "Started later"]);
  });
  it("released ones fill only the room that is left", async () => {
    const long = "A title long enough to need two whole lines in the column on the right of the picture";
    for (let i = 0; i < 4; i++) await request({ title: `${long} ${i}`, status: "progress" });
    for (let i = 0; i < 3; i++) await request({ title: `Released ${i}`, status: "released" });
    const { right } = layout(await boardNow(env.DB));
    expect(right.length).toBe(4);
    expect(right.every(x => x.lines.length === 2)).toBe(true);
  });
  it("titles take two lines while there is room, and one with an ellipsis when there is not", async () => {
    const long = "Scrape everything from a computer: videos, info, cheats and achievements, then the manuals, the maps and the music of every game on the card";
    const d = { wanted: Array.from({ length: 5 }, (_, i) => ({ title: `${long} ${i}`, votes: 5 - i })), going: [], released: [] };
    const { left } = layout(d);
    expect(left.map(x => x.lines.length)).toEqual([2, 1, 1, 1, 1]);
    expect(left[0].lines[1].endsWith("…")).toBe(true);
    expect(left[4].lines[0].endsWith("…")).toBe(true);
    expect(Math.max(...left.map(x => x.y + x.h))).toBeLessThanOrEqual(625);
  });
});

describe("people's words in the pictures", () => {
  it("are escaped for SVG, without control characters", async () => {
    const svg = boardNowSvg({ wanted: [{ title: `<script>alert("x")</script> & 'more'\u0007`, handheld: "<Pixel & 2>", votes: 1 }], going: [], released: [] });
    expect(svg).not.toContain("<script>");
    expect(svg).toContain("&lt;script&gt;alert(&quot;x&quot;)&lt;/script&gt; &amp; &#39;more&#39;");
    expect(svg).toContain("Idea · &lt;Pixel &amp; 2&gt;");
    expect(svg).not.toContain("\u0007");
    expect(clean("a\u0000b\nc\ud800")).toBe("a b c");
  });
  it("are cut with an ellipsis where a line ends, a long word too", () => {
    const lines = fitLines("https://example.com/" + "x".repeat(300), 21, 400, 2);
    expect(lines.length).toBe(2);
    expect(lines[1].endsWith("…")).toBe(true);
    expect(fitLines("Short title", 21, 400, 2)).toEqual(["Short title"]);
    expect(fitLines("", 21, 400, 2)).toEqual([]);
  });
  it("draw a picture even when every title is odd", async () => {
    const id = await request({ status: "accepted", title: "<b>\u0001 " + "W".repeat(200) });
    await votes(id, 2);
    await request({ status: "progress", kind: "bug", title: "&&& \"\" ''' <<<" });
    const r = await call("/board/readme.png");
    expect(r.status).toBe(200);
    expect(await isPng(r)).toEqual(PNG);
  });
});

describe("the Board picture", () => {
  it("is a PNG, light and dark, kept an hour by GitHub's proxy", async () => {
    await request({ status: "accepted", title: "Rewind in games" });
    for (const path of ["/board/readme.png", "/board/readme-dark.png"]) {
      const r = await call(path);
      expect(r.status).toBe(200);
      expect(r.headers.get("content-type")).toBe("image/png");
      expect(r.headers.get("cache-control")).toBe("public, max-age=3600");
      expect(await isPng(r)).toEqual(PNG);
    }
    expect(await env.MEDIA.head("readme/board-light.png")).not.toBeNull();
    expect(await env.MEDIA.head("readme/board-dark.png")).not.toBeNull();
  });
  it("is kept while it shows the same, and drawn again when the Board changes", async () => {
    const id = await request({ status: "accepted", title: "Rewind in games" });
    await call("/board/readme.png");
    const first = await env.MEDIA.head("readme/board-light.png");
    await call("/board/readme.png");
    const same = await env.MEDIA.head("readme/board-light.png");
    expect(same.customMetadata.v).toBe(first.customMetadata.v);
    expect(same.uploaded.getTime()).toBe(first.uploaded.getTime());
    // A vote alone shows within 15 minutes
    await votes(id, 1);
    const t = Date.now(), clock = vi.spyOn(Date, "now");
    const v = async min => { clock.mockReturnValue(t + min * 60000); await call("/board/readme.png"); return (await env.MEDIA.head("readme/board-light.png")).customMetadata.v; };
    expect(await v(14)).toBe(first.customMetadata.v);
    const voted = await v(16);
    expect(voted).not.toBe(first.customMetadata.v);
    // A change of an item at once: a title, and one that is hidden is gone
    await env.DB.prepare("UPDATE requests SET title = 'Rewind', updated_at = ? WHERE id = ?").bind(t + 16 * 60000, id).run();
    const titled = await v(16);
    expect(titled).not.toBe(voted);
    clock.mockReturnValue(t + 16 * 60000 + 1);
    await setStatus(env.DB, id, "hidden", "Hidden");
    expect((await boardNowKept(env)).wanted).toEqual([]);
    expect(await v(16.1)).not.toBe(titled);
    clock.mockRestore();
  });
  it("is found again for a change of an item, once for both themes, with a few rows in between", async () => {
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true }), id = await request({ status: "accepted", title: "One <idea>" }), x = meter();
    const E = { ...env, DB: x.DB }, reads = async () => { x.reset(); const d = await boardNowKept(E); return [x.top(20).includes("SELECT MIN(e.created_at)"), x.rows(), d]; };
    expect((await reads())[0]).toBe(true);
    const [again, rows, data] = await reads();
    expect([again, rows]).toEqual([false, 3]);
    expect(data).toEqual(await boardNow(env.DB));
    // Each of the ways an item changes for a reader
    const post = (path, form) => call(path, { method: "POST", cookie: m, form }), wait = () => new Promise(r => setTimeout(r, 3));
    for (const [what, change] of [["a title", () => post(`/board/${id}/edit`, { title: "Another title" })], ["a translated title", () => env.DB.batch([env.DB.prepare("UPDATE requests SET title = 'Translated' WHERE id = ?").bind(id), env.DB.prepare("INSERT INTO edits (request_id, field, old, new, kind, created_at) VALUES (?, 'title', 'a', 'b', 'translate', 1)").bind(id)])],
      ["a status", () => setStatus(env.DB, id, "progress", "x")], ["a take-down or a close", () => post(`/board/inbox/${id}/close`, { reason: "Not planned: it does not fit ZyperOS" })], ["back", () => setStatus(env.DB, id, "accepted", "x")], ["hidden", () => post(`/board/inbox/${id}/hide`, {})]]) {
      await wait(); await change();
      const [found, , now] = await reads();
      expect(found, what).toBe(true);
      expect(now, what).toEqual(await boardNow(env.DB));
    }
  });
  it("gives the same items as the votes counted one by one, imported and waiting ones too", async () => {
    const ids = [];
    for (let i = 0; i < 9; i++) ids.push(await request({ status: i % 4 === 3 ? "ready" : "accepted", title: "Idea " + i, kind: i === 5 ? "bug" : "idea" }));
    for (const [i, id] of ids.entries()) await votes(id, i % 5);
    const young = await person("young", { young: true }), gone = await person("gone"), bad = await person("bad");
    await env.DB.batch([env.DB.prepare("UPDATE people SET deleted_at = 1 WHERE id = ?").bind(gone), env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(bad)]);
    for (const p of [young, gone, bad]) for (const [j, id] of ids.entries()) await env.DB.prepare("INSERT INTO votes (request_id, person_id, imported) VALUES (?, ?, ?)").bind(id, p, j % 2).run();
    await env.DB.prepare("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'discord', '1', 1), (?, 'discord', '2', 0)").bind(ids[0], ids[1]).run();
    const one = new Map((await env.DB.prepare(`SELECT r.id, ${VOTES} AS n FROM requests r`).all()).results.map(r => [r.id, r.n])), n = await allVotes(env.DB);
    for (const id of ids) expect(n[id] || 0, id).toBe(one.get(id));
    const want = (await env.DB.prepare(`SELECT r.id, ${VOTES} AS votes FROM requests r WHERE r.kind = 'idea' AND r.status IN ('accepted', 'progress') ORDER BY votes DESC, r.id DESC LIMIT 5`).all()).results;
    expect((await boardNow(env.DB)).wanted.map(({ id, votes }) => ({ id, votes }))).toEqual(want);
  });
  it("is drawn on an empty Board too", async () => {
    const r = await call("/board/readme-dark.png");
    expect(r.status).toBe(200);
    expect(boardNowSvg({ wanted: [], going: [], released: [] }, "dark")).toContain("No ideas on the Board yet");
  });
});

describe("the community's numbers", () => {
  const E = (o = {}) => ({ ...env, DISCORD_GUILD_ID: "G", DISCORD_TOKEN: "b", GITHUB_TOKEN: "t", REPO: "tarikbc/ZyperOS", ...o });
  let calls, fail;
  const users = (n, from = 0) => Array.from({ length: n }, (_, i) => ({ login: `u${from + i}`, type: "User" }));
  // GitHub's releases, two pages: the card images of the devices a release
  // carries count (3,500 in all), an installer, the sums, a device no release
  // carries and a test card's release do not
  const asset = (name, download_count) => ({ name, download_count });
  const releases = {
    1: [{ tag_name: "v1.1.2", assets: [asset("ZyperOS-v1.1.2-pixel2.img.xz", 1000), asset("ZyperOS-v1.1.2-brick.img.xz", 800),
      asset("ZyperOS-v1.1.2-smartpros.img.xz", 200), asset("ZyperOS-Installer-1.1.2-macOS.zip", 5000), asset("SHA256SUMS", 999),
      asset("ZyperOS-v1.1.2-pixel2.update", 4000), asset("ZyperOS-v1.1.2-desktop.img.xz", 77)] },
      { tag_name: "test/v1.1.1-memtest.2", assets: [asset("ZyperOS-v1.1.1-memtest.2-pixel2.img.xz", 500)] },
      { tag_name: "cores-2026-11-16", assets: [asset("cores-pixel2.tar.zst", 300)] },
      ...Array.from({ length: 97 }, (_, i) => ({ tag_name: `old-${i}`, assets: [] }))],
    2: [{ tag_name: "v1.1.0", assets: [asset("ZyperOS-v1.1.0-pixel2.img.xz", 1500), asset("ZyperOS-v1.1.0-r36s.img.xz", 0)] }],
  };
  beforeEach(() => {
    calls = []; fail = new Set();
    vi.spyOn(globalThis, "fetch").mockImplementation(async url => {
      const u = String(url);
      calls.push(u);
      for (const f of fail) if (u.includes(f)) return new Response("no", { status: 500 });
      const rel = u.match(/^https:\/\/api\.github\.com\/repos\/tarikbc\/ZyperOS\/releases\?per_page=100&page=(\d+)$/);
      if (rel) return Response.json(releases[rel[1]] || []);
      if (u === "https://discord.com/api/v10/guilds/G?with_counts=true") return Response.json({ id: "G", approximate_member_count: 365 });
      if (u === "https://api.github.com/repos/tarikbc/ZyperOS") return Response.json({ stargazers_count: 93 });
      if (u.startsWith("https://api.github.com/repos/tarikbc/ZyperOS/contributors?per_page=100&page=1")) return Response.json([...users(99), { login: "bot[bot]", type: "Bot" }]);
      if (u.startsWith("https://api.github.com/repos/tarikbc/ZyperOS/contributors?per_page=100&page=2")) return Response.json(users(3, 99));
      return new Response("not found", { status: 404 });
    });
  });

  it("are asked for and kept: cards written, Discord's members, stars and contributors (people, every page)", async () => {
    expect(await refreshCommunity(E(), 1000 * HOUR)).toBe(true);
    expect(await communityNumbers(env.DB)).toEqual({ cards: "3.5k", discord: 365, stars: 93, contributors: 102, at: 1000 * HOUR });
    expect(calls.filter(u => u.includes("/contributors"))).toHaveLength(2);
    expect(calls.some(u => u.includes("github.io"))).toBe(false);
  });
  it("count the cards written themselves, from GitHub's releases: every page, the card images of the devices a release carries", async () => {
    expect(RELEASE_IMAGES).toEqual(expect.arrayContaining(["pixel2", "brick", "r36s", "smartpro", "smartpros", "g350", "rg35xxsp"]));
    expect(RELEASE_IMAGES).not.toContain("desktop");
    expect(await cardImageDownloads(E())).toBe(3500);
    expect(calls.filter(u => u.includes("/releases?"))).toEqual([1, 2].map(n => `https://api.github.com/repos/tarikbc/ZyperOS/releases?per_page=100&page=${n}`));
  });
  it("count no cards with a page missing, so the number before stays, and none without a token", async () => {
    fail.add("/releases?per_page=100&page=2");
    expect(await cardImageDownloads(E())).toBeNull();
    fail.clear();
    expect(await cardImageDownloads(E({ GITHUB_TOKEN: undefined }))).toBeNull();
    await keep({ cards: "3.4k", discord: 1, stars: 1, contributors: 1, at: 1 });
    fail.add("/releases?");
    await refreshCommunity(E(), 1000 * HOUR);
    expect((await communityNumbers(env.DB)).cards).toBe("3.4k");
  });
  it("are data for the home page too: what the timer kept, an hour's cache, null for one never counted", async () => {
    let r = await call("/board/community.json");
    expect(r.status).toBe(200);
    expect(r.headers.get("content-type")).toBe("application/json");
    expect(r.headers.get("cache-control")).toBe("public, max-age=3600");
    expect(await r.json()).toEqual({ cards: null, discord: null, stars: null, contributors: null, at: null });
    await refreshCommunity(E(), 1000 * HOUR);
    r = await call("/board/community.json");
    expect(await r.json()).toEqual({ cards: "3.5k", discord: 365, stars: 93, contributors: 102, at: 1000 * HOUR });
  });

  it("are asked for at most once an hour", async () => {
    await refreshCommunity(E(), 1000 * HOUR);
    calls = [];
    expect(await refreshCommunity(E(), 1000 * HOUR + 45 * 60000)).toBe(false);
    expect(calls).toEqual([]);
    expect(await refreshCommunity(E(), 1001 * HOUR)).toBe(true);
    expect(calls.length).toBeGreaterThan(0);
  });
  it("keep the last number a service gave when it does not answer", async () => {
    await refreshCommunity(E(), 1000 * HOUR);
    fail.add("api.github.com"); fail.add("discord.com");
    await refreshCommunity(E(), 1001 * HOUR);
    expect(await communityNumbers(env.DB)).toEqual({ cards: "3.5k", discord: 365, stars: 93, contributors: 102, at: 1001 * HOUR });
  });
  it("leave Discord's as a dash without a server or a token (the try-out), and never ask Discord", async () => {
    await refreshCommunity(E({ DISCORD_GUILD_ID: undefined }), 1000 * HOUR);
    await refreshCommunity(E({ DISCORD_TOKEN: undefined }), 1002 * HOUR);
    expect(calls.some(u => u.includes("discord.com"))).toBe(false);
    const n = await communityNumbers(env.DB);
    expect(n.discord).toBeNull();
    expect(n.stars).toBe(93);
    expect(communitySvg(n).match(/>–</g)).toHaveLength(1);
  });
  it("draw each tile with its icon from the site's set: the SD card, Discord's mark, the star and the paw, in that order", () => {
    const svg = communitySvg({ cards: "3.7k", discord: 379, stars: 93, contributors: 10 }, "dark");
    const art = [...svg.matchAll(/<image [^>]*href="([^"]+)"/g)].map(m => m[1]);
    expect(art).toEqual(["sd", "discord", "star", "paw"].map(k => COMMUNITY_ART[k].href));
    expect(art.every(h => h.startsWith("data:image/png;base64,"))).toBe(true);
    // the pixel icons on whole pixels, so their cells stay square
    for (const m of svg.matchAll(/<image x="([^"]+)" y="([^"]+)"/g)) expect([m[1], m[2]].every(v => Number.isInteger(Number(v)))).toBe(true);
    expect([...svg.matchAll(/font-size="20"[^>]*>([^<]+)</g)].map(m => m[1])).toEqual(["Cards written", "On Discord", "GitHub stars", "Contributors"]);
  });
  it("are asked for on the Board's timer, on the hour's first tick", async () => {
    const tick = async (h, m) => worker.scheduled({ cron: "*/15 * * * *", scheduledTime: Date.UTC(2026, 11, 20, h, m) }, E(), { waitUntil() {} });
    await tick(10, 0);
    expect((await communityNumbers(env.DB)).at).toBe(Date.UTC(2026, 11, 20, 10, 0));
    await tick(10, 15); await tick(10, 30); await tick(10, 45);
    expect((await communityNumbers(env.DB)).at).toBe(Date.UTC(2026, 11, 20, 10, 0));
    await tick(11, 0);
    expect((await communityNumbers(env.DB)).at).toBe(Date.UTC(2026, 11, 20, 11, 0));
    expect(calls.filter(u => u.includes("/releases?per_page=100&page=1"))).toHaveLength(2);
  });
  it("are drawn from what is kept: the routes never ask Discord or GitHub", async () => {
    await keep({ cards: "3.5k", discord: 1234, stars: 93, contributors: 10, at: 1 });
    for (const path of ["/board/readme-community.png", "/board/readme-community-dark.png", "/board/readme.png"]) {
      const r = await call(path, { envOver: E() });
      expect(r.status).toBe(200);
      expect(r.headers.get("content-type")).toBe("image/png");
      expect(r.headers.get("cache-control")).toBe("public, max-age=3600");
      expect(await isPng(r)).toEqual(PNG);
    }
    expect(calls).toEqual([]);
    const svg = communitySvg(await communityNumbers(env.DB), "dark");
    for (const s of [">3.5<", ">1.2<", ">93<", ">10<", "Cards written", "On Discord", "GitHub stars", "Contributors"]) expect(svg).toContain(s);
    // 1,000 or more: the k is its own, smaller and in the accent
    expect(svg).toContain('fill="#bef23c">k</tspan>');
  });
  it("draw one tile alone, so each card in the README is its own link", () => {
    const n = { cards: "3.7k", discord: 379, stars: 93, contributors: 10 };
    const tiles = { cards: ["sd", "Cards written", ">3.7<"], discord: ["discord", "On Discord", ">379<"],
      stars: ["star", "GitHub stars", ">93<"], contributors: ["paw", "Contributors", ">10<"] };
    for (const [thing, [art, label, value]] of Object.entries(tiles)) {
      const svg = communitySvg(n, "light", thing);
      expect(svg).toMatch(/^<svg [^>]*width="305" height="230" viewBox="0 0 305 230"/);
      expect([...svg.matchAll(/<image [^>]*href="([^"]+)"/g)].map(m => m[1])).toEqual([COMMUNITY_ART[art].href]);
      expect(svg.match(/<rect /g)).toHaveLength(1);
      expect([...svg.matchAll(/font-size="20"[^>]*>([^<]+)</g)].map(m => m[1])).toEqual([label]);
      expect(svg).toContain(value);
    }
  });
  it("answer each tile alone as a picture, light and dark, and nothing else by that name", async () => {
    await keep({ cards: "3.5k", discord: 1234, stars: 93, contributors: 10, at: 1 });
    for (const thing of ["cards", "discord", "stars", "contributors"]) for (const dark of ["", "-dark"]) {
      const r = await call(`/board/readme-community-${thing}${dark}.png`, { envOver: E() });
      expect(r.status).toBe(200);
      expect(r.headers.get("content-type")).toBe("image/png");
      expect(r.headers.get("cache-control")).toBe("public, max-age=3600");
      expect(await isPng(r)).toEqual(PNG);
    }
    expect(calls).toEqual([]);
    expect((await call("/board/readme-community-downloads.png")).status).not.toBe(200);
  });
  it("are dashes when nothing is kept yet, never an error", async () => {
    const r = await call("/board/readme-community.png");
    expect(r.status).toBe(200);
    expect(await isPng(r)).toEqual(PNG);
    expect(communitySvg(await communityNumbers(env.DB)).match(/>–</g)).toHaveLength(4);
    await env.DB.prepare("INSERT INTO settings (key, value) VALUES ('community', 'not json')").run();
    expect((await call("/board/readme-community.png")).status).toBe(200);
  });
  it("are drawn again only when a number changes", async () => {
    await keep({ cards: "3.5k", discord: 365, stars: 93, contributors: 10, at: 1 });
    await call("/board/readme-community.png");
    const v = (await env.MEDIA.head("readme/community-light.png")).customMetadata.v;
    await keep({ cards: "3.5k", discord: 365, stars: 93, contributors: 10, at: 2 });
    await call("/board/readme-community.png");
    expect((await env.MEDIA.head("readme/community-light.png")).customMetadata.v).toBe(v);
    await keep({ cards: "3.5k", discord: 365, stars: 94, contributors: 10, at: 3 });
    await call("/board/readme-community.png");
    expect((await env.MEDIA.head("readme/community-light.png")).customMetadata.v).not.toBe(v);
  });
  it("of 1,000 or more read as 3.5k", () => {
    expect([0, 999, 1000, 3456, 9960, 12345, null].map(short)).toEqual(["0", "999", "1k", "3.5k", "10k", "12k", null]);
  });
});
