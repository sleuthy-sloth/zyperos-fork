// Item history: every text change is kept (edits), and one stream mixes
// steps, edits, files, interest and comments in time order.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person, signedIn } from "./helpers.js";
import { translateRequest, translateComment, MODEL } from "../src/translate.js";
import { stream, viaLabel, wordDiff } from "../src/history.js";
import { personById } from "../src/db.js";

beforeEach(wipe);
const model = answer => ({ async run(m, input) { return { response: answer(JSON.parse(input.messages[1].content)) }; } });
const edits = async () => (await env.DB.prepare("SELECT request_id, comment_id, field, old, new, person_id, via, kind FROM edits ORDER BY id").all()).results;
const tarik = () => signedIn("tarik", { github: "tarikbc", maint: true });
const pid = async name => (await env.DB.prepare("SELECT id FROM people WHERE name = ?").bind(name).first()).id;

describe("edits", () => {
  it("a maintainer's edit records the old and new text, one row per changed field", async () => {
    const id = await request({ status: "accepted", kind: "bug", body: "Old text" });
    const [c] = await tarik();
    await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Clean title", body: "New text", kind: "bug", handheld: "GKD Pixel 2" } });
    const t = await pid("tarik");
    expect(await edits()).toEqual([
      { request_id: id, comment_id: null, field: "title", old: "A request", new: "Clean title", person_id: t, via: null, kind: "edit" },
      { request_id: id, comment_id: null, field: "body", old: "Old text", new: "New text", person_id: t, via: null, kind: "edit" }]);
    await call(`/board/${id}/edit`, { method: "POST", cookie: c, form: { title: "Clean title", body: "New text", kind: "idea", handheld: "GKD Pixel 2" } });
    expect((await edits()).length).toBe(2);
  });
  it("a draft's edit records the maintainer's change", async () => {
    const id = await request({ status: "draft", title: "Draft title", body: "Draft text" });
    const [c] = await tarik();
    await call(`/board/inbox/${id}/draft`, { method: "POST", cookie: c, form: { title: "Better title", body: "Draft text", action: "save" } });
    expect((await edits()).map(e => [e.field, e.old, e.new, e.kind])).toEqual([["title", "Draft title", "Better title", "edit"]]);
  });
  it("a translation records a translate row with the original as old", async () => {
    const id = await request({ status: "accepted", title: "Título", body: "Texto" });
    await translateRequest({ ...env, AI: model(() => ({ lang: "pt", title: "Title", body: "Text" })) }, id);
    const pidV = await person("vieira");
    const cid = (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'Olá', ?) RETURNING id").bind(id, pidV, Date.now()).first()).id;
    await translateComment({ ...env, AI: model(() => ({ lang: "pt", title: "", body: "Hello" })) }, cid);
    expect(await edits()).toEqual([
      { request_id: id, comment_id: null, field: "title", old: "Título", new: "Title", person_id: null, via: "Workers AI", kind: "translate" },
      { request_id: id, comment_id: null, field: "body", old: "Texto", new: "Text", person_id: null, via: "Workers AI", kind: "translate" },
      { request_id: id, comment_id: cid, field: "comment", old: "Olá", new: "Hello", person_id: null, via: "Workers AI", kind: "translate" }]);
  });
  it("the migration copies today's originals into translate rows", async () => {
    const { BACKFILL_SQL } = await import("../src/history.js");
    const id = await request({ status: "accepted", title: "Title", body: "Text" });
    await env.DB.prepare("UPDATE requests SET lang = 'pt', orig_title = 'Título', orig_body = 'Texto' WHERE id = ?").bind(id).run();
    await env.DB.batch(BACKFILL_SQL.map(q => env.DB.prepare(q)));
    expect((await edits()).map(e => [e.field, e.old, e.new, e.kind, e.via])).toEqual([["title", "Título", "Title", "translate", "Workers AI"], ["body", "Texto", "Text", "translate", "Workers AI"]]);
  });
});

