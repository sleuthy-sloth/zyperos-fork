// The board list: one column; find by words, handheld and kind; status tabs
// apart from the sort; the post button beside the title
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, signedIn, vote, person } from "./helpers.js";
import { listRequests } from "../src/db.js";

beforeEach(wipe);
const text = async r => (await r).text();
// A row's title, after the kind's mark a phone shows before it
const titles = t => [...t.matchAll(/<span class="ti">(?:<span class="kd">[\s\S]*?<\/span>)?([^<]*)<\/span>/g)].map(m => m[1]);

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

describe("the order of the list", () => {
  // The rule, said in SQL and counted from the tables: who works on it first,
  // then what is merged and waits for a build, then the votes, and of two alike
  // the newer one. What was released is by its last change
  const VOTES = "(SELECT COUNT(*) FROM votes v JOIN people p ON p.id = v.person_id WHERE v.request_id = r.id AND p.blocked = 0 AND p.deleted_at IS NULL AND p.seasoned_at <= CAST(strftime('%s', 'now') AS INTEGER) * 1000)";
  const MERGED = "(EXISTS (SELECT 1 FROM prs WHERE request_id = r.id AND rel = 'fixes' AND state = 'merged') AND NOT EXISTS (SELECT 1 FROM prs WHERE request_id = r.id AND state IN ('open', 'draft')))";
  const TOP = `(r.status = 'progress' AND NOT ${MERGED}) DESC, (r.status = 'progress') DESC, ${VOTES} DESC, r.id DESC`, OPEN = "r.status IN ('accepted', 'progress', 'ready')";
  const TAB = { open: OPEN, ready: "r.status = 'ready'", released: "r.status = 'released'", new: "r.status = 'new'", picked: `${OPEN} AND EXISTS (SELECT 1 FROM interest i WHERE i.request_id = r.id AND i.person_id = ?1)`, other: OPEN };
  const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
  // 90 items, few values of each kind, so most have others that are the same in all but the number
  async function board() {
    const people = []; for (let i = 0; i < 6; i++) people.push(await person("p" + i, { young: i === 5 }));
    await run("UPDATE people SET blocked = 1 WHERE id = ?", people[4]);
    const list = [], add = (sql, ...b) => list.push(env.DB.prepare(sql).bind(...b)), STATUS = ["accepted", "progress", "progress", "ready", "released", "new", "accepted", "released", "hidden", "progress"];
    for (let i = 1; i <= 90; i++) {
      add("INSERT INTO requests (id, kind, title, body, status, handheld, person_id, area, planned_for, created_at, updated_at) VALUES (?, ?, ?, ?, ?, ?, ?, 'firmware', ?, ?, ?)", i, i % 3 ? "bug" : "idea", i % 4 ? "Sound of a game" : "Screen " + i, i % 5 ? "words" : "See #12",
        STATUS[i % 10], ["R36S", "GKD Pixel 2", "Every handheld", null][i % 4], people[i % 6], i % 4 === 1 ? "1.1.3" : null, 1000 + i, 5000 + (i * 7) % 5);
      for (let v = 0; v < (i * 5) % 7 && v < 6; v++) add("INSERT INTO votes (request_id, person_id) VALUES (?, ?)", i, people[v]);
      if (i % 3 === 1) add("INSERT INTO prs (number, request_id, rel, state) VALUES (?, ?, 'fixes', ?)", 1000 + i, i, i % 2 ? "merged" : "open");
      if (i % 9 === 1) add("INSERT INTO prs (number, request_id, rel, state) VALUES (?, ?, 'part', ?)", 2000 + i, i, ["draft", "merged", "closed"][i % 3]);
      if (i % 4 === 2) add("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, 1)", i, people[0]);
    }
    await env.DB.batch(list);
    return people[0];
  }
  it("is the rule's for each tab, sort, search, handheld, kind, version and viewer, also where the list is cut", async () => {
    const me = await board(), all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results.map(r => r.id);
    let seen = 0;
    for (const tab of Object.keys(TAB)) for (const sort of ["top", "newest", "other"]) for (const q of ["", "sound", "screen see", "12", "#30", "#4"]) for (const hh of ["", "R36S"]) for (const kind of ["", "bug"]) for (const planned of ["", "1.1.3"]) for (const viewerId of tab === "picked" ? [me] : [0, me]) {
      const where = [TAB[tab], ...q.split(" ").filter(Boolean).map(w => `(lower(r.title) LIKE '%${w}%' OR lower(r.body) LIKE '%${w}%')`), hh ? `(r.handheld = '${hh}' OR r.handheld = 'Every handheld' OR r.handheld IS NULL)` : "1", kind ? `r.kind = '${kind}'` : "1", planned ? `r.planned_for = '${planned}'` : "1", "?1 = ?1"];
      const order = tab === "released" && sort !== "newest" && sort !== "other" ? "r.updated_at DESC, r.id DESC" : sort === "newest" ? "r.id DESC" : TOP, n = q.match(/^#?(\d+)$/);
      const item = n ? await all(`SELECT r.id FROM requests r WHERE r.id = ? AND r.status IN ('accepted', 'progress', 'ready', 'released'${viewerId ? ", 'new'" : ""})`, Number(n[1])) : [];
      const want = [...item, ...(await all(`SELECT r.id FROM requests r WHERE ${where.join(" AND ")} ORDER BY ${order}`, viewerId)).filter(id => !item.includes(id))], what = JSON.stringify({ tab, sort, q, hh, kind, planned, viewerId });
      for (const limit of [200, 7]) expect((await listRequests(env.DB, { tab, sort, q, hh, kind, planned, viewerId, limit })).map(r => r.id), `${what}, ${limit}`).toEqual(want.slice(0, limit));
      seen += want.length;
    }
    expect(seen).toBeGreaterThan(1000);
  }, 30000);
});

describe("the profile", () => {
  it("a merged request says which one it joined, and Delete my account is its own line", async () => {
    const [c, p] = await signedIn("sami");
    const into = await request({ status: "accepted" });
    const id = await request({ person_id: p });
    await env.DB.prepare("UPDATE requests SET status = 'merged', merged_into = ? WHERE id = ?").bind(into, id).run();
    const t = await text(call("/board/me", { cookie: c }));
    expect(t).toContain(`Joined #${into}`);
    expect(t).toContain(`<span class="minimeta">#${id} <span class="chip merged">`);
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
