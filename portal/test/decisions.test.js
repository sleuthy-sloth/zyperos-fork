// Decisions (src/decisions.js): what a maintainer's session asks, the answer
// only that maintainer's own browser gives, and how the session gets it.
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn } from "./helpers.js";
import { toolToken, session, tool, rpc } from "./oauth-helpers.js";
import { meter } from "./rows.js";
import { newMachine } from "../src/machines.js";
import { withContext } from "../src/ctx.js";
import { answerPage, undoPage, dropOldDecisions } from "../src/decisions.js";
import { DECISION_TOOLS } from "../src/mcp/decisions.js";

const MIN = 60000, HOUR = 60 * MIN, DAY = 24 * HOUR, ON = { DECISIONS_LEVEL_2: "1" };
const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
const get = id => env.DB.prepare("SELECT * FROM decisions WHERE id = ?").bind(id).first();
const FACTS = { changes: "The live Board", breaks: "Sign-in", touches: "Every visitor", undo: "Roll back" };
const CHOICE = { kind: "choice", level: 1, who: "Train 5", question: "Which goes first?", answers: [{ key: "train", label: "Train first" }, { key: "image", label: "Image first" }] };
const REPLY = { kind: "reply", level: 1, who: "helper", rank: "contributor", question: "Answer their review?", facts: { more: [{ label: "The facts behind it", value: "Fixed in rc.3" }] },
  reply: { to: "helper on #955", url: "https://github.com/tarikbc/ZyperOS/pull/955", text: "Thanks!\nIt is in rc.3.", exchange: [{ name: "helper", at: "2026-12-20T10:00:00Z", text: "Is <it> in?" }, { name: "Tarik", text: "I look.", me: true }] } };
const DEPLOY = { kind: "approve", level: 2, who: "The Board", question: "Take it live?", facts: FACTS, answers: [{ key: "yes", label: "Take it live" }, { key: "no", label: "Not yet" }] };

let c, me, tok, sid;
const mcp = (name, args = {}) => tool(tok, sid, name, args);
const data = async (name, args) => { const r = await mcp(name, args); expect(r.isError, JSON.stringify(r.content)).toBeFalsy(); return r.data; };
const refused = async (name, args) => { const r = await mcp(name, args); expect(r.isError, JSON.stringify(r)).toBe(true); return r.content[0].text; };
const post = (id, form, o = {}) => call(`/board/control-room/decisions/${id}`, { method: "POST", cookie: c, form, headers: { "x-zb-async": "1", ...(o.headers || {}) }, envOver: o.envOver });
const answer = async (id, form, o) => { const r = await post(id, form, o); expect(r.status).toBe(200); return (await r.json()).ok; };
const undo = async (id, cookie = c) => { const r = await call(`/board/control-room/decisions/${id}/undo`, { method: "POST", cookie, form: {}, headers: { "x-zb-async": "1" } }); return r.status === 200 ? (await r.json()).ok : r.status; };
const pageOf = async (q = "", o = {}) => (await call("/board/control-room" + q, { cookie: c, ...o })).text();
const laneOf = t => t.slice(t.indexOf('id="for-you"'), t.indexOf('class="crtop"'));
const rowOf = (t, id) => { const l = laneOf(t), i = l.indexOf(`id="fy-decision-${id}"`); if (i < 0) return ""; const j = l.indexOf('<details class="fy ', i), k = l.indexOf('id="fy-past"', i); return l.slice(i, Math.min(...[j, k].filter(x => x > 0), l.length)); };
beforeEach(async () => {
  await wipe();
  [c, me] = await signedIn("Tarik C", { github: "tarikbc", maint: true });
  tok = await toolToken(c); sid = (await session(tok)).id;
});