describe("history lines", () => {
  it("done means, area, needs design and crash write history lines", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const [c] = await tarik();
    const post = (path, form) => call(`/board/${id}/${path}`, { method: "POST", cookie: c, form });
    await post("done", { add: "Boots in 10 s" });
    const line = (await env.DB.prepare("SELECT id FROM done_items WHERE request_id = ?").bind(id).first()).id;
    await post("done", { tick: String(line) });
    await post("done", { tick: String(line) });
    await post("done", { remove: String(line) });
    await post("area", { area: "site" });
    await post("needs-design", {});
    await post("needs-design", {});
    await post("crash", {});
    const t = await pid("tarik");
    const ev = (await env.DB.prepare("SELECT text, person_id FROM events WHERE request_id = ? AND text NOT IN ('Accepted', 'Set by the test') ORDER BY id").bind(id).all()).results;
    expect(ev.map(e => e.text)).toEqual(['Done means: added "Boots in 10 s"', 'Done means: ticked "Boots in 10 s"', 'Done means: unticked "Boots in 10 s"', 'Done means: removed "Boots in 10 s"',
      "Area: Site", "Needs design", "Design is agreed"]);
    expect(ev.every(e => e.person_id === t)).toBe(true);
  });
});

// Rows at fixed times, as the stream reads them
const T = 1797600000000;
const ev = (id, text, at, o = {}) => env.DB.prepare("INSERT INTO events (request_id, text, person_id, created_at, step, via) VALUES (?, ?, ?, ?, ?, ?)").bind(id, text, o.person ?? null, at, o.step ?? "accepted", o.via ?? null).run();
const ed = (id, o) => env.DB.prepare("INSERT INTO edits (request_id, comment_id, field, old, new, person_id, via, kind, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)")
  .bind(id, o.comment ?? null, o.field ?? "body", o.old ?? "old words", o.neu ?? "new words", o.person ?? null, o.via ?? null, o.kind ?? "edit", o.at).run();
const cm = async (id, who, body, at, o = {}) => (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at, hidden, orig_body, lang) VALUES (?, ?, ?, ?, ?, ?, ?) RETURNING id")
  .bind(id, who, body, at, o.hidden ? 1 : 0, o.orig ?? null, o.orig ? "pt" : null).first()).id;
let slot = 0;
const file = (id, who, kind, at, o = {}) => env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, created_at, kind, name, comment_id) VALUES (?, ?, ?, ?, 1, ?, ?, ?, ?, ?)")
  .bind("k" + (++slot), id, who, kind === "video" ? "video/mp4" : kind === "log" ? "application/gzip" : "image/png", slot, at, kind === "comment" ? "comment" : kind, o.name ?? null, o.comment ?? null).run();
const viewer = async (name, o) => { const [, id] = await signedIn(name, o); const p = await personById(env.DB, id); return { ...p, roles: new Set(o && o.maint ? ["maint", "mod", "dev"] : o && o.github ? ["dev"] : []) }; };

