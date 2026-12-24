// Whose days a page has (src/zone.js): the reader's. And the one page that
// every visitor gets, which has nobody's.
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, person } from "./helpers.js";
import { meter } from "./rows.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { okZone, pickZone, dayStart, daysAgo, byDay } from "../src/zone.js";
import { line, snapshot } from "../src/control-room.js";
import { tipNumbers, tipsBody } from "../src/pages/tips.js";
import "../public/board/board.js";

const HOUR = 3600000, MIN = 60000, BRT = "America/Sao_Paulo", at = s => Date.parse(s), iso = t => new Date(t).toISOString().slice(0, 16);
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const clock = t => vi.spyOn(Date, "now").mockReturnValue(t);
// 23:35 in Brasília on the 22nd, when it is the 23rd in UTC
const LATE = at("2026-12-23T02:35:00Z");
beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());

describe("the zone of who looks", () => {
  const req = (cookie, timezone) => new Request("https://zyperos.com/board", { headers: cookie ? { Cookie: cookie } : {}, cf: { timezone } });
  it("is the browser's, else the connection's, else UTC", () => {
    expect(pickZone(req("zy_lang=en; zy_zone=Asia/Tokyo", BRT))).toBe("Asia/Tokyo");
    expect(pickZone(req("", BRT))).toBe(BRT);
    expect(pickZone(req(""))).toBe("UTC");
    expect(pickZone(new Request("https://zyperos.com/board"))).toBe("UTC");
  });
  it("is never a name that the runtime does not know, and such a name shows nowhere", async () => {
    for (const bad of ["Mars/Olympus", "", "+05:00", "<b>x</b>", "America/Sao_Paulo ", "../etc", "A".repeat(5000), "Europe/" + "a".repeat(5000), null, undefined, 5]) expect(okZone(bad), String(bad).slice(0, 30)).toBeNull();
    expect(pickZone(req("zy_zone=Mars/Olympus", BRT))).toBe(BRT);
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    for (const path of ["/board/control-room", "/board/control-room/stamp", "/board/me"]) {
      const r = await call(path, { cookie: `${c}; zy_zone=Mars/Olympus`, cf: { timezone: BRT } });
      expect(r.status).toBe(200);
      expect(await r.text() + JSON.stringify([...r.headers])).not.toContain("Olympus");
    }
  });
});

describe("a zone's days", () => {
  it("begin at its own midnight, on whichever side of UTC, by the minute", () => {
    expect(iso(dayStart(LATE, BRT))).toBe("2026-12-22T03:00");
    expect(iso(dayStart(at("2026-12-23T03:05:00Z"), BRT))).toBe("2026-12-23T03:00");
    expect(iso(dayStart(LATE, "Asia/Tokyo"))).toBe("2026-12-22T15:00");
    expect(iso(dayStart(LATE, "Asia/Kathmandu"))).toBe("2026-12-22T18:15");
    expect(iso(dayStart(LATE, "UTC"))).toBe("2026-12-23T00:00");
    // The very first moment is in the day, the one before it is not
    const first = at("2026-12-22T18:15:00Z");
    expect([dayStart(first, "Asia/Kathmandu"), dayStart(first - 1, "Asia/Kathmandu")].map(iso)).toEqual(["2026-12-22T18:15", "2026-12-21T18:15"]);
  });
  it("are 23 or 25 hours long when the clock changes", () => {
    const hours = (day, z) => { const t = at(day + "T12:00:00Z"); return (dayStart(t, z, 1) - dayStart(t, z)) / HOUR; };
    expect([hours("2026-03-28", "Europe/Rome"), hours("2026-03-29", "Europe/Rome"), hours("2026-10-25", "Europe/Rome")]).toEqual([24, 23, 25]);
    // In Santiago the change is at midnight: 00:00 does not come on the one day, and 23:00 comes twice before the other
    expect([hours("2026-09-06", "America/Santiago"), hours("2026-04-04", "America/Santiago"), hours("2026-04-05", "America/Santiago")]).toEqual([23, 25, 24]);
    // In Havana 00:00 comes twice: the day begins with the first
    expect([hours("2024-11-03", "America/Havana"), iso(dayStart(at("2024-11-03T12:00:00Z"), "America/Havana"))]).toEqual([25, "2024-11-03T04:00"]);
    // A post at each end of the long day is one of that day
    const day = byDay([at("2026-10-24T21:59:00Z"), at("2026-10-24T22:00:00Z"), at("2026-10-25T22:59:00Z"), at("2026-10-25T23:00:00Z")], at("2026-10-26T12:00:00Z"), "Europe/Rome", 3);
    expect(day).toEqual([{ d: "2026-10-24", n: 1 }, { d: "2026-10-25", n: 2 }, { d: "2026-10-26", n: 1 }]);
  });
  it("say yesterday by the calendar, not by 24 hours", () => {
    const t = at("2026-12-22T23:50:00Z"), now = at("2026-12-23T00:10:00Z");
    expect([daysAgo(t, now, "UTC"), daysAgo(t, now, BRT), daysAgo(at("2026-12-20T12:00:00Z"), now, "UTC")]).toEqual([1, 0, 3]);
    for (const [zone, says] of [["UTC", "yesterday"], [BRT, "today"]]) expect(ZB.dayWords(new Date(t).toISOString(), zone, new Date(now))).toBe(says);
    expect(ZB.dayWords("2026-12-20T12:00:00Z", "UTC", new Date(now))).toBe("3 days ago");
    expect([ZB.dayWords("soon", "UTC"), ZB.dayWords("2026-12-20T12:00:00Z", "Mars/Olympus")]).toEqual(["", ""]);
  });
});