describe("what a session asks", () => {
  it("is kept whole, and read back by the tool that asked", async () => {
    const d = await data("ask", { ...REPLY, session: "local_1", since: "2026-12-20T10:00:00Z" });
    expect(d).toMatchObject({ state: "open", kind: "reply", level: 1, version: 1, question: "Answer their review?", url: `https://zyperos.com/board/control-room?row=decision-${d.id}` });
    const r = await get(d.id);
    expect(r).toMatchObject({ person_id: me, client: "Claude Code", session: "local_1", rank: 0, since: Date.parse("2026-12-20T10:00:00Z"), url: REPLY.reply.url });
    expect(JSON.parse(r.answers).map(a => a.key)).toEqual(["send", "ignore"]);
    expect((await data("decision", { id: d.id })).answer).toBeUndefined();
  });
  it("needs all four facts at level 2, and says which are missing", async () => {
    for (const k of Object.keys(FACTS)) expect(await refused("ask", { ...DEPLOY, facts: { ...FACTS, [k]: " " } })).toBe(`A decision of level 2 says all four facts. Missing: ${k}.`);
    expect(await refused("ask", { ...DEPLOY, facts: undefined })).toContain("Missing: changes, breaks, touches, undo.");
    expect((await data("ask", DEPLOY)).level).toBe(2);
  });
  it("is refused when it is wrong, and nothing is kept", async () => {
    for (const [x, why] of [[{ kind: "order" }, "kind is one of"], [{ level: 4 }, "level is 1, 2 or 3"], [{ level: "2" }, "level is"], [{ rank: "top" }, "rank is one of"], [{ who: "" }, "Give who."], [{ question: "x".repeat(201) }, "question is at most 200"],
      [{ since: "soon" }, "since is an ISO time"], [{ since: new Date(Date.now() + HOUR).toISOString() }, "not in the future"], [{ answers: [] }, "Give the answers"], [{ answers: [1, 2, 3, 4, 5].map(n => ({ key: "k" + n, label: "x" })) }, "at most 4"],
      [{ answers: [{ key: "a", label: "x" }, { key: "a", label: "y" }] }, "same key"], [{ answers: [{ key: "A b", label: "x" }] }, "The key of answer 1"], [{ url: "javascript:alert(1)" }, "https://"], [{ url: "http://x.y" }, "https://"], [{ facts: { why: "x" } }, 'facts has no "why"'],
      [{ kind: "session" }, "level 3"], [{ reply: REPLY.reply }, "Only a decision of the kind reply"], [{ session: "a b" }, "session is"], [{ question: "Send it\u202e?" }, "does not show (U+202E)"], [{ answers: [{ key: "a", label: "Yes\u200b" }] }, "U+200B"]])
      expect(await refused("ask", { ...CHOICE, ...x }), JSON.stringify(x)).toContain(why);
    for (const [x, why] of [[{ level: 2, facts: FACTS }, "A reply is level 1"], [{ reply: null }, "Give reply"], [{ reply: { ...REPLY.reply, text: " " } }, "Give reply.text"], [{ reply: { ...REPLY.reply, text: "a\u200bb" } }, "reply.text has a character"], [{ reply: { ...REPLY.reply, text: "x".repeat(10001) } }, "at most 10000"], [{ reply: { ...REPLY.reply, url: "data:x" } }, "https://"], [{ reply: { ...REPLY.reply, exchange: [{ name: "a" }] } }, "Message 1 has a name and a text"]])
      expect(await refused("ask", { ...REPLY, ...x }), JSON.stringify(x)).toContain(why);
    expect((await env.DB.prepare("SELECT (SELECT COUNT(*) FROM decisions) + (SELECT COUNT(*) FROM decision_steps) AS n").first()).n).toBe(0);
  });
  it("asked twice is one decision; an emoji made of parts is no hidden character", async () => {
    const a = await data("ask", { ...CHOICE, question: "Ship it 👩‍💻❤️?" }), b = await data("ask", { ...CHOICE, question: "Ship it 👩‍💻❤️?" });
    expect(b).toMatchObject({ id: a.id, already: true });
    expect((await data("ask", CHOICE)).id).not.toBe(a.id);
  });
  it("is at most 60 open ones", async () => {
    for (let i = 0; i < 60; i++) await run("INSERT INTO decisions (person_id, client, client_id, kind, level, rank, who, since, question, facts, answers, created_at, changed_at) VALUES (?, 'x', 'x', 'choice', 1, 2, 'w', 1, ?, '{}', '[]', 1, 1)", me, "q" + i);
    expect(await refused("ask", CHOICE)).toContain("60 decisions are open");
  });
});