describe("stream", () => {
  it("mixes events, edits, files, interest and comments in time order", async () => {
    const vieira = await person("vieira"), ana = await person("ana");
    const id = await request({ title: "No sound", body: "new words" });
    await env.DB.prepare("UPDATE requests SET person_id = ? WHERE id = ?").bind(vieira, id).run();
    await ev(id, "Posted by vieira", T, { step: "new", person: vieira });
    await file(id, vieira, "log", T + 1000, { name: "logs.tar.gz" });
    await ev(id, "Accepted", T + 2000, { step: "accepted" });
    await cm(id, vieira, "It works now", T + 3000);
    await env.DB.prepare("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, ?)").bind(id, ana, T + 4000).run();
    await ed(id, { at: T + 5000 });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    expect((await stream(env, r, null)).map(e => e.kind)).toEqual(["step", "files", "step", "comment", "interest", "edit"]);
  });
  it("a comment's pictures are not a files line, and three pictures in a minute are one line", async () => {
    const v = await person("vieira");
    const id = await request({});
    const c = await cm(id, v, "Look", T);
    await file(id, v, "comment", T, { comment: c });
    for (const i of [1, 2, 3]) await file(id, v, "picture", T + 60000 + i * 1000);
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    const s = await stream(env, r, null);
    expect(s.filter(e => e.kind === "files").map(e => e.text)).toEqual(["added 3 pictures"]);
    expect(s.find(e => e.kind === "comment").comment.pics.length).toBe(1);
  });
  it("old text: the author and the team see it, a voter and a signed-out viewer do not", async () => {
    const team = await viewer("tarik", { github: "tarikbc", maint: true }), voter = await viewer("vic");
    const author = await viewer("vieira");
    const id = await request({});
    await env.DB.prepare("UPDATE requests SET person_id = ? WHERE id = ?").bind(author.id, id).run();
    await ed(id, { at: T, person: team.id });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    const old = async p => (await stream(env, r, p)).find(e => e.kind === "edit").old;
    expect(await old(team)).toBe("old words");
    expect(await old(author)).toBe("old words");
    expect(await old(voter)).toBeUndefined();
    expect(await old(null)).toBeUndefined();
  });
  it("no author account: only the team sees old text", async () => {
    const team = await viewer("tarik", { github: "tarikbc", maint: true }), voter = await viewer("vic");
    const id = await request({});
    await ed(id, { at: T, person: team.id });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    expect((await stream(env, r, voter)).find(e => e.kind === "edit").old).toBeUndefined();
    expect((await stream(env, r, team)).find(e => e.kind === "edit").old).toBe("old words");
  });
  it("after a team edit of the body, the body's translation original is hidden from voters; the title's stays public", async () => {
    const team = await viewer("tarik", { github: "tarikbc", maint: true });
    const id = await request({});
    await env.DB.prepare("UPDATE requests SET lang = 'pt' WHERE id = ?").bind(id).run();
    await ed(id, { at: T, kind: "translate", field: "title", old: "Título", neu: "Title", via: "Workers AI" });
    await ed(id, { at: T, kind: "translate", field: "body", old: "Palavras ruins", neu: "Bad words", via: "Workers AI" });
    await ed(id, { at: T + 1000, field: "body", old: "Bad words", neu: "Clean words", person: team.id });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    const s = JSON.stringify(await stream(env, r, null));
    expect(s).toContain("Título");
    expect(s).not.toContain("Palavras ruins");
    expect(s).not.toContain("Bad words");
  });
  it("two edits in the same millisecond keep their order", async () => {
    const id = await request({});
    await ed(id, { at: T, field: "title", old: "a", neu: "b" });
    await ed(id, { at: T, field: "body", old: "c", neu: "d" });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    expect((await stream(env, r, null)).map(e => e.field)).toEqual(["title", "body"]);
  });
  it("log names only for people who may open logs", async () => {
    const team = await viewer("tarik", { github: "tarikbc", maint: true }), dev = await viewer("kai", { github: "kai-dev" });
    const v = await person("vieira");
    const id = await request({ status: "accepted" });
    await file(id, v, "log", T, { name: "zyperos-logs.tar.gz" });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    expect(JSON.stringify(await stream(env, r, dev))).not.toContain("zyperos-logs.tar.gz");
    expect(JSON.stringify(await stream(env, r, team))).toContain("zyperos-logs.tar.gz");
  });
  it("hidden comments and their translations are left out", async () => {
    const v = await person("vieira");
    const id = await request({});
    const c = await cm(id, v, "Bad", T, { hidden: true, orig: "Ruim" });
    await ed(id, { at: T, kind: "translate", field: "comment", comment: c, old: "Ruim", neu: "Bad", via: "Workers AI" });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    expect(await stream(env, r, null)).toEqual([]);
  });
  it("show comments returns only comments", async () => {
    const v = await person("vieira");
    const id = await request({});
    await ev(id, "Accepted", T);
    await cm(id, v, "Hi", T + 1);
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    expect((await stream(env, r, null, { show: "comments" })).map(e => e.kind)).toEqual(["comment"]);
  });
  it("viaLabel", () => {
    expect(viaLabel("Claude Code (zyper-board)")).toBe("MCP");
    expect(viaLabel(null)).toBe(null);
    expect(viaLabel("import")).toBe("import");
    expect(viaLabel("Workers AI")).toBe("Workers AI");
  });
  it("wordDiff", () => {
    expect(wordDiff("His speaker only works", "The speaker only works")).toEqual([{ op: "-", text: "His" }, { op: "+", text: "The" }, { op: "=", text: "speaker only works" }]);
  });
});

