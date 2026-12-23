// The board list: one column; find by words, handheld and kind; status tabs
// apart from the sort; the post button beside the title
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, vote, person } from "./helpers.js";

beforeEach(wipe);
const text = async r => (await r).text();
// A row's title, after the kind's mark a phone shows before it
const titles = t => [...t.matchAll(/<span class="ti">(?:<span class="kd">[\s\S]*?<\/span><span class="itemno">#\d+<\/span> )?([^<]*)<\/span>/g)].map(m => m[1]);

describe("finding a request", () => {
  beforeEach(async () => {
    await request({ status: "accepted", kind: "bug", title: "Screen stays black after sleep", handheld: "R36S" });
    await request({ status: "progress", kind: "bug", title: "Sound crackles in PSP games", body: "PPSSPP audio pops", handheld: "GKD Pixel 2" });
    await request({ status: "accepted", kind: "idea", title: "Hide games I finished", handheld: "Every handheld" });
    await request({ status: "released", kind: "bug", title: "Black screen on boot", handheld: "R36S" });
  });
  it("by words, in the title or the text", async () => {
    expect(titles(await text(call("/board?q=black+sleep")))).toEqual(["Screen stays black after sleep"]);
    expect(titles(await text(call("/board?q=ppsspp")))).toEqual(["Sound crackles in PSP games"]);
  });
  it("by handheld (Every handheld's requests too) and by kind", async () => {
    expect(titles(await text(call("/board?hh=R36S"))).sort()).toEqual(["Hide games I finished", "Screen stays black after sleep"]);
    expect(titles(await text(call("/board?kind=idea")))).toEqual(["Hide games I finished"]);
  });
  it("status tabs keep the search; Released finds the released one", async () => {
    const t = await text(call("/board?f=released&q=black"));
    expect(titles(t)).toEqual(["Black screen on boot"]);
    expect(t).toMatch(/<a href="\/board\?q=black"[^>]*>Open<\/a>/);
  });
  it("sorts by votes or by newest", async () => {
    const id = (await env.DB.prepare("SELECT id FROM requests WHERE title LIKE 'Hide%'").first()).id;
    await vote(id, await person("a")); await vote(id, await person("b"));
    // In progress first, whatever its votes, then the most voted
    expect(titles(await text(call("/board"))).slice(0, 2)).toEqual(["Sound crackles in PSP games", "Hide games I finished"]);
    expect(titles(await text(call("/board?sort=newest")))[0]).toBe("Hide games I finished");
    expect(titles(await text(call("/board?sort=newest")))[2]).toBe("Screen stays black after sleep");
  });
  it("puts what is merged below what is in progress, whatever its votes, and above the rest", async () => {
    const id = async like => (await env.DB.prepare("SELECT id FROM requests WHERE title LIKE ?").bind(like).first()).id;
    const merged = await id("Screen%");
    await env.DB.prepare("UPDATE requests SET status = 'progress' WHERE id = ?").bind(merged).run();
    await env.DB.prepare("INSERT INTO prs (number, request_id, rel, state) VALUES (901, ?, 'fixes', 'merged')").bind(merged).run();
    await vote(merged, await person("a")); await vote(merged, await person("b"));
    await vote(await id("Hide%"), await person("c"));
    const order = ["Sound crackles in PSP games", "Screen stays black after sleep", "Hide games I finished"];
    expect(titles(await text(call("/board"))).slice(0, 3)).toEqual(order);
    // A second fix still open: the item is in progress again, its votes count
    await env.DB.prepare("INSERT INTO prs (number, request_id, rel, state) VALUES (902, ?, 'fixes', 'open')").bind(merged).run();
    expect(titles(await text(call("/board"))).slice(0, 2)).toEqual([order[1], order[0]]);
  });
  it("puts every item in progress first, by votes among them", async () => {
    const work = (await env.DB.prepare("SELECT id FROM requests WHERE title LIKE 'Screen%'").first()).id;
    await env.DB.prepare("UPDATE requests SET status = 'progress' WHERE id = ?").bind(work).run();
    await vote(work, await person("a"));
    expect(titles(await text(call("/board"))).slice(0, 3)).toEqual(["Screen stays black after sleep", "Sound crackles in PSP games", "Hide games I finished"]);
  });
  it("says how many it found, and what to do when none match", async () => {
    expect(await text(call("/board?q=black+sleep"))).toContain("1 request");
    const t = await text(call("/board?q=zzzz"));
    expect(t).toContain("Nothing matches");
    expect(t).toContain('href="/board/new"');
  });
  describe("a number", () => {
    const ids = async q => [...(await text(q)).matchAll(/<a class="rt" href="\/board\/(\d+)"/g)].map(m => Number(m[1]));
    const named = async like => (await env.DB.prepare("SELECT id FROM requests WHERE title LIKE ?").bind(like).first()).id;
    it("with or without # is that item first, then what has the words, and never twice", async () => {
      const id = await named("Hide%"), other = await request({ status: "progress", title: `Like #${id}, for ports` });
      // The words alone would put the one in progress first
      expect(await ids(call(`/board?q=${id}`))).toEqual(expect.arrayContaining([id, other]));
      for (const q of [`${id}`, `%23${id}`, `+%23${id}+`]) expect((await ids(call(`/board?q=${q}`)))[0], q).toBe(id);
      expect(await ids(call(`/board?q=%23${id}`))).toEqual([id, other]);
      await env.DB.prepare("UPDATE requests SET body = ? WHERE id = ?").bind(`See #${id}`, id).run();
      expect(await ids(call(`/board?q=%23${id}`))).toEqual([id, other]);
      expect(await text(call(`/board?q=%23${id}`))).toContain(`2 requests for "#${id}"`.replaceAll('"', "&quot;"));
    });
    it("is found from any tab, whatever handheld and kind are picked", async () => {
      const out = await named("Black screen%"), idea = await named("Hide%");
      expect(await ids(call(`/board?q=%23${out}`))).toEqual([out]);
      expect(await ids(call(`/board?f=ready&kind=bug&hh=R36S&q=%23${idea}`))).toEqual([idea]);
      // The filters hold for the words
      expect(await ids(call(`/board?kind=idea&q=black`))).toEqual([]);
    });
    it("of no item, or of one this viewer may not see, is nothing", async () => {
      expect(await text(call("/board?q=%23999999"))).toContain("Nothing matches");
      const fresh = await request({ title: "Just posted" }), [c] = await signedIn("sami");
      expect(await ids(call(`/board?q=%23${fresh}`))).toEqual([]);
      expect(await ids(call(`/board?q=%23${fresh}`, { cookie: c }))).toEqual([fresh]);
      for (const status of ["hidden", "merged", "closed", "draft"]) { await env.DB.prepare("UPDATE requests SET status = ? WHERE id = ?").bind(status, fresh).run(); expect(await ids(call(`/board?q=%23${fresh}`, { cookie: c })), status).toEqual([]); }
    });
    it("with other words is words", async () => {
      const id = await named("Hide%");
      for (const q of [`${id}+sleep`, `%23${id}x`, `%23%23${id}`, "1234567890123"]) expect(await ids(call(`/board?q=${q}`)), q).not.toContain(id);
    });
  });
  it("the old top and newest links still work", async () => {
    expect(titles(await text(call("/board?f=newest"))).length).toBe(3);
    expect(titles(await text(call("/board?f=top"))).length).toBe(3);
  });
});

describe("the page", () => {
  it("has the post button beside the title, a finder, and one column of rows", async () => {
    const t = await text(call("/board"));
    expect(t).toMatch(/<div class="boardhead">[\s\S]*<h1>Bugs and ideas<\/h1>[\s\S]*<a class="btn pri" href="\/board\/new">/);
    expect(t).toMatch(/<form class="finder" method="get" action="\/board" role="search">/);
    expect(t).toContain('name="q"'); expect(t).toContain('name="hh"'); expect(t).toContain('name="kind"'); expect(t).toContain('name="sort"');
    const css = await text(call("/board/board.css"));
    expect(css).not.toContain(".rows { grid-template-columns: minmax(0, 1fr) minmax(0, 1fr); }");
  });
});

describe("the profile", () => {
  it("a merged request says which one it joined, and Delete my account is its own line", async () => {
    const [c, p] = await signedIn("sami");
    const into = await request({ status: "accepted" });
    const id = await request({ person_id: p });
    await env.DB.prepare("UPDATE requests SET status = 'merged', merged_into = ? WHERE id = ?").bind(into, id).run();
    const t = await text(call("/board/me", { cookie: c }));
    expect(t).toContain(`Joined #${into}`);
    expect(t).toContain(`<span class="minimeta"><span class="itemno">#${id}</span> <span class="chip merged">`);
    expect(t).toMatch(/<p class="danger"><a href="\/board\/me\/delete">Delete my account<\/a><\/p>/);
  });
});

describe("who posted it", () => {
  it("each row names its author, or the person it came from on Discord or GitHub", async () => {
    const sami = await person("sami");
    await request({ status: "accepted", title: "Posted here", person_id: sami });
    await request({ status: "accepted", title: "From Discord", origin_provider: "discord", origin_id: "1", origin_name: "moroboshi69" });
    await request({ status: "accepted", title: "From the tracker", origin_provider: "tracker", origin_id: "t1", origin_name: "tracker" });
    const t = await text(call("/board"));
    expect(t).toMatch(/Posted here<\/span>[^]*?by sami/);
    expect(t).toMatch(/From Discord<\/span>[^]*?by moroboshi69/);
    // The tracker is never shown as a source
    expect(t).not.toContain("by tracker");
  });
});