describe("rule 1: only the person's own browser answers", () => {
  it("no tool answers, takes an answer back or changes one", async () => {
    const { id } = await data("ask", CHOICE);
    expect(DECISION_TOOLS.map(t => [t.name, t.scope, t.maint])).toEqual([["ask", "write", true], ["decision", "read", true], ["my_decisions", "read", true], ["decision_progress", "write", true], ["withdraw", "write", true], ["revise", "write", true]]);
    for (const args of [{ id, state: "answered" }, { id, state: "open" }, { id, state: "in work" }, { id, state: "done" }]) await refused("decision_progress", args);
    // Fields that no tool has change nothing
    await data("revise", { id, answer: "train", state: "answered", answer_version: 1, answered_at: 5 });
    expect(await get(id)).toMatchObject({ state: "open", answer: null, answered_at: null });
  });
  it("a grant that runs the page's own code is refused, though the grant is the maintainer's", async () => {
    const { id } = await data("ask", CHOICE), form = () => new Request(`https://zyperos.com/board/control-room/decisions/${id}`, { method: "POST", body: new URLSearchParams({ version: "1", answer: "train" }), headers: { Origin: "https://zyperos.com" } });
    expect((await withContext({ actAs: me, via: "x" }, () => answerPage(form(), env, id))).status).toBe(404);
    expect((await get(id)).state).toBe("open");
    await answer(id, { version: 1, answer: "train" });
    await withContext({ actAs: me, via: "x" }, () => undoPage(form(), env, id));
    expect((await get(id)).state).toBe("answered");
  });
  it("a token, a machine, another site, a visitor, another person and another maintainer cannot", async () => {
    const { id } = await data("ask", CHOICE), form = { version: 1, answer: "train" }, path = `/board/control-room/decisions/${id}`, { token } = await newMachine(env, me, "Mac");
    const [dev] = await signedIn("dev", { github: "dev" }), [ana] = await signedIn("ana", { github: "ana", maint: true });
    const tries = [[{ headers: { Authorization: "Bearer " + tok } }, 303], [{ headers: { Authorization: "Bearer " + token } }, 303], [{ cookie: c, headers: { Origin: "https://evil.example" } }, 403], [{ cookie: c, headers: { Origin: "" } }, 403], [{}, 303], [{ cookie: dev }, 404], [{ cookie: ana }, 404]];
    for (const [o, status] of tries) for (const p of [path, path + "/undo"]) {
      const r = await call(p, { method: "POST", form, ...o });
      expect([r.status, status === 303 ? r.headers.get("location") : null], JSON.stringify(o)).toEqual([status, status === 303 ? "/board/signin?return=%2Fboard%2Fcontrol-room" : null]);
    }
    expect(await get(id)).toMatchObject({ state: "open", answer: null });
    expect((await pageOf("", { cookie: ana }))).not.toContain("Which goes first?");
    // A maintainer who is one no more
    await run("UPDATE role_cache SET role = 'dev'");
    expect((await post(id, form)).status).toBe(404);
  });
  it("a tool reads and changes only what the same tool of the same person asked", async () => {
    const { id } = await data("ask", CHOICE), other = await toolToken(c, { name: "Another tool" }), os = (await session(other)).id;
    const [ana] = await signedIn("ana", { github: "ana", maint: true }), at = await toolToken(ana), as = (await session(at)).id;
    await answer(id, { version: 1, answer: "train" });
    for (const [t, s] of [[other, os], [at, as]]) {
      for (const [n, a] of [["decision", { id }], ["decision_progress", { id, state: "in work" }], ["withdraw", { id, why: "x" }], ["revise", { id, question: "y" }]]) expect((await tool(t, s, n, a)).content[0].text, n).toBe("No such decision of yours.");
      expect((await tool(t, s, "my_decisions")).data.decisions).toEqual([]);
    }
    expect((await get(id)).state).toBe("answered");
  });
  it("a tool with the same name and another sign-in is another tool; it can only withdraw", async () => {
    const { id } = await data("ask", CHOICE), same = await toolToken(c), s = (await session(same)).id, call2 = (n, a = {}) => tool(same, s, n, a);
    await answer(id, { version: 1, answer: "train" });
    for (const [n, a] of [["decision", { id }], ["decision_progress", { id, state: "in work" }], ["decision_progress", { id, state: "done" }], ["revise", { id, question: "y" }]]) expect((await call2(n, a)).content[0].text, n).toBe("No such decision of yours.");
    expect((await call2("my_decisions")).data.decisions).toEqual([]);
    expect((await call2("ask", CHOICE)).data.id).not.toBe(id);
    expect((await call2("withdraw", { id, why: "Its sign-in ended" })).data).toMatchObject({ state: "withdrawn" });
  });
  it("the tools are a maintainer's only", async () => {
    const [dev] = await signedIn("dev", { github: "dev" }), t = await toolToken(dev), s = (await session(t)).id;
    for (const x of DECISION_TOOLS) expect((await tool(t, s, x.name, { id: 1 })).error, x.name).toBeTruthy();
    expect(JSON.stringify(await (await rpc(t, "tools/list", {}, { session: s })).json())).not.toContain("decision_progress");
  });
});

