// A tool reads its drafts' outcome, and an item's pictures, videos and
// Helpful counts.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";
import { dtb } from "./fixtures.js";
import { toolToken, session, tool } from "./oauth-helpers.js";
import { meter } from "./rows.js";
import { runDraft } from "../src/mcp/drafts.js";

beforeEach(wipe);
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
async function as(name, o) {
  const [c, id] = await signedIn(name, o);
  const tok = await toolToken(c); const s = await session(tok);
  return { c, id, tok, sid: s.id };
}
const draft = (pid, tool, status, result, rid, t = 1) => env.DB.prepare("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, created_at, status, result) VALUES (?, 'Claude Code', ?, '{}', ?, ?, ?, ?, ?) RETURNING id")
  .bind(pid, tool, `${tool} #${rid}`, rid, t, status, result).first();

describe("drafts", () => {
  it("one by its id is there whole, for its own person, in one row; the list is short", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true }), it1 = await request({ status: "accepted", title: "One" }), it2 = await request({ status: "accepted", title: "Two" }), body = "First line.\n\n" + "Words ".repeat(300).trim();
    const post = { kind: "bug", title: "Black screen after sleep", body, handheld: "R36S", version: "1.1.2" };
    for (const [name, args] of [["post", { ...post, confirm: true, for: { provider: "github", id: "77", name: "ana", url: "https://github.com/tarikbc/ZyperOS/issues/1" } }], ["comment", { id: it1, body }], ["merge", { id: it1, into: it2 }], ["ask_reporter", { id: it1, needs: ["logs"], note: "After a quick resume, please." }], ["close", { id: it1, reason: "other", other: "Same as the panel fix" }], ["comment", { id: it1, body: "a\u200bb" }]])
      expect((await tool(m.tok, m.sid, name, args)).isError, name).toBeFalsy();
    const ids = (await env.DB.prepare("SELECT id FROM mcp_drafts ORDER BY id").all()).results.map(r => r.id), read = async (id, more = {}, o = {}) => (await tool(m.tok, m.sid, "drafts", { id, ...more }, o)).data.drafts;
    expect(ids).toHaveLength(6);
    const whole = []; for (const id of ids) { const [d] = await read(id); expect(d).toMatchObject({ id, state: "waiting" }); whole.push([d.tool, d.content, d.exact]); }
    expect(whole.slice(0, 3)).toEqual([["post", { ...post, for: { provider: "github", id: "77", name: "ana", url: "https://github.com/tarikbc/ZyperOS/issues/1" } }, undefined], ["comment", { id: it1, body }, undefined], ["merge", { id: it1, into: it2 }, undefined]]);
    expect(whole[3]).toEqual(["ask_reporter", { id: it1, needs: ["logs"], note: "After a quick resume, please." }, undefined]);
    expect(whole[4][1]).toMatchObject({ id: it1, other: "Same as the panel fix" });
    expect(whole[5]).toEqual(["comment", { id: it1, body: "a\u200bb" }, expect.stringContaining("a\\u200bb")]);
    expect(await read(ids[1], { state: "ran" })).toEqual([]);
    // What it says is what runs
    expect((await runDraft(env, { waitUntil() {} }, { id: m.id, name: "tarik", roles: new Set(["maint", "dev", "mod"]) }, ids[1])).ok).toBe(true);
    expect((await env.DB.prepare("SELECT body FROM comments").first()).body.replace(/\r\n/g, "\n")).toBe(whole[1][1].body);
    const x = meter(); await tool(m.tok, m.sid, "drafts", { id: ids[2] }, { envOver: { DB: x.DB } });
    expect(x.top(99).split("\n").find(l => l.includes("FROM mcp_drafts WHERE +person_id"))).toMatch(/^1 in 1:/);
    const list = (await tool(m.tok, m.sid, "drafts", {})).data.drafts;
    expect(list).toHaveLength(6);
    for (const d of list) expect(Object.keys(d).filter(k => ["tool", "content", "exact"].includes(k))).toEqual([]);
    expect(JSON.stringify(list)).not.toContain(body);
    const o = await as("other", { github: "othermaint", maint: true });
    expect((await tool(o.tok, o.sid, "drafts", { id: ids[0] })).data.drafts).toEqual([]);
  });
  it("says what became of each draft: waiting, refused on the last try, ran (with its link), dropped", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted" });
    const w = await draft(m.id, "comment", "waiting", null, id, 1);
    const f = await draft(m.id, "close", "waiting", "That did not work.", id, 2);
    const d = await draft(m.id, "comment", "done", `https://zyperos.com/board/${id}#c-last`, id, 3);
    const x = await draft(m.id, "merge", "dropped", null, id, 4);
    const r = await tool(m.tok, m.sid, "drafts", {});
    expect(r.isError).toBeFalsy();
    const by = Object.fromEntries(r.data.drafts.map(z => [z.id, z]));
    expect(by[w.id]).toMatchObject({ state: "waiting", action: `comment #${id}`, item: id, approve_link: `https://zyperos.com/board/inbox/sessions/${w.id}/approve` });
    expect(by[f.id]).toMatchObject({ state: "waiting", last_try: "That did not work." });
    expect(by[d.id]).toMatchObject({ state: "ran", link: `https://zyperos.com/board/${id}#c-last` });
    expect(by[d.id].approve_link).toBeUndefined();
    expect(by[x.id]).toMatchObject({ state: "dropped" });
    expect(r.data.drafts.map(z => z.id)).toEqual([x.id, d.id, f.id, w.id]);
    const only = await tool(m.tok, m.sid, "drafts", { state: "waiting" });
    expect(only.data.drafts.map(z => z.id).sort()).toEqual([w.id, f.id].sort());
    const one = await tool(m.tok, m.sid, "drafts", { id: d.id });
    expect(one.data.drafts).toHaveLength(1);
  });
  it("shows only your own drafts", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const o = await as("kai", { github: "kai", maint: true });
    const id = await request({ status: "accepted" });
    await draft(o.id, "comment", "waiting", null, id);
    expect((await tool(m.tok, m.sid, "drafts", {})).data.drafts).toEqual([]);
  });
});

