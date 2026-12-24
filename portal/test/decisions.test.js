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
const CHOICE = { kind: "choice", level: 1, who: "Train 5", question: "Which goes first?", answers: [{ key: "train", label: "Train first" }, { key: "image", label: "Image first" }], why: "It waited longer" };
const REPLY = { kind: "reply", level: 1, who: "helper", rank: "contributor", question: "Answer their review?", why: "They <asked> twice", facts: { more: [{ label: "The facts behind it", value: "Fixed in rc.3" }] },
  reply: { to: "helper on #955", url: "https://github.com/tarikbc/ZyperOS/pull/955", text: "Thanks!\nIt is in rc.3.", exchange: [{ name: "helper", at: "2026-12-20T10:00:00Z", text: "Is <it> in?" }, { name: "Tarik", text: "I look.", me: true }] } };
const DEPLOY = { kind: "approve", level: 2, who: "The Board", question: "Take it live?", facts: FACTS, answers: [{ key: "yes", label: "Take it live" }, { key: "no", label: "Not yet" }], why: "The tests passed" };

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
      [{ since: "soon" }, "since is an ISO time"], [{ since: new Date(Date.now() + HOUR).toISOString() }, "not in the future"], [{ answers: [] }, "Give at least two answers"], [{ answers: [{ key: "a", label: "x" }] }, "Give at least two answers"], [{ why: undefined }, "Give why: one line"], [{ why: " " }, "Give why"], [{ why: "x".repeat(201) }, "why is at most 200"], [{ why: "a\u200bb" }, "why has a character"], [{ answers: [1, 2, 3, 4, 5].map(n => ({ key: "k" + n, label: "x" })) }, "at most 4"],
      [{ answers: [{ key: "a", label: "x" }, { key: "a", label: "y" }] }, "same key"], [{ answers: [{ key: "A b", label: "x" }, { key: "b", label: "y" }] }, "The key of answer 1"], [{ url: "javascript:alert(1)" }, "https://"], [{ url: "http://x.y" }, "https://"], [{ facts: { why: "x" } }, 'facts has no "why"'],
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
    for (const [first, change] of [[CHOICE, { question: "Which one first?" }], [DEPLOY, { facts: { ...FACTS, breaks: "Every page" } }], [CHOICE, { answers: [{ key: "train", label: "Image first" }, { key: "image", label: "Train first" }] }], [CHOICE, { why: "It is shorter" }], [REPLY, { reply: { text: "New words" } }], [CHOICE, { level: 3 }]]) {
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
    // Nothing in it sends an answer with no script: the first button is off, so Enter does nothing
    expect(r.match(/<button[^>]*>/g)).toEqual(['<button disabled hidden>', '<button type="button" class="btn pri hold" data-hold>', '<button class="btn quiet" name="only" value="thoughts">']);
    // What it changes is right above the button, and there only
    expect(r).toMatch(/<div class="gate"><dl class="facts">(?:<div><dt>[^<]+<\/dt><dd>[^<]+<\/dd><\/div>){4}<\/dl><p>Hold the button for[^<]+<\/p><button type="button" class="btn pri hold" data-hold><i><\/i><span>Hold: Take it live<\/span><\/button><\/div>/);
    expect(r.split("<dt>How to undo it</dt><dd>Roll back</dd>")).toHaveLength(2);
    expect(await answer(id, { version: 1, answer: "yes" }, { envOver: ON })).toBe("not-held");
    expect(await answer(id, { version: 1, answer: "yes", held: "1" }, { envOver: ON })).toBe("answered");
  });
  it("level 3 is never answered here", async () => {
    const { id } = await data("ask", { ...CHOICE, kind: "session", level: 3 });
    expect(await answer(id, { version: 1, answer: "train", held: "1" }, { envOver: ON })).toBe("not-here");
    expect(await data("withdraw", { id, why: "Answered here" })).toMatchObject({ state: "withdrawn", note: "Answered here" });
  });
});