describe("rule 2: an answer is for one exact thing", () => {
  it("a reply's answer is the text of the form, to the letter", async () => {
    const { id } = await data("ask", REPLY), said = "Thank you!\n\n  It is in rc.3, <b> & \"all\".\nÀ bientôt 👩‍💻";
    expect(await answer(id, { version: 1, answer: "send", text: said.replace(/\n/g, "\r\n") })).toBe("answered");
    expect((await data("decision", { id })).answer).toMatchObject({ key: "send", label: "Send it", text: said, edited: true, version: 1 });
    expect((await data("decision_progress", { id, state: "in work" })).answer.text).toBe(said);
  });
  it("untouched, it is the text that was asked", async () => {
    const { id } = await data("ask", REPLY), shown = rowOf(await pageOf(), id).match(/<textarea[^>]*>\n([^<]*)<\/textarea>/)[1];
    expect(shown).toBe(REPLY.reply.text);
    await answer(id, { version: 1, answer: "send", text: shown.replace(/\n/g, "\r\n") });
    expect((await data("decision", { id })).answer).toMatchObject({ text: REPLY.reply.text, edited: false });
  });
  it("a form of an older version is refused", async () => {
    const { id } = await data("ask", REPLY);
    expect(await data("revise", { id, reply: { text: "Another text" } })).toMatchObject({ version: 2, state: "open" });
    expect(await answer(id, { version: 1, answer: "send", text: REPLY.reply.text })).toBe("not-same");
    expect((await get(id)).state).toBe("open");
    // What was not given stays
    expect(JSON.parse((await get(id)).reply)).toMatchObject({ to: "helper on #955", text: "Another text", exchange: [{ name: "helper" }, { me: true }] });
  });
  it("a change of the question, the facts, the answers or the draft voids the answer, and the row says so", async () => {
    for (const [first, change] of [[CHOICE, { question: "Which one first?" }], [DEPLOY, { facts: { ...FACTS, breaks: "Every page" } }], [CHOICE, { answers: [{ key: "train", label: "Image first" }] }], [REPLY, { reply: { text: "New words" } }], [CHOICE, { level: 3 }]]) {
      const { id } = await data("ask", first), key = first === REPLY ? "send" : first === DEPLOY ? "yes" : "train";
      expect(await answer(id, { version: 1, answer: key, text: "My words", held: "1" }, { envOver: ON })).toBe("answered");
      const d = await data("revise", { id, ...change });
      expect(d).toMatchObject({ state: "open", version: 2, voided: "It was answered before it changed. That answer does not count." });
      expect(d.answer).toBeUndefined();
      expect(await refused("decision_progress", { id, state: "in work" })).toBe("It has no answer that counts. Do not act.");
      expect(rowOf(await pageOf("", { envOver: ON }), id)).toContain('<span class="tg line">Changed since your answer</span>');
      await data("withdraw", { id, why: "Next" });
    }
  });
  it("its place in the lane is no part of it: the answer stays", async () => {
    const { id } = await data("ask", CHOICE);
    await answer(id, { version: 1, answer: "train" });
    expect(await data("revise", { id, rank: "line", since: "2026-12-01T00:00:00Z" })).toMatchObject({ state: "answered", version: 1, answer: { key: "train" } });
    expect((await get(id)).rank).toBe(1);
  });
  it("an answer that it does not offer, no words, or too many are refused", async () => {
    const { id } = await data("ask", REPLY);
    expect(await answer(id, { version: 1, answer: "yes", text: "x" })).toBe("not-here");
    expect(await answer(id, { version: 1, answer: "send", text: " \r\n" })).toBe("not-empty");
    expect(await answer(id, { version: 1, answer: "send", text: "x".repeat(10001) })).toBe("not-long");
    expect(await answer(id, { version: 1, answer: "ignore", text: "" })).toBe("answered");
  });
});