describe("get_item: pictures, videos and Helpful", () => {
  it("links the item's and each comment's pictures and videos, and counts Helpful", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const [a] = await signedIn("nicky"); const [b] = await signedIn("joshua");
    const id = await request({ status: "accepted" });
    await call(`/board/${id}/comment`, { method: "POST", cookie: a, form: { body: "Here it is." } });
    const cid = (await env.DB.prepare("SELECT id FROM comments").first()).id;
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    const pid = (await env.DB.prepare("SELECT person_id FROM comments").first()).person_id;
    for (const [key, type, slot, kind, c] of [[`r/${id}/p1.png`, "image/png", 0, "picture", null], [`r/${id}/v1.mp4`, "video/mp4", 50, "video", null],
      [`r/${id}/c1.jpg`, "image/jpeg", 1000, "comment", cid], [`r/${id}/c2.mp4`, "video/mp4", 1001, "comment", cid]])
      await run("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, comment_id, created_at) VALUES (?, ?, ?, ?, 1, ?, ?, ?, 1)", key, id, pid, type, slot, kind, c);
    const it = (await tool(m.tok, m.sid, "get_item", { id })).data.item;
    expect(it.pictures).toEqual([`https://zyperos.com/board/media/r/${id}/p1.png`]);
    expect(it.videos).toEqual([`https://zyperos.com/board/media/r/${id}/v1.mp4`]);
    expect(it.comments[0]).toMatchObject({ by: "nicky", helpful: 1, pictures: [`https://zyperos.com/board/media/r/${id}/c1.jpg`], videos: [`https://zyperos.com/board/media/r/${id}/c2.mp4`] });
  });
  it("a comment with none has no media fields and Helpful 0", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const [a] = await signedIn("nicky");
    const id = await request({ status: "accepted" });
    await call(`/board/${id}/comment`, { method: "POST", cookie: a, form: { body: "Plain." } });
    const c = (await tool(m.tok, m.sid, "get_item", { id })).data.item.comments[0];
    expect(c.helpful).toBe(0);
    expect(c.pictures).toBeUndefined();
  });
});

describe("get_item: logs", () => {
  it("lists a device tree the reporter added with the logs, by name and size", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const [a, pid] = await signedIn("xuan");
    const id = await request({ status: "accepted", kind: "bug", person_id: pid });
    const fd = new FormData(); fd.append("file", new File([dtb()], "rk3326-r36s-linux.dtb"));
    expect((await call(`/board/${id}/logs`, { method: "POST", cookie: a, body: fd })).status).toBe(303);
    const logs = (await tool(m.tok, m.sid, "get_item", { id })).data.item.logs;
    expect(logs).toHaveLength(1);
    expect(logs[0]).toMatchObject({ name: "rk3326-r36s-linux.dtb", size: dtb().length });
  });
});

describe("get_item: history", () => {
  it("history says via mcp, never the tool's name", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted" });
    await run("INSERT INTO events (request_id, text, person_id, created_at, step, via) VALUES (?, 'Tarik works on it', ?, ?, 'progress', 'Claude Code (zyper-board)')", id, m.id, Date.now());
    const d = (await tool(m.tok, m.sid, "get_item", { id })).data.item;
    expect(d.history.find(h => h.text === "Tarik works on it").via).toBe("mcp");
    expect(JSON.stringify(d)).not.toContain("Claude Code");
  });
  it("lists edits; old and new only for the team or the author", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const v = await as("vic", {});
    const id = await request({ status: "accepted" });
    await run("INSERT INTO edits (request_id, field, old, new, person_id, kind, created_at) VALUES (?, 'body', 'Old words', 'New words', ?, 'edit', ?)", id, m.id, Date.now());
    const team = (await tool(m.tok, m.sid, "get_item", { id })).data.item.history.find(h => h.text === "edited the text");
    expect(team).toMatchObject({ old: "Old words", new: "New words", via: "website" });
    const voter = (await tool(v.tok, v.sid, "get_item", { id })).data.item.history.find(h => h.text === "edited the text");
    expect(voter.old).toBeUndefined();
    expect(voter.new).toBeUndefined();
  });
});