describe("stream: review fixes", () => {
  it("a log's sender is named only to people who may open logs, and to the sender", async () => {
    const team = await viewer("tarik", { github: "tarikbc", maint: true }), voter = await viewer("vic");
    const bob = await viewer("bob");
    const id = await request({ status: "accepted" });
    await file(id, bob.id, "log", T, { name: "l.tar.gz" });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    const who = async p => (await stream(env, r, p)).find(e => e.kind === "files").who;
    expect(await who(null)).toBe(null);
    expect(await who(voter)).toBe(null);
    expect(await who(bob)).toBe("bob");
    expect(await who(team)).toBe("bob");
  });
  it("a translation of the title and the text at once is one line", async () => {
    const id = await request({});
    await env.DB.prepare("UPDATE requests SET lang = 'pt' WHERE id = ?").bind(id).run();
    await ed(id, { at: T, kind: "translate", field: "title", old: "Título", neu: "Title", via: "Workers AI" });
    await ed(id, { at: T, kind: "translate", field: "body", old: "Texto", neu: "Text", via: "Workers AI" });
    const r = await env.DB.prepare("SELECT * FROM requests WHERE id = ?").bind(id).first();
    const lines = (await stream(env, r, null)).filter(e => e.kind === "edit");
    expect(lines.length).toBe(1);
    expect(lines[0].old).toBe("Título\n\nTexto");
  });
  it("It was a crash stays a secret: no public history line", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const [c] = await tarik();
    await call(`/board/${id}/crash`, { method: "POST", cookie: c, form: {} });
    expect(await (await call(`/board/${id}`)).text()).not.toContain("It was a crash");
  });
});

describe("history polish", () => {
  it("Show the change keeps line breaks", () => {
    expect(wordDiff("one\ntwo", "one\nthree")).toEqual([{ op: "=", text: "one\n" }, { op: "-", text: "two" }, { op: "+", text: "three" }]);
  });
  it("a long text with one change is diffed around the change", () => {
    const words = n => Array.from({ length: n }, (_, i) => "w" + i).join(" ");
    const a = words(3000) + " old " + words(3000), b = words(3000) + " new " + words(3000);
    const d = wordDiff(a, b);
    expect(d.map(x => x.op)).toEqual(["=", "-", "+", "="]);
    expect(d[1].text).toBe("old");
  });
  it("history dates carry the year when it is not this one", async () => {
    const id = await request({ status: "accepted" });
    await env.DB.prepare("INSERT INTO events (request_id, text, created_at, step) VALUES (?, 'Old step', ?, 'accepted')").bind(id, Date.UTC(2025, 2, 3, 10, 0)).run();
    expect(await (await call(`/board/${id}`)).text()).toMatch(/Old step · <time[^>]*>3 Mar 2025, 10:00 UTC<\/time>/);
  });
  it("an account merge moves its edits", async () => {
    const { mergePeople } = await import("../src/auth/oauth.js");
    const keep = await person("keep"), drop = await person("drop");
    const id = await request({});
    await ed(id, { at: T, person: drop });
    await mergePeople(env.DB, keep, drop);
    expect(await env.DB.prepare("SELECT person_id FROM edits").first()).toEqual({ person_id: keep });
  });
});