describe("rule 3: an answer is used once, and ages", () => {
  it("two answers at once are one", async () => {
    const { id } = await data("ask", CHOICE), r = await Promise.all(["train", "image"].map(k => answer(id, { version: 1, answer: k })));
    expect(r.filter(x => x === "answered")).toHaveLength(1);
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM decision_steps WHERE step = 'answer'").first()).n).toBe(1);
  });
  it("Undo works until the session took it, and never after", async () => {
    const { id } = await data("ask", REPLY);
    await answer(id, { version: 1, answer: "send", text: "My own words" });
    expect(await undo(id)).toBe("undone");
    expect(await data("decision", { id })).toMatchObject({ state: "open" });
    expect(await refused("decision_progress", { id, state: "in work" })).toContain("Do not act");
    // The words are there as they were sent
    expect(rowOf(await pageOf(), id)).toContain(">\nMy own words</textarea>");
    await answer(id, { version: 1, answer: "send", text: "My own words." });
    expect((await data("decision_progress", { id, state: "in work" })).answer.text).toBe("My own words.");
    expect(await undo(id)).toBe("not-undone");
    expect(await answer(id, { version: 1, answer: "ignore", text: "x" })).toBe("not-open");
    expect(await refused("revise", { id, question: "Other?" })).toContain("in work");
    expect(await refused("withdraw", { id, why: "x" })).toContain("in work");
    expect(await data("decision_progress", { id, state: "done", note: "Sent at 10:32" })).toMatchObject({ state: "done", note: "Sent at 10:32" });
    for (const state of ["in work", "done"]) expect(await refused("decision_progress", { id, state })).toBe("It is done already.");
    expect(await undo(id)).toBe("not-undone");
  });
  it("is given to one caller: of two that take it at once, and of any later one, the others get none", async () => {
    const { id } = await data("ask", REPLY);
    await answer(id, { version: 1, answer: "send", text: "Once" });
    const two = await Promise.all([1, 2].map(() => data("decision_progress", { id, state: "in work" })));
    expect(two.filter(r => r.answer)).toHaveLength(1);
    expect(two.find(r => !r.answer)).toMatchObject({ state: "in work", already: true, next: expect.stringContaining("It is taken") });
    expect(await data("decision_progress", { id, state: "in work", note: "Half way" })).toEqual(expect.not.objectContaining({ answer: expect.anything() }));
    expect((await get(id)).note).toBe("Half way");
    // Read, it says that it is taken
    expect(await data("decision", { id })).toMatchObject({ state: "in work", next: expect.stringContaining("It is taken") });
  });
  it("one that nobody took in a day expires; asked again, it waits again", async () => {
    const { id } = await data("ask", CHOICE);
    await answer(id, { version: 1, answer: "train" });
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - DAY - MIN, id);
    const d = await data("decision", { id });
    expect([d.state, d.answer]).toEqual(["expired", undefined]);
    for (const state of ["in work", "done"]) expect(await refused("decision_progress", { id, state })).toContain("does not count any more");
    expect(rowOf(await pageOf(), id)).toContain('<span class="res is-expired">Expired</span>');
    expect(await data("revise", { id })).toMatchObject({ state: "open", version: 2 });
  });
  it("an answer with nothing to do after it is done at once", async () => {
    const { id } = await data("ask", CHOICE);
    await answer(id, { version: 1, answer: "image" });
    expect(await data("decision_progress", { id, state: "done" })).toMatchObject({ state: "done", answer: { key: "image" } });
  });
  it("each step is kept, with what it went through", async () => {
    const { id } = await data("ask", CHOICE);
    await answer(id, { version: 1, answer: "train" }); await undo(id); await data("revise", { id, question: "Which first?" });
    await answer(id, { version: 2, answer: "image" }); await data("decision_progress", { id, state: "in work" }); await data("decision_progress", { id, state: "done", note: "Did it" });
    expect((await env.DB.prepare("SELECT step, via, version, answer FROM decision_steps WHERE decision_id = ? ORDER BY id").bind(id).all()).results.map(s => Object.values(s))).toEqual([["ask", "Claude Code", 1, null], ["answer", "browser", 1, "train"], ["undo", "browser", 1, null], ["revise", "Claude Code", 2, null], ["answer", "browser", 2, "image"], ["work", "Claude Code", 2, "image"], ["done", "Claude Code", 2, "image"]]);
  });
});