describe("a reply of several messages", () => {
  const { text: _, ...TO } = REPLY.reply, SAYS = ["Thanks!", "It is in rc.3.\n\nTell me if it holds.", "See you <there>"], MANY = { ...REPLY, reply: { ...TO, messages: SAYS } };
  // A form with a field more than once
  const send = async (id, pairs, o = {}) => { const r = await call(`/board/control-room/decisions/${id}`, { method: "POST", cookie: c, body: new URLSearchParams(pairs), headers: { "x-zb-async": "1", "content-type": "application/x-www-form-urlencoded" }, ...o }); expect(r.status).toBe(200); return (await r.json()).ok; };
  const say = (id, list, { version = 1, answer: key = "send" } = {}) => send(id, [["version", version], ["answer", key], ...list.map(m => ["message", m])]);
  const boxes = r => [...r.matchAll(/<div class="msg">(?:<div class="msgh"><label for="([\w-]+)">([^<]*)<\/label><\/div>)?<textarea id="([\w-]+)"(?: aria-labelledby="[\w-]+")? name="message"[^>]*>\n([^<]*)<\/textarea><\/div>/g)].map(m => (m[1] ? [m[2], m[4], m[1] === m[3]] : ["alone", m[4]]));
  const blocks = r => [...r.matchAll(/<blockquote class="exact" aria-label="([^"]*)">([^<]*)<\/blockquote>/g)].map(m => [m[1], m[2]]);
  it("is asked with a list in place of the text, and refused with both, with none, or past a limit", async () => {
    const { id } = await data("ask", MANY);
    expect(JSON.parse((await get(id)).reply)).toMatchObject({ messages: SAYS });
    expect(JSON.parse((await get(id)).reply)).not.toHaveProperty("text");
    for (const [x, why] of [[{ text: "a" }, "Give reply.text or reply.messages, not both"], [{ messages: undefined }, "Give reply.text."], [{ messages: [] }, "reply.messages is a list of 1 to 10 texts."], [{ messages: "a" }, "a list of 1 to 10"], [{ messages: Array(11).fill("a") }, "a list of 1 to 10"],
      [{ messages: ["a", " "] }, "Give reply.messages 2."], [{ messages: [1] }, "reply.messages 1 is a text."], [{ messages: ["a\u200bb"] }, "reply.messages 1 has a character"], [{ messages: ["x".repeat(6000), "y".repeat(4001)] }, "at most 10000 characters together"]])
      expect(await refused("ask", { ...MANY, question: "Another?", reply: { ...MANY.reply, ...x } }), JSON.stringify(x).slice(0, 60)).toContain(why);
    expect((await data("ask", { ...MANY, question: "Ten?", reply: { ...TO, messages: Array(10).fill("x".repeat(1000)) } })).state).toBe("open");
    expect(await data("ask", MANY)).toMatchObject({ id, already: true });
  });
  it("a change of one message is a new version; revise turns a text into messages and back, never both", async () => {
    const { id } = await data("ask", MANY), kept = async () => { const { exchange, to, ...r } = JSON.parse((await get(id)).reply); expect([to, exchange.length]).toEqual(["helper on #955", 2]); return r; };
    await say(id, SAYS);
    expect(await data("revise", { id, reply: { messages: [SAYS[1], SAYS[0], SAYS[2]] } })).toMatchObject({ version: 2, state: "open" });
    expect(await data("revise", { id, rank: "rest" })).toMatchObject({ version: 2 });
    await data("revise", { id, reply: { to: "helper on #955" } });
    expect(await kept()).toEqual({ messages: [SAYS[1], SAYS[0], SAYS[2]] });
    expect(await data("revise", { id, reply: { text: "One" } })).toMatchObject({ version: 3 });
    expect(await kept()).toEqual({ text: "One" });
    expect(await data("revise", { id, reply: { messages: ["One"] } })).toMatchObject({ version: 4 });
    expect(await kept()).toEqual({ messages: ["One"] });
    expect(await refused("revise", { id, reply: { text: "a", messages: ["b"] } })).toContain("not both");
  });
  it("is a box for each on the row, with its name, and no other text box for the reply", async () => {
    const { id } = await data("ask", MANY), r = rowOf(await pageOf(), id);
    expect(boxes(r)).toEqual([["Message 1 of 3", "Thanks!", true], ["Message 2 of 3", SAYS[1], true], ["Message 3 of 3", "See you &lt;there&gt;", true]]);
    expect(r).toContain(`<div class="msgs" id="say-${id}-1" role="group" aria-labelledby="say-${id}-1-l" data-max="10" data-long="10000"><p class="lbl" id="say-${id}-1-l">Your reply, as it will be sent</p>`);
    expect(r).not.toContain('name="text"');
    // The buttons are the script's: without it there is nothing that does nothing
    expect(r).not.toContain("data-msg");
  });
  it("of one message says no place, and the box has the group's name", async () => {
    const { id } = await data("ask", { ...MANY, reply: { ...TO, messages: ["Just one"] } }), r = rowOf(await pageOf(), id);
    expect(boxes(r)).toEqual([["alone", "Just one"]]);
    expect(r).not.toContain("Message 1");
    expect(r).toContain(`<p class="lbl" id="say-${id}-1-l">Your reply, as it will be sent</p><div class="msg"><textarea id="say-${id}-1-1" aria-labelledby="say-${id}-1-l" name="message"`);
    await say(id, ["Just one", "And one added at the end"]);
    expect((await data("decision", { id })).answer).toMatchObject({ messages: ["Just one", "And one added at the end"], count: 2, edited: true });
  });
  it("is answered with the list as it stands: the order, the lines inside, less the empty ones; and read as one text too", async () => {
    const { id } = await data("ask", MANY), sent = ["See you", "  First.\r\n\r\nSecond. ", " \r\n ", "New one"], list = ["See you", "First.\n\nSecond.", "New one"];
    expect(await say(id, sent)).toBe("answered");
    const want = { key: "send", messages: list, count: 3, text: "See you\n\nFirst.\n\nSecond.\n\nNew one", edited: true, version: 1 };
    expect(await get(id)).toMatchObject({ answer_messages: JSON.stringify(list), answer_text: want.text });
    expect((await data("decision", { id })).answer).toMatchObject(want);
    expect((await data("my_decisions")).decisions[0].answer).toMatchObject(want);
    const r = rowOf(await pageOf(), id);
    expect(blocks(r)).toEqual(list.map((m, i) => [`Message ${i + 1} of 3`, m]));
    // Undo has them again
    await undo(id);
    expect(boxes(rowOf(await pageOf(), id)).map(b => b[1])).toEqual(list);
    await say(id, list);
    expect((await data("decision_progress", { id, state: "in work" })).answer).toMatchObject(want);
  });
  it("untouched it is not edited", async () => {
    const { id } = await data("ask", MANY);
    await say(id, SAYS.map(m => m.replace(/\n/g, "\r\n")));
    expect((await data("decision", { id })).answer).toMatchObject({ messages: SAYS, count: 3, edited: false });
  });
  it("all empty cannot be sent, but can be left unsent; and Undo then shows what was asked", async () => {
    const { id } = await data("ask", MANY);
    expect(await say(id, ["", " "])).toBe("not-empty");
    expect((await get(id)).state).toBe("open");
    expect(await say(id, ["", " "], { answer: "ignore" })).toBe("answered");
    expect((await data("decision", { id })).answer).toMatchObject({ key: "ignore", messages: [], count: 0 });
    await undo(id);
    expect(boxes(rowOf(await pageOf(), id))).toHaveLength(3);
  });
  it("more than 10, or too long together, are refused", async () => {
    const { id } = await data("ask", MANY);
    expect(await say(id, Array(11).fill("a"))).toBe("not-many");
    expect(await say(id, ["x".repeat(6000), "y".repeat(4001)])).toBe("not-long");
    expect(await say(id, [...Array(10).fill("a"), ""])).toBe("answered");
    expect(await (await call("/board/board.js")).text()).toContain('"not-many": T("At most 10 messages.")');
  });
  it("a post with no box at all is not of what is asked, whatever it answers", async () => {
    const { id } = await data("ask", MANY);
    for (const key of ["send", "ignore"]) expect(await send(id, [["version", 1], ["answer", key], ["text", "Hand made"]])).toBe("not-same");
    expect(await get(id)).toMatchObject({ state: "open", answer_text: null, answer_messages: null });
  });
  it("changed since the answer, the row has the old messages, each as its own", async () => {
    const { id } = await data("ask", MANY);
    await say(id, ["Old one", "Old two"]);
    await data("revise", { id, reply: { messages: ["New"] } });
    const r = rowOf(await pageOf(), id);
    expect(blocks(r)).toEqual([["Message 1 of 2", "Old one"], ["Message 2 of 2", "Old two"]]);
    expect(boxes(r)).toEqual([["alone", "New"]]);
  });
  it("thoughts alone send none, and no tool can write them", async () => {
    const { id } = await data("ask", { ...MANY, answer_messages: ["x"] });
    await data("revise", { id, answer_messages: ["x"] });
    expect(await send(id, [["version", 1], ["only", "thoughts"], ["thoughts", "Shorter"], ["message", "a"]])).toBe("answered");
    expect(await get(id)).toMatchObject({ answer: null, answer_text: null, answer_messages: null });
    for (const t of DECISION_TOOLS) expect(Object.keys(t.input.properties), t.name).not.toContain("answer_messages");
  });
  it("a reply of one text is as before, with the fields a page from before posts", async () => {
    const { id } = await data("ask", REPLY), r = rowOf(await pageOf(), id);
    expect(r).toContain(`<label for="say-${id}-1">Your reply, as it will be sent</label><textarea id="say-${id}-1" name="text" rows="4" maxlength="10000">\n${REPLY.reply.text}</textarea>`);
    expect(r).not.toContain('class="msg');
    expect(await send(id, [["version", 1], ["answer", "send"], ["text", "My\r\n\r\nedit"], ["thoughts", ""]])).toBe("answered");
    const { answer: a } = await data("decision_progress", { id, state: "in work" });
    expect(a).toEqual({ key: "send", label: "Send it", text: "My\n\nedit", edited: true, version: 1, at: expect.any(String) });
    expect((await get(id)).answer_messages).toBeNull();
    expect(rowOf(await pageOf(), id)).toContain('<blockquote class="exact">My\n\nedit</blockquote>');
  });
});

