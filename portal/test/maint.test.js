import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request, vote, person } from "./helpers.js";

let m, reporter, rc;
beforeEach(async () => {
  await wipe();
  [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
  [rc, reporter] = await signedIn("dario");
});
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const told = async id => (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(id).all()).results.map(r => r.text);
const act = (path, form = {}, cookie = m) => call(path, { method: "POST", cookie, form });

describe("only maintainers", () => {
  it("everyone else gets 404 on every route", async () => {
    const id = await request({ person_id: reporter });
    for (const [method, path] of [["GET", "/board/inbox"], ["POST", `/board/inbox/${id}/accept`], ["POST", `/board/inbox/${id}/hide`], ["GET", `/board/inbox/${id}/merge`],
      ["POST", `/board/inbox/${id}/close`], ["POST", `/board/inbox/${id}/block`], ["POST", `/board/${id}/needs-design`], ["POST", `/board/${id}/done`]]) {
      expect((await call(path, { method, cookie: rc })).status).toBe(404);
      expect((await call(path, { method })).status).toBe(404);
    }
    expect((await one("SELECT status FROM requests WHERE id = ?", id)).status).toBe("new");
  });
});

describe("the New list", () => {
  it("shows the oldest first, with who sent it, and searches nothing for the cards", async () => {
    const dup = await request({ title: "Swap A/B buttons for the whole system", status: "accepted" });
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', '1', ?)").bind(reporter).run();
    const id = await request({ title: "Swap buttons system wide please", person_id: reporter });
    await request({ title: "Second in line", person_id: reporter });
    const t = await (await call("/board/inbox", { cookie: m })).text();
    expect(t).toContain("Swap buttons system wide please");
    expect(t).toContain("Second in line");
    expect(t.indexOf("Swap buttons system wide please")).toBeLessThan(t.indexOf("Second in line"));
    expect(t).toContain("dario");
    expect(t).toContain("Discord");
    // What a post looks like is on the page to merge it
    expect(t).not.toMatch(/Looks like|Merge into #/);
    expect(t).toContain(`href="/board/inbox/${id}/merge">Merge into…</a>`);
    expect(await (await call(`/board/inbox/${id}/merge`, { cookie: m })).text()).toContain(`Looks like <b>#${dup}`);
    expect(t).toContain("2 waiting");
    expect(t).not.toContain("1 of 2");
  });
  it("flags 3 posts in 10 minutes and offers hide all and block", async () => {
    for (let i = 0; i < 3; i++) await request({ title: "FREE ROMS " + i, person_id: reporter });
    const t = await (await call("/board/inbox", { cookie: m })).text();
    expect(t).toContain("3 posts in 10 minutes");
    expect(t).toContain("Hide all from dario and block");
  });
});

describe("acting", () => {
  it("accept puts it on the board and tells the reporter", async () => {
    const id = await request({ person_id: reporter });
    expect((await act(`/board/inbox/${id}/accept`)).status).toBe(303);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "accepted" });
    expect(await told(reporter)).toEqual(["Accepted. Your request is on the board now."]);
  });
  it("close takes one of the reasons and tells it", async () => {
    const id = await request({ person_id: reporter });
    expect((await act(`/board/inbox/${id}/close`, { reason: "made up" })).status).toBe(400);
    const page = await (await call(`/board/inbox/${id}/close`, { cookie: m })).text();
    expect(page).toContain("Not enough to go on: please post again with steps");
    await act(`/board/inbox/${id}/close`, { reason: "Not planned: it does not fit ZyperOS" });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "closed", close_reason: "Not planned: it does not fit ZyperOS" });
    expect(await told(reporter)).toEqual(["Closed: Not planned: it does not fit ZyperOS"]);
  });
  it("close takes a reason of the maintainer's own words too", async () => {
    const id = await request({ person_id: reporter });
    const page = await (await call(`/board/inbox/${id}/close`, { cookie: m })).text();
    expect(page).toContain('name="other"');
    expect((await act(`/board/inbox/${id}/close`, { other: "   " })).status).toBe(400);
    await act(`/board/inbox/${id}/close`, { other: "  Not for this one:\n the RG353 needs a port first  " });
    expect(await one("SELECT status, close_reason FROM requests WHERE id = ?", id)).toEqual({ status: "closed", close_reason: "Not for this one: the RG353 needs a port first" });
    expect(await told(reporter)).toEqual(["Closed: Not for this one: the RG353 needs a port first"]);
    const id2 = await request({ person_id: reporter });
    await act(`/board/inbox/${id2}/close`, { other: "x".repeat(400) });
    expect((await one("SELECT close_reason FROM requests WHERE id = ?", id2)).close_reason).toHaveLength(200);
  });
  it("merge moves votes and followers once, and tells where it went", async () => {
    const into = await request({ title: "Swap A/B buttons", status: "accepted" });
    const id = await request({ title: "Swap buttons", person_id: reporter });
    const other = await person("pip");
    await vote(into, other); await vote(id, other); await vote(id, reporter);
    await env.DB.prepare("INSERT INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, reporter).run();
    await act(`/board/inbox/${id}/merge/${into}`);
    expect(await one("SELECT status, merged_into FROM requests WHERE id = ?", id)).toEqual({ status: "merged", merged_into: into });
    expect(await one("SELECT COUNT(*) AS n FROM votes WHERE request_id = ?", into)).toEqual({ n: 2 });
    expect(await one("SELECT COUNT(*) AS n FROM follows WHERE request_id = ? AND person_id = ?", into, reporter)).toEqual({ n: 1 });
    expect(await told(reporter)).toEqual([`Merged into #${into}: Swap A/B buttons`]);
  });
  it("a post that asked to join an item keeps it on its card, with one press to merge", async () => {
    const into = await request({ title: "Battery icon", status: "accepted" }), id = await request({ title: "Swap buttons", person_id: reporter });
    await env.DB.prepare("UPDATE requests SET merged_into = ? WHERE id = ?").bind(into, id).run();
    const t = await (await call("/board/inbox", { cookie: m })).text();
    expect(t).toContain(`Wants to join #${into}: <b>Battery icon</b>.`);
    expect(t).toContain(`<form method="post" action="/board/inbox/${id}/merge/${into}"><button class="btn full">Merge into #${into}</button></form>`);
  });
  it("the page to merge a post says the nearest item with its votes, one press away, then lists the rest", async () => {
    const far = await request({ title: "Swap the buttons", status: "accepted" }), near = await request({ title: "Swap A/B buttons system wide", status: "accepted" }), id = await request({ title: "Swap buttons system wide please", person_id: reporter });
    await vote(near, reporter);
    const page = async q => (await call(`/board/inbox/${id}/merge${q}`, { cookie: m })).text(), t = await page("");
    expect(t).toContain(`Looks like <b>#${near} Swap A/B buttons system wide</b> (1 vote).`);
    expect(t).toContain(`<form method="post" action="/board/inbox/${id}/merge/${near}"><button class="btn pri full">Merge into #${near}</button></form>`);
    expect([...t.matchAll(/<li><span><b>#(\d+)/g)].map(x => Number(x[1]))).toEqual([near, far]);
    // A search is the reader's own, and an item on the Board is compared before it is merged
    expect(await page("?q=swap")).not.toContain("Looks like");
    expect(await (await call(`/board/inbox/${far}/merge?back=1`, { cookie: m })).text()).not.toMatch(/Looks like|Merge into #/);
    await act(`/board/inbox/${id}/merge/${near}`);
    expect(await one("SELECT status, merged_into FROM requests WHERE id = ?", id)).toEqual({ status: "merged", merged_into: near });
  });
  it("merge search: #41 finds 41 first; before typing, the best matches", async () => {
    const a = await request({ title: "Swap A/B buttons", status: "accepted" });
    const b = await request({ title: "Battery icon", status: "accepted" });
    const id = await request({ title: "Swap buttons", person_id: reporter });
    const before = await (await call(`/board/inbox/${id}/merge`, { cookie: m })).text();
    expect(before).toContain("Swap A/B buttons");
    const byNumber = await (await call(`/board/inbox/${id}/merge?q=%23${b}`, { cookie: m })).text();
    expect(byNumber.indexOf("Battery icon")).toBeGreaterThan(-1);
    expect(byNumber.indexOf("Battery icon")).toBeLessThan(byNumber.indexOf("Swap A/B") < 0 ? Infinity : byNumber.indexOf("Swap A/B"));
    const side = await (await call(`/board/inbox/${id}/merge/${a}`, { cookie: m })).text();
    expect(side).toContain("Swap buttons");
    expect(side).toContain("Swap A/B buttons");
    expect(side).toContain(`action="/board/inbox/${id}/merge/${a}"`);
  });
  it("hide tells nobody", async () => {
    const id = await request({ person_id: reporter });
    await act(`/board/inbox/${id}/hide`);
    expect(await one("SELECT status FROM requests WHERE id = ?", id)).toEqual({ status: "hidden" });
    expect(await told(reporter)).toEqual([]);
  });
  it("block hides every post of that person, and their votes stop counting", async () => {
    const a = await request({ person_id: reporter }), b = await request({ person_id: reporter, status: "accepted" });
    const other = await request({ status: "accepted" });
    await vote(other, reporter);
    await act(`/board/inbox/${a}/block`);
    expect((await env.DB.prepare("SELECT status FROM requests WHERE person_id = ?").bind(reporter).all()).results.map(r => r.status)).toEqual(["hidden", "hidden"]);
    expect(await one("SELECT blocked FROM people WHERE id = ?", reporter)).toEqual({ blocked: 1 });
    const t = await (await call("/board")).text();
    expect(t).toMatch(new RegExp(`/board/${other}/vote[\\s\\S]*?<span>0</span>`));
    void b;
  });
});

describe("on a request's page", () => {
  it("needs design, area and the done list", async () => {
    const id = await request({ status: "accepted" });
    await act(`/board/${id}/needs-design`);
    await act(`/board/${id}/area`, { area: "site" });
    await act(`/board/${id}/done`, { add: "Works on the Pixel 2" });
    const item = await one("SELECT id FROM done_items WHERE request_id = ?", id);
    await act(`/board/${id}/done`, { tick: String(item.id) });
    expect(await one("SELECT needs_design, area FROM requests WHERE id = ?", id)).toEqual({ needs_design: 1, area: "site" });
    expect(await one("SELECT text, ok FROM done_items WHERE request_id = ?", id)).toEqual({ text: "Works on the Pixel 2", ok: 1 });
    const t = await (await call(`/board/${id}`)).text();
    expect(t).toContain("Done means");
    expect(t).toContain("Works on the Pixel 2");
    expect(t).toContain("Needs design");
  });
});