describe("level 2 and level 3", () => {
  it("while it is not turned on, a level 2 row shows its facts and is answered in its session", async () => {
    const { id, answered_in } = await data("ask", DEPLOY), r = rowOf(await pageOf(), id);
    expect(answered_in).toBe("session");
    for (const [a, b] of [["What changes", "The live Board"], ["What can break", "Sign-in"], ["Who it touches", "Every visitor"], ["How to undo it", "Roll back"], ["Answers it offers", "Take it live · Not yet"]]) expect(r).toContain(`<dt>${a}</dt><dd>${b}</dd>`);
    expect(r).toContain("It changes production, or it cannot be undone. Answer it in its session: Claude Code.");
    expect(r).not.toMatch(/<form|<button/);
    expect(await answer(id, { version: 1, answer: "yes", held: "1" })).toBe("not-here");
  });
  it("turned on, it takes the held button, and a press alone is refused", async () => {
    const { id } = await data("ask", DEPLOY), r = rowOf(await pageOf("", { envOver: ON }), id);
    expect(r.match(/<button[^>]*>/g)).toEqual(['<button type="button" class="btn pri" data-gate="yes">', '<button type="button" class="btn" data-gate="no">', '<button type="button" class="btn pri hold" data-hold>', '<button type="button" class="btn quiet" data-back>']);
    expect(r).toContain("<dt>How to undo it</dt><dd>Roll back</dd>");
    expect(await answer(id, { version: 1, answer: "yes" }, { envOver: ON })).toBe("not-held");
    expect(await answer(id, { version: 1, answer: "yes", held: "1" }, { envOver: ON })).toBe("answered");
  });
  it("level 3 is never answered here", async () => {
    const { id } = await data("ask", { ...CHOICE, kind: "session", level: 3 });
    expect(await answer(id, { version: 1, answer: "train", held: "1" }, { envOver: ON })).toBe("not-here");
    expect(await data("withdraw", { id, why: "Answered here" })).toMatchObject({ state: "withdrawn", note: "Answered here" });
  });
});