describe("the Control Room", () => {
  const cell = (html, name) => { const x = html.split(`<span class="k">${name}</span><div class="nrow"><span class="n"><b>`)[1].split("</div>")[0]; return [Number(x.split("</b>")[0]), [...x.matchAll(/height:(\d+)%/g)].map(m => Number(m[1]))]; };
  // Posts and merges at 20:00 and 23:10 of the 22nd in Brasília, and one at 12:00 of the 21st
  async function days() {
    const [c, me] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const times = ["2026-12-21T15:00:00Z", "2026-12-22T23:00:00Z", "2026-12-23T02:10:00Z"].map(at);
    for (const t of times) { const id = await request({ title: "Post " + t, person_id: me }); await run("UPDATE requests SET created_at = ? WHERE id = ?", t, id); }
    const github = t => run("INSERT OR REPLACE INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ form: 2, at: t, open: [], merged: [], out: times, releases: [], runs: null }));
    return { c, me, github };
  }
  it("has the day of its viewer: 23:35 is still the old one, 00:05 is the new one", async () => {
    clock(LATE);
    const { c, github } = await days(), room = async z => { await github(Date.now() - 1000); return (await call("/board/control-room", { cookie: c, cf: { timezone: z } })).text(); };
    let t = await room(BRT);
    for (const name of ["In today", "Out today"]) expect(cell(t, name), name).toEqual([2, [8, 8, 8, 8, 8, 50, 100]]);
    expect(cell(await room("UTC"), "In today")).toEqual([1, [8, 8, 8, 8, 100, 100, 100]]);
    // The 23rd began at 00:00 in Tokyo, which was 15:00 of the 22nd, and at 18:15 in Kathmandu's
    expect(cell(await room("Asia/Tokyo"), "In today")[0]).toBe(2);
    expect(cell(await room("Asia/Kathmandu"), "Out today")[0]).toBe(2);
    clock(at("2026-12-23T03:05:00Z"));
    t = await room(BRT);
    for (const name of ["In today", "Out today"]) expect(cell(t, name), name).toEqual([0, [8, 8, 8, 8, 50, 100, 8]]);
  });
  it("gives two viewers in two zones their own days from one kept read, with no more rows", async () => {
    clock(LATE);
    const { c, me, github } = await days(), m = meter(), envOver = { DB: m.DB };
    await github(LATE - 1000);
    const room = async z => { m.reset(); const t = await (await call("/board/control-room", { cookie: `${c}; zy_zone=${z}`, envOver })).text(); return [cell(t, "In today")[0], cell(t, "Out today")[0], m.rows()]; };
    await room("UTC");
    const [a, b, rows] = await room(BRT), kept = (await env.DB.prepare("SELECT value FROM settings WHERE key = 'control_room_board'").first()).value;
    expect(await room("UTC")).toEqual([1, 1, rows]);
    expect([a, b]).toEqual([2, 2]);
    expect(m.top(99)).not.toContain("FROM claim_people");
    expect((await env.DB.prepare("SELECT value FROM settings WHERE key = 'control_room_board'").first()).value).toBe(kept);
    // The same snapshot, too
    const snap = await snapshot(env, { id: me, github: "tarikbc" });
    expect([BRT, "UTC"].map(z => line(snap, z).by.main.n)).toEqual([2, 1]);
  });
  it("keeps the days of GitHub's last read when GitHub does not answer", async () => {
    clock(at("2026-12-23T03:05:00Z"));
    const { me, github } = await days();
    await github(LATE);
    const snap = await snapshot(env, { id: me, github: "tarikbc" });
    expect(snap.gh.failed).toBe(true);
    expect(line(snap, BRT).by.main.n).toBe(2);
  });
  it("is another page when the zone is another: its stamp says so", async () => {
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const stamp = async (cookie, timezone) => (await call("/board/control-room/stamp", { cookie: c + cookie, cf: { timezone } })).text();
    const page = await (await call("/board/control-room", { cookie: c, cf: { timezone: "Europe/Rome" } })).text();
    expect(page).toContain(`data-stamp="${await stamp("", "Europe/Rome")}"`);
    expect(await stamp("; zy_zone=" + BRT, "Europe/Rome")).not.toBe(await stamp("", "Europe/Rome"));
  });
  it("says when the count of the day's reads starts again, as a time that the script writes for the viewer", async () => {
    clock(LATE);
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const t = await (await call("/board/control-room", { cookie: c, cf: { timezone: BRT } })).text(), reads = t.split('<p id="reads"')[1].split("</p>")[0];
    expect(reads).toContain('The count starts again at <time datetime="2026-12-24T00:00:00.000Z" data-clock>24 Dec, 00:00 UTC</time>.');
    expect(reads).not.toContain("today");
    expect(ZB.localTime("2026-12-24T00:00:00.000Z", "en", BRT, new Date(LATE))).toBe("23 Dec, 21:00 GMT-3");
  });
  it("is in UTC for a tool, and says so", async () => {
    clock(LATE);
    const { c, github } = await days();
    const tok = await toolToken(c), s = await session(tok);
    await github(LATE - 1000);
    const said = (await tool(tok, s.id, "control_room", {}, {})).data;
    expect(said).toMatchObject({ days: "UTC", reads_today: { day: "UTC", says: expect.stringContaining("The count starts again at 2026-12-24 00:00 UTC.") } });
    expect(said.stations.find(x => x.id === "reports").value).toBe(1);
  });
});

describe("Tips", () => {
  const tip = (paid, amount = 500) => ({ id: paid, amount, currency: "usd", monthly: 0, paid_at: at(paid), day_known: 1, state: "private", refunded_at: null });
  it("has a tip in the month that it was given in, where the owner is", () => {
    // 22:00 on the 31st in Brasília: that month, at 23:00 and also when UTC has the next one
    const rows = [tip("2026-12-31T01:00:00Z"), tip("2027-01-01T01:00:00Z", 700)];
    for (const [now, zone, month, last] of [["2027-01-01T01:00:00Z", BRT, 1200, 0], ["2027-01-01T02:59:00Z", BRT, 1200, 0], ["2027-01-01T03:00:00Z", BRT, 0, 1200], ["2027-01-01T01:00:00Z", "UTC", 700, 500]])
      expect(tipNumbers(rows, at(now), zone).currencies[0], `${now} ${zone}`).toMatchObject({ month, last });
  });
  it("holds this month against the same days of the last one, to this time of the same day", () => {
    const c = (now, zone, ...rows) => tipNumbers(rows.map(r => tip(r)), at(now), zone).currencies[0].same;
    expect(c("2026-12-23T02:35:00Z", BRT, "2026-11-23T02:30:00Z", "2026-11-23T02:40:00Z")).toBe(500);
    // The clock changed on the 25th of October in Rome: 10:00 is 10:00
    expect(c("2026-11-26T09:30:00Z", "Europe/Rome", "2026-10-26T09:29:00Z", "2026-10-26T09:31:00Z")).toBe(500);
    // The 31st against a month of 30 days: all of it, and nothing of this one
    expect(c("2026-12-31T12:00:00Z", "UTC", "2026-11-30T23:59:00Z", "2026-12-01T00:00:00Z")).toBe(500);
  });
  it("says the last month's own last day when this one is longer", () => {
    const setup = { stripe: true, role: true, nameMax: 24, wordsMax: 80 }, by = (now, zone) => String(tipsBody([tip("2026-11-02T12:00:00Z")], [], { now: at(now), zone, setup })).match(/<p>(\w+ by the \w+):/)[1];
    for (const [day, says] of [["2027-03-28", "February by the 28th"], ["2027-03-29", "February by the 28th"], ["2027-03-30", "February by the 28th"], ["2027-03-31", "February by the 28th"], ["2028-03-29", "February by the 29th"], ["2028-03-31", "February by the 29th"],
      ["2026-12-30", "November by the 30th"], ["2026-12-31", "November by the 30th"], ["2027-01-31", "December by the 31st"], ["2027-02-28", "January by the 28th"]]) expect(by(day + "T12:00:00Z", "UTC"), day).toBe(says);
    // The 1st in UTC is still the 31st in Brasília
    expect([by("2027-01-01T01:00:00Z", BRT), by("2027-01-01T01:00:00Z", "UTC")]).toEqual(["November by the 30th", "December by the 1st"]);
    // All of February is held against the 29th to the 31st of March, and no day of March is
    for (const day of ["2027-03-29", "2027-03-30", "2027-03-31"]) expect(tipNumbers([tip("2027-02-28T23:59:00Z"), tip("2027-03-01T00:00:00Z", 900)], at(day + "T00:01:00Z"), "UTC").currencies[0], day).toMatchObject({ same: 500, last: 500, month: 900 });
  });
  it("shows the owner's day, month and dates on the page", async () => {
    clock(at("2027-01-01T01:30:00Z"));
    const [c] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await run("INSERT INTO tips (amount, currency, paid_at, name, state, day_known) VALUES (500, 'usd', ?, 'Ana', 'shown', 1)", at("2027-01-01T01:00:00Z"));
    const page = async z => (await call("/board/inbox/tips", { cookie: c, cf: { timezone: z } })).text();
    const here = await page(BRT);
    expect(here).toContain("<h2>December so far</h2>");
    expect(here).toContain("November by the 30th");
    expect(here).toContain('<span class="d">31 Dec</span>');
    expect(here).toContain("Thursday 31 December");
    expect(here).toMatch(/<h3><span>December 2026<\/span>/);
    expect(await page("UTC")).toContain("<h2>January so far</h2>");
  });
});

describe("a page that is kept for every visitor", () => {
  const claimed = async (when, o = {}) => {
    const id = await request({ status: "progress", title: "Claimed" }), p = await person("ana");
    await run("INSERT INTO claims (request_id, last_activity, created_at, approved) VALUES (?, ?, ?, 1)", id, when, when);
    await run("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)", id, p);
    return id;
  };
  it("is the same bytes in two zones, with nobody's today in it", async () => {
    const id = await claimed(at("2026-12-23T01:00:00Z"));
    clock(LATE);
    const get = async (path, z, cookie) => { const r = await call(path, { cookie, cf: { timezone: z }, envOver: { PAGE_CACHE_SECONDS: "300" } }); return [r.headers.get("x-board-cache"), await r.text()]; };
    for (const path of ["/board", `/board/${id}`, "/board/pack"]) {
      const [, first] = await get(path, BRT);
      expect(await get(path, "Asia/Tokyo", "zy_zone=Asia/Tokyo"), path).toEqual(["hit", first]);
      // Drawn anew for another zone, it is no other page
      await run("UPDATE changes SET n = n + 1 WHERE id = 1");
      expect(await get(path, "Asia/Tokyo", "zy_zone=Asia/Tokyo"), path).toEqual([null, first]);
    }
    const [, item] = await get(`/board/${id}`, BRT);
    expect(item).toContain('last activity <time datetime="2026-12-23T01:00:00.000Z" data-day>23 Dec, 01:00 UTC</time>');
  });
  it("has the words at once for a person who is signed in", async () => {
    const id = await claimed(at("2026-12-22T23:50:00Z"));
    clock(at("2026-12-23T00:10:00Z"));
    const [c] = await signedIn("sami");
    for (const [z, says] of [["UTC", "yesterday"], [BRT, "today"]]) expect(await (await call(`/board/${id}`, { cookie: c, cf: { timezone: z } })).text()).toContain(`data-day>${says}</time>`);
  });
});

describe("the page's script", () => {
  it("keeps the zone's name in a signed-in person's cookie when it is not there, and nothing else", () => {
    const own = `zy_zone=${BRT}; Path=/board; Max-Age=31536000; Secure; SameSite=Lax`;
    expect(ZB.zoneCookie(true, "", BRT)).toBe(own);
    expect(ZB.zoneCookie(true, "zy_lang=en; zy_zone=Asia/Tokyo", BRT)).toBe(own);
    expect(ZB.zoneCookie(true, `zy_lang=en; zy_zone=${BRT}`, BRT)).toBe("");
    for (const none of [undefined, "", "x; Path=/"]) expect(ZB.zoneCookie(true, "", none)).toBe("");
  });
  it("gives a visitor no cookie: the bell, which says who is signed in, is on no page of theirs", async () => {
    expect(ZB.zoneCookie(false, "", BRT)).toBe("");
    const [c] = await signedIn("sami"), id = await request({ status: "accepted" });
    for (const path of ["/board", `/board/${id}`, "/board/pack", "/board/v/1.1.3", "/board/privacy"]) {
      expect(await (await call(path)).text(), path).not.toContain('class="bell"');
      expect(await (await call(path, { cookie: c })).text(), path).toMatch(/<nav class="bbar"[^]*class="bell"[^]*<\/nav>/);
    }
  });
  it("writes a day in words over the time, which goes on the title with the reader's clock", () => {
    const el = { textContent: "23 Dec, 01:00 UTC", title: "", getAttribute: () => new Date(Date.now() - MIN).toISOString() };
    ZB.clocks({ querySelectorAll: q => (q === "time[data-day]" ? [el] : []) }, "en", "UTC");
    expect(el.textContent).toMatch(/^(today|yesterday)$/);
    expect(el.title).toMatch(/UTC$/);
  });
});