describe("the row", () => {
  it("of a reply has the exchange folded, what does not show as its code, and its text once", async () => {
    const { id } = await data("ask", { ...REPLY, reply: { ...REPLY.reply, exchange: [{ name: "he\u202elper", text: "Hi\u200b <there>" }] } }), r = rowOf(await pageOf(), id);
    expect(r).toContain('<span class="who">helper<small>');
    expect(r).toContain('<span class="q">Answer their review?<small>To helper on #955</small></span>');
    expect(r).toContain('<span class="tg contributor">Contributor</span><span class="tg">Reply</span><span class="by">from Claude Code</span>');
    expect(r).toContain('<summary>The exchange, 1 message</summary><ol class="exch"><li><b>heU+202Elper</b><p>HiU+200B &lt;there&gt;</p></li></ol>');
    expect(r).toContain('<button class="btn pri">Confirm</button><button class="btn quiet" name="only" value="thoughts">Send only my thoughts</button><a class="fyl" href="https://github.com/tarikbc/ZyperOS/pull/955" target="_blank" rel="noopener">Open on GitHub<span class="sr"> Opens in a new tab</span></a>');
    expect(r.match(/name="(answer|text|thoughts|only)"/g)).toEqual(['name="answer"', 'name="answer"', 'name="text"', 'name="thoughts"', 'name="only"']);
    expect(r.split("It is in rc.3.")).toHaveLength(2);
  });
  it("once answered is in the fold Answered, quiet, with how far it is; the count is of those that wait", async () => {
    const { id } = await data("ask", { ...CHOICE, since: "2026-12-01T00:00:00Z" });
    await data("ask", { ...CHOICE, question: "Another?" });
    const other = id + 1;
    expect(await pageOf()).not.toContain("fy-answered");
    const now = async () => { const t = await pageOf(), l = laneOf(t), r = rowOf(t, id), at = l.indexOf('<details class="fold aside" id="fy-answered"><summary>Answered, 1</summary>');
      expect(l.indexOf(`id="fy-decision-${other}"`)).toBeLessThan(at); expect(l.indexOf(`id="fy-decision-${id}"`)).toBeGreaterThan(at); expect(t).toContain('<span class="cnt some">1</span>'); return [r.match(/<b class="said">(.*?)<\/b><span class="res is-\w+">(.*?)<\/span>/).slice(1), /class="undo"/.test(r)]; };
    await answer(id, { version: 1, answer: "train" });
    expect(await now()).toEqual([["Train first", "Sent to its session"], true]);
    await data("decision_progress", { id, state: "in work", note: "Moves it up" });
    expect(await now()).toEqual([["Train first", "In work"], false]);
    expect(rowOf(await pageOf(), id)).toContain("<dt>Note</dt><dd>Moves it up</dd>");
    await data("decision_progress", { id, state: "done" });
    expect(await now()).toEqual([["Train first", "Done"], false]);
    // A link to it opens the fold and the row
    expect(laneOf(await pageOf(`?row=decision-${id}`))).toMatch(new RegExp(`id="fy-answered" open>[^]*id="fy-decision-${id}" open>`));
    expect(laneOf(await pageOf(`?row=decision-${other}`))).toContain('id="fy-answered"><summary>');
    // An hour after, one line under the rows; the day after, gone
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - 2 * HOUR, id);
    expect(rowOf(await pageOf(), id)).toBe("");
    expect(laneOf(await pageOf())).toContain("<summary>Closed in the last day, 1</summary>");
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - DAY - MIN, id);
    expect(laneOf(await pageOf())).not.toContain("Closed in the last day");
  });
  it("answered with thoughts alone, expired or withdrawn after an answer is in the fold too, and then nothing waits", async () => {
    const ids = [];
    for (const q of ["One?", "Two?", "Three?"]) { const { id } = await data("ask", { ...CHOICE, question: q }); ids.push(id); await answer(id, { version: 1, answer: "train", thoughts: "Hm", ...(q === "One?" ? { only: "thoughts" } : {}) }); }
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - DAY - MIN, ids[1]);
    await data("withdraw", { id: ids[2], why: "Late" });
    await run("INSERT INTO settings (key, value) VALUES ('control_room_github', ?)", JSON.stringify({ at: Date.now(), merged: [], releases: [], days: Array.from({ length: 7 }, () => ({ n: 0 })), open: [] }));
    const l = laneOf(await pageOf()), fold = l.slice(l.indexOf('id="fy-answered"'));
    expect(l).toContain('For you <span class="cnt">0</span></h2><p>Nothing waits for you.</p>');
    expect(fold).toContain("<summary>Answered, 3</summary>");
    expect([...fold.matchAll(/class="res is-(\w+)"/g)].map(m => m[1]).sort()).toEqual(["expired", "noted", "withdrawn"]);
    expect((await data("control_room")).for_you.filter(r => r.kind === "decision")).toEqual([]);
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
    // Thoughts alone are an answer to the same wait
    await undo(id); await answer(id, { version: 1, only: "thoughts", thoughts: "Hm" });
    expect(laneOf(await pageOf())).not.toContain('id="fy-session-s1"');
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

describe("the suggestion", () => {
  const radios = r => [...r.matchAll(/<input type="radio" id="[\w-]+" name="answer" value="(\w+)"( checked)?>/g)].map(m => [m[1], !!m[2]]);
  it("is the first answer: picked, marked, with why under it; the others are plain", async () => {
    const { id } = await data("ask", { ...CHOICE, why: "It <waited> longer", answers: [...CHOICE.answers, { key: "none", label: "Neither" }] }), r = rowOf(await pageOf(), id);
    expect(radios(r)).toEqual([["train", true], ["image", false], ["none", false]]);
    expect(r).toContain(`<label class="opt sug"><input type="radio" id="opt-${id}-1-train" name="answer" value="train" checked><span><b>Train first</b> <span class="tg">Suggested</span><small>Why: It &lt;waited&gt; longer</small></span></label><label class="opt"><input type="radio" id="opt-${id}-1-image" name="answer" value="image"><span><b>Image first</b></span></label>`);
    expect(r.split("Suggested")).toHaveLength(2);
    expect(r).toContain('<button class="btn pri">Confirm</button>');
    // Picked is not answered
    expect((await get(id)).state).toBe("open");
  });
  it("level 3 needs neither why nor answers", async () => {
    expect(await data("ask", { kind: "session", level: 3, who: "x", question: "Look?" })).toMatchObject({ state: "open", answered_in: "session" });
  });
  it("a row from before, with no why and one answer, is drawn and answered; revise asks for what it lacks", async () => {
    const { id } = await data("ask", CHOICE);
    await run("UPDATE decisions SET why = NULL, answers = ? WHERE id = ?", '[{"key":"train","label":"Train first"}]', id);
    const r = rowOf(await pageOf(), id);
    expect(radios(r)).toEqual([["train", true]]);
    expect(r).toContain('<b>Train first</b> <span class="tg">Suggested</span></span></label>');
    expect(await refused("revise", { id, question: "Which?" })).toContain("Give at least two answers");
    expect(await refused("revise", { id, answers: CHOICE.answers })).toContain("Give why");
    expect(await answer(id, { version: 1, answer: "train" })).toBe("answered");
  });
});

describe("the person's thoughts", () => {
  const only = (id, thoughts, o) => answer(id, { version: 1, only: "thoughts", answer: "train", thoughts }, o);
  it("go with an answer, as they were typed, and stay through Undo", async () => {
    const { id } = await data("ask", CHOICE), words = "Yes, but <after> lunch.\n  And tell me.";
    expect(await answer(id, { version: 1, answer: "train", thoughts: "  " + words.replace(/\n/g, "\r\n") + "\r\n" })).toBe("answered");
    expect((await data("decision", { id }))).toMatchObject({ state: "answered", answer: { key: "train" }, maintainer_note: words });
    expect((await data("my_decisions")).decisions[0].maintainer_note).toBe(words);
    expect(rowOf(await pageOf(), id)).toContain('<p class="lbl">Your thoughts</p><blockquote class="exact">Yes, but &lt;after&gt; lunch.\n  And tell me.</blockquote>');
    await undo(id);
    expect(rowOf(await pageOf(), id)).toContain('name="thoughts" rows="2" maxlength="1000">\nYes, but &lt;after&gt; lunch.\n  And tell me.</textarea>');
    expect((await data("decision", { id })).maintainer_note).toBeUndefined();
    // A new answer has its own
    await answer(id, { version: 1, answer: "image" });
    expect((await get(id)).answer_note).toBeNull();
    await undo(id); await answer(id, { version: 1, answer: "image", thoughts: "Fine" });
    // The session's own note is another field, and who comes second gets neither the answer nor the thoughts
    expect(await data("decision_progress", { id, state: "in work", note: "On it" })).toMatchObject({ answer: { key: "image" }, maintainer_note: "Fine", note: "On it" });
    const second = await data("decision_progress", { id, state: "in work" });
    expect([second.already, second.answer, second.maintainer_note]).toEqual([true, undefined, undefined]);
    expect(await data("decision_progress", { id, state: "done" })).toMatchObject({ state: "done", maintainer_note: "Fine" });
  });
  it("too long are refused, and so are none when they are all that is sent", async () => {
    const { id } = await data("ask", CHOICE);
    expect(await answer(id, { version: 1, answer: "train", thoughts: "x".repeat(1001) })).toBe("not-long");
    for (const t of ["", " \r\n "]) expect(await only(id, t)).toBe("not-thoughts");
    expect(await get(id)).toMatchObject({ state: "open", answer_note: null });
    expect(await (await call("/board/board.js")).text()).toContain('"not-thoughts": T("Write your thoughts first.")');
  });
  it("alone they approve nothing: a state of its own, no answer, and no session can take it", async () => {
    const { id } = await data("ask", { ...CHOICE, session: "local_1" }), { token } = await newMachine(env, me, "Mac");
    expect(await only(id, "Why not both?")).toBe("answered");
    expect(await get(id)).toMatchObject({ state: "answered", answer: null, answer_note: "Why not both?", answer_version: 1 });
    expect(await env.DB.prepare("SELECT via, version, answer FROM decision_steps WHERE step = 'answer'").first()).toEqual({ via: "browser", version: 1, answer: null });
    const d = await data("decision", { id });
    expect(d).toMatchObject({ state: "answered with a note", maintainer_note: "Why not both?", next: expect.stringMatching(/^Not approved: .*revise.*withdraw/) });
    expect(d).not.toHaveProperty("answer");
    for (const state of ["in work", "done"]) expect(await refused("decision_progress", { id, state })).toMatch(/^Not approved: the maintainer sent only their thoughts/);
    expect((await get(id)).state).toBe("answered");
    // The session is told all the same, and not the words
    const r = await (await call("/board/machine", { method: "POST", body: '{"lanes":[]}', headers: { Authorization: "Bearer " + token } })).json();
    expect(r.decisions).toMatchObject([{ id, session: "local_1" }]);
    expect(JSON.stringify(r)).not.toContain("both");
  });
  it("alone on the page: quiet, with its own label and Undo", async () => {
    const { id } = await data("ask", CHOICE);
    await only(id, "Why not <both>?");
    const t = await pageOf(), r = rowOf(t, id);
    expect(r).toMatch(/<b class="said">Only your thoughts<\/b><span class="res is-noted">Sent to its session<\/span><button class="undo"/);
    expect(r).toContain('<blockquote class="exact">Why not &lt;both&gt;?</blockquote>');
    expect(r).not.toContain("<dt>Your answer</dt>");
    expect(t).toContain('For you <span class="cnt">0</span>');
    expect(await undo(id)).toBe("undone");
    expect(await data("decision", { id })).toMatchObject({ state: "open" });
    expect(rowOf(await pageOf(), id)).toContain(">\nWhy not &lt;both&gt;?</textarea>");
    expect(await answer(id, { version: 1, answer: "train", thoughts: "" })).toBe("answered");
    expect((await data("decision", { id })).maintainer_note).toBeUndefined();
  });
  it("revise asks again, also with the same fields, and the row shows the old thoughts", async () => {
    const { id } = await data("ask", CHOICE);
    await only(id, "Why not both?");
    const d = await data("revise", { id });
    expect(d).toMatchObject({ state: "open", version: 2 });
    expect([d.voided, d.maintainer_note]).toEqual([undefined, undefined]);
    const r = rowOf(await pageOf(), id);
    expect(r).toContain('<span class="tg line">Changed since your answer</span>');
    expect(r).toContain('Your answer was: Only your thoughts</p><p class="lbl">Your thoughts</p><blockquote class="exact">Why not both?</blockquote>');
    expect(r).toContain('name="thoughts" rows="2" maxlength="1000">\n</textarea>');
  });
  it("withdraw closes it, and it stays an hour as an answered one does", async () => {
    const { id } = await data("ask", CHOICE);
    await only(id, "Drop it");
    expect(await data("withdraw", { id, why: "As you said" })).toMatchObject({ state: "withdrawn" });
    expect(rowOf(await pageOf(), id)).toContain('<span class="res is-withdrawn">Withdrawn</span>');
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - 2 * HOUR, id);
    expect(laneOf(await pageOf())).toContain("Which goes first? <b>Withdrawn</b> · As you said");
  });
  it("of a reply send no text", async () => {
    const { id } = await data("ask", REPLY);
    expect(await only(id, "Say it shorter")).toBe("answered");
    expect(await get(id)).toMatchObject({ answer: null, answer_text: null });
  });
  it("need no held button at level 2, and level 3 takes none", async () => {
    const a = await data("ask", DEPLOY), b = await data("ask", { ...CHOICE, kind: "session", level: 3 });
    expect(await only(a.id, "Not today")).toBe("not-here");
    expect(await only(a.id, "Not today", { envOver: ON })).toBe("answered");
    expect((await get(a.id)).answer).toBeNull();
    expect(await refused("decision_progress", { id: a.id, state: "in work" })).toContain("Not approved");
    expect(await only(b.id, "Hm", { envOver: ON })).toBe("not-here");
  });
  it("no tool can write them", async () => {
    const { id } = await data("ask", { ...CHOICE, answer_note: "Yes", maintainer_note: "Yes", thoughts: "Yes" });
    await data("revise", { id, answer_note: "Yes", maintainer_note: "Yes", thoughts: "Yes" });
    expect((await get(id)).answer_note).toBeNull();
    await withContext({ actAs: me, via: "x" }, () => answerPage(new Request(`https://zyperos.com/board/control-room/decisions/${id}`, { method: "POST", body: new URLSearchParams({ version: "1", only: "thoughts", thoughts: "Yes" }), headers: { Origin: "https://zyperos.com" } }), env, id));
    await answer(id, { version: 1, answer: "train" });
    await data("decision_progress", { id, state: "in work", note: "n", answer_note: "Yes", maintainer_note: "Yes" });
    expect(await get(id)).toMatchObject({ answer_note: null, note: "n" });
    for (const t of DECISION_TOOLS) for (const k of Object.keys(t.input.properties)) expect(["answer_note", "maintainer_note", "thoughts"], t.name).not.toContain(k);
  });
  it("alone they age as an answer does, and the daily run closes them", async () => {
    const { id } = await data("ask", CHOICE);
    await only(id, "Later");
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - DAY - MIN, id);
    expect((await data("decision", { id })).state).toBe("expired");
    expect(await refused("decision_progress", { id, state: "done" })).toContain("does not count any more");
    expect(rowOf(await pageOf(), id)).toMatch(/<b class="said">Only your thoughts<\/b><span class="res is-expired">Expired<\/span>/);
    await run("UPDATE decisions SET answered_at = ? WHERE id = ?", Date.now() - 3 * DAY, id);
    await dropOldDecisions(env.DB);
    expect((await get(id)).closed_at).toBeTruthy();
    expect((await pageOf()).length).toBeGreaterThan(0);
    await run("UPDATE decisions SET closed_at = ? WHERE id = ?", Date.now() - 91 * DAY, id);
    await dropOldDecisions(env.DB);
    expect(await get(id)).toBeNull();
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