describe("the row", () => {
  it("of a reply has the exchange folded, what does not show as its code, and its text once", async () => {
    const { id } = await data("ask", { ...REPLY, reply: { ...REPLY.reply, exchange: [{ name: "he\u202elper", text: "Hi\u200b <there>" }] } }), r = rowOf(await pageOf(), id);
    expect(r).toContain('<span class="who">helper<small>');
    expect(r).toContain('<span class="q">Answer their review?<small>To helper on #955</small></span>');
    expect(r).toContain('<span class="tg contributor">Contributor</span><span class="tg">Reply</span><span class="by">from Claude Code</span>');
    expect(r).toContain('<summary>The exchange, 1 message</summary><ol class="exch"><li><b>heU+202Elper</b><p>HiU+200B &lt;there&gt;</p></li></ol>');
    expect(r).toContain('<button class="btn pri" name="answer" value="send">Send it</button><button class="btn" name="answer" value="ignore">Do not send</button><a class="fyl" href="https://github.com/tarikbc/ZyperOS/pull/955">Open on GitHub</a>');
    expect(r.split("It is in rc.3.")).toHaveLength(2);
  });
  it("stays in its place, quiet, with how far it is; the count is of those that wait", async () => {
    const { id } = await data("ask", { ...CHOICE, since: "2026-12-01T00:00:00Z" });
    await data("ask", { ...CHOICE, question: "Another?" });
    const order = async () => (await pageOf()).match(/id="fy-decision-\d+"/g), before = await order();
    const now = async () => { const t = await pageOf(), r = rowOf(t, id); expect(await order()).toEqual(before); expect(t).toContain('<span class="cnt some">1</span>'); return [r.match(/<b class="said">(.*?)<\/b><span class="res is-\w+">(.*?)<\/span>/).slice(1), /class="undo"/.test(r)]; };
    await answer(id, { version: 1, answer: "train" });
    expect(await now()).toEqual([["Train first", "Sent to its session"], true]);
    await data("decision_progress", { id, state: "in work", note: "Moves it up" });
    expect(await now()).toEqual([["Train first", "In work"], false]);
    expect(rowOf(await pageOf(), id)).toContain("<dt>Note</dt><dd>Moves it up</dd>");
    await data("decision_progress", { id, state: "done" });
    expect(await now()).toEqual([["Train first", "Done"], false]);
    // An hour after, one line under the rows; the day after, gone
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - 2 * HOUR, id);
    expect(rowOf(await pageOf(), id)).toBe("");
    expect(laneOf(await pageOf())).toContain("<summary>Closed in the last day, 1</summary>");
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - DAY - MIN, id);
    expect(laneOf(await pageOf())).not.toContain("Closed in the last day");
  });
  it("one withdrawn before an answer leaves the rows at once, with why", async () => {
    const { id } = await data("ask", CHOICE);
    await data("withdraw", { id, why: "The train <passed>" });
    const t = laneOf(await pageOf());
    expect(rowOf(await pageOf(), id)).toBe("");
    expect(t).toContain("Train 5: Which goes first? <b>Withdrawn</b> · The train &lt;passed&gt;");
    expect(t).toContain('For you <span class="cnt">0</span>');
  });
  it("takes the place of its session's own row, has its name, and the higher place of the two", async () => {
    const { token } = await newMachine(env, me, "Mac"), t = Date.now();
    const report = async o => expect((await call("/board/machine", { method: "POST", headers: { Authorization: "Bearer " + token }, body: JSON.stringify({ lanes: [], sessions: [{ session: "s1", host: "local_1", title: "Mend the lamp", state: "waits", why: "answer", since: new Date(t - MIN).toISOString(), seen: new Date(t).toISOString(), started: new Date(t - HOUR).toISOString(), ...o }] }) })).status).toBe(200);
    await report({});
    expect(laneOf(await pageOf())).toContain('id="fy-session-s1"');
    const { id } = await data("ask", { ...CHOICE, session: "local_1" });
    let l = laneOf(await pageOf());
    expect(l).not.toContain('id="fy-session-s1"');
    expect(rowOf(await pageOf(), id)).toContain('<span class="by">from Mend the lamp</span>');
    // It waits for something else: that is a row of its own
    await report({ why: "permission" });
    expect(laneOf(await pageOf())).toContain('id="fy-session-s1"');
    await report({});
    await answer(id, { version: 1, answer: "train" });
    expect(laneOf(await pageOf())).not.toContain('id="fy-session-s1"');
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", t - 2 * MIN, id);
    expect(laneOf(await pageOf())).toContain('id="fy-session-s1"');
  });
  it("control_room lists it while it waits, and only then", async () => {
    const { id } = await data("ask", { ...DEPLOY, session: "local_1" }), rows = async () => (await data("control_room")).for_you.filter(r => r.kind === "decision");
    expect(await rows()).toMatchObject([{ id: `decision-${id}`, decision: id, version: 1, asks: "approve", level: 2, answered_in: "session", answers: ["Take it live", "Not yet"], session: "local_1", question: "Take it live?", rank: "rest" }]);
    await data("withdraw", { id, why: "x" });
    expect(await rows()).toEqual([]);
  });
  it("an open page hears of each step within its next ask", async () => {
    const stamp = async () => (await call("/board/control-room/stamp", { cookie: c })).text();
    let last = await stamp();
    const moves = async f => { await f(); const s = await stamp(); expect(s).not.toBe(last); last = s; };
    let id;
    await moves(async () => { id = (await data("ask", CHOICE)).id; });
    await moves(() => data("revise", { id, question: "Which first?" }));
    await moves(() => answer(id, { version: 2, answer: "train" }));
    await moves(() => undo(id));
    await moves(() => answer(id, { version: 2, answer: "train" }));
    await moves(() => data("decision_progress", { id, state: "in work" }));
    await moves(() => data("decision_progress", { id, state: "done" }));
  });
});

