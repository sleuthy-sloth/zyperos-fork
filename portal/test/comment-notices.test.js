// A new comment is news: the one who posted the item and the developers on it
// hear of it, and its followers when a developer wrote it
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request, vote } from "./helpers.js";
import { tarGz } from "./fixtures.js";

beforeEach(wipe);
const all = async (sql, ...b) => (await env.DB.prepare(sql).bind(...b).all()).results;
const heard = async pid => (await all("SELECT text FROM updates WHERE person_id = ? ORDER BY id", pid)).map(r => r.text);
const say = (id, cookie, body) => call(`/board/${id}/comment`, { method: "POST", cookie, form: { body } });
async function setUp() {
  const id = await request({ status: "progress", kind: "bug" });
  const [rc, rep] = await signedIn("Ana"), [dc, dev] = await signedIn("kai", { github: "kai-dev" }), [fc, fan] = await signedIn("Tom");
  await env.DB.batch([env.DB.prepare("UPDATE requests SET person_id = ? WHERE id = ?").bind(rep, id),
    env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
    env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, dev)]);
  await vote(id, fan);
  await env.DB.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, fan).run();
  return { id, rc, rep, dc, dev, fc, fan };
}

describe("a comment", () => {
  it("by a developer tells the reporter and the followers, once each, and not the developer", async () => {
    const { id, rep, dc, dev, fan } = await setUp();
    await env.DB.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(id, rep).run();
    await say(id, dc, "Could you try this file?");
    expect(await all("SELECT is_dev FROM comments")).toEqual([{ is_dev: 1 }]);
    expect(await heard(rep)).toEqual([`kai commented on #${id}.`]);
    expect(await heard(fan)).toEqual([`kai commented on #${id}.`]);
    expect(await heard(dev)).toEqual([]);
  });
  it("by someone else tells the reporter and the developer, not the followers", async () => {
    const { id, rep, dev, fan } = await setUp(), [oc] = await signedIn("Leo");
    await say(id, oc, "It happens on mine as well, on the second start.");
    expect(await heard(rep)).toEqual([`Leo commented on #${id}.`]);
    expect(await heard(dev)).toEqual([`Leo commented on #${id}.`]);
    expect(await heard(fan)).toEqual([]);
  });
  it("after another one is the same line, until it is seen", async () => {
    const { id, rep, dc } = await setUp();
    await say(id, dc, "First."); await say(id, dc, "Second."); await say(id, dc, "Third.");
    expect(await heard(rep)).toEqual([`kai wrote 3 comments on #${id}.`]);
    await env.DB.prepare("UPDATE updates SET seen = 1").run();
    await say(id, dc, "Fourth.");
    expect(await heard(rep)).toEqual([`kai wrote 3 comments on #${id}.`, `kai commented on #${id}.`]);
  });
  it("that answers a question is told to the asker as the answer only", async () => {
    const { id, rc, dev } = await setUp();
    await env.DB.prepare("UPDATE requests SET asked = 'logs', asked_by = ?, asked_at = ? WHERE id = ?").bind(dev, Date.now(), id).run();
    await say(id, rc, "I added them.");
    expect(await heard(dev)).toEqual([`Ana answered on #${id}.`]);
  });
  it("with logs is one line for the developer, the one about the logs", async () => {
    const { id, rep, dev } = await setUp(), [oc, leo] = await signedIn("Leo"), fd = new FormData();
    await vote(id, leo);
    fd.append("body", "Here are mine."); fd.append("pics", new File([await tarGz(["zyperos-logs/about.txt"])], "crash.tar.gz"));
    await worker.fetch(new Request(`https://zyperos.com/board/${id}/comment`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: oc } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
    expect(await heard(dev)).toEqual([`Leo added logs to #${id}.`]);
    expect(await heard(rep)).toEqual([`Leo commented on #${id}.`]);
  });
  it("that is refused tells nobody", async () => {
    const { id, rep, dc } = await setUp();
    await env.DB.prepare("UPDATE requests SET status = 'closed' WHERE id = ?").bind(id).run();
    expect((await say(id, dc, "Too late.")).status).toBe(400);
    expect(await heard(rep)).toEqual([]);
  });
});