describe("how it reaches the session, and what it costs", () => {
  it("a machine's report is told which answers wait, of its own person, and never the words", async () => {
    const { token } = await newMachine(env, me, "Mac"), { id } = await data("ask", { ...REPLY, session: "local_1" });
    const report = async () => (await call("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token } })).json();
    expect((await report()).decisions).toEqual([]);
    await answer(id, { version: 1, answer: "send", text: "Secret words" });
    const r = await report();
    expect(r.decisions).toEqual([{ id, session: "local_1", client: "Claude Code", answered: expect.stringMatching(/^20/) }]);
    expect(JSON.stringify(r)).not.toContain("Secret words");
    await data("decision_progress", { id, state: "in work" });
    expect((await report()).decisions).toEqual([]);
  });
  it("my_decisions gives those that are not done, of one session when asked", async () => {
    const a = await data("ask", { ...CHOICE, session: "local_1" }), b = await data("ask", { ...CHOICE, session: "local_2" });
    await answer(a.id, { version: 1, answer: "train" });
    expect((await data("my_decisions")).decisions.map(d => [d.id, d.state, d.session])).toEqual([[a.id, "answered", "local_1"], [b.id, "open", "local_2"]]);
    expect((await data("my_decisions", { session: "local_1" })).decisions).toMatchObject([{ id: a.id, answer: { key: "train" }, next: expect.stringContaining("decision_progress") }]);
    await data("decision_progress", { id: a.id, state: "done" });
    expect((await data("my_decisions")).decisions.map(d => d.id)).toEqual([b.id]);
  });
  it("each call reads a few rows, with a year of closed ones there", async () => {
    const list = [], t = Date.now();
    for (let i = 0; i < 2000; i++) list.push(env.DB.prepare("INSERT INTO decisions (person_id, client, client_id, kind, level, rank, who, since, question, facts, answers, state, answer, created_at, changed_at, closed_at) VALUES (?, 'Claude Code', 'x', 'choice', 1, 2, 'w', 1, 'q', '{}', '[]', 'done', 'a', 1, 1, ?)").bind(me, t - DAY - i * HOUR));
    for (let i = 0; i < 5; i++) list.push(env.DB.prepare("INSERT INTO decisions (person_id, client, client_id, kind, level, rank, who, since, question, facts, answers, created_at, changed_at) VALUES (?, 'Claude Code', 'x', 'choice', 1, 2, 'w', 1, ?, '{}', '[]', 1, 1)").bind(me, "q" + i));
    await env.DB.batch(list);
    const m = meter(), envOver = { DB: m.DB };
    const { id } = await data("ask", CHOICE);
    const costs = async (name, budget, f) => { m.reset(); await f(); const mine = m.top(99).split("\n").filter(l => /decision/.test(l)).reduce((a, l) => a + parseInt(l, 10), 0); expect(mine, `${name}\n${m.top()}`).toBeLessThanOrEqual(budget); expect(mine, name).toBeGreaterThan(0); };
    const t1 = (name, args) => async () => { const r = await (await rpc(tok, "tools/call", { name, arguments: args }, { session: sid, envOver })).json(); expect(r.result.isError, JSON.stringify(r)).toBeFalsy(); };
    await costs("ask", 18, t1("ask", { ...CHOICE, question: "Next?" }));
    await costs("decision", 1, t1("decision", { id }));
    await costs("my_decisions", 8, t1("my_decisions", {}));
    await costs("an answer", 10, () => answer(id, { version: 1, answer: "train" }, { envOver }));
    await costs("in work", 10, t1("decision_progress", { id, state: "in work" }));
    await costs("done", 10, t1("decision_progress", { id, state: "done" }));
    await costs("the page", 10, () => call("/board/control-room", { cookie: c, envOver }));
  });
  it("the daily run closes what nobody took and drops what is old, with its steps", async () => {
    const a = await data("ask", CHOICE), b = await data("ask", { ...CHOICE, question: "Old?" });
    await answer(a.id, { version: 1, answer: "train" });
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - 3 * DAY, a.id);
    await data("withdraw", { id: b.id, why: "x" });
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - 91 * DAY, b.id);
    const w = await data("ask", { ...CHOICE, question: "Left?" });
    await answer(w.id, { version: 1, answer: "train" }); await data("decision_progress", { id: w.id, state: "in work" });
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - 6 * DAY, w.id);
    await dropOldDecisions(env.DB);
    expect((await get(w.id)).closed_at).toBeNull();
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - 8 * DAY, w.id);
    await dropOldDecisions(env.DB);
    expect((await get(w.id)).closed_at).toBeTruthy();
    expect((await get(a.id)).closed_at).toBeTruthy();
    expect((await data("decision", { id: a.id })).state).toBe("expired");
    expect(await get(b.id)).toBeNull();
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM decision_steps WHERE decision_id = ?").bind(b.id).first()).n).toBe(0);
  });
  it("goes with the account", async () => {
    await data("ask", REPLY);
    await call("/board/me/delete", { method: "POST", cookie: c, form: { confirm: "delete" } });
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM decisions").first()).n).toBe(0);
  });
});
