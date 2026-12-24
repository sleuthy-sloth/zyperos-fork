// What the Discord threads show people forget, asked once on the form, and
// asked again on the request with "Waiting for an answer" until they answer
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";
import { png, mp4, tarGz } from "./fixtures.js";
import { expireClaims } from "../src/claims.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const text = async r => (await r).text();
const claimer = async id => {
  const [d, did] = await signedIn("kai", { github: "kai-dev" });
  await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
    env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, did)]);
  return [d, did];
};

describe("the bug form", () => {
  it("opens Which handheld? without a script: Another handheld carries a mark the page's style reads", async () => {
    const form = await text(call("/board/new?kind=bug"));
    expect(form).toMatch(/<option data-other>Another handheld<\/option>/);
    const css = await text(call("/board/board.css"));
    expect(css).toContain('option[data-other]:checked');
  });
  it("asks how it was installed, optional, and shows it beside the version", async () => {
    const form = await text(call("/board/new?kind=bug"));
    expect(form).toContain('name="installed"');
    for (const o of ["Installer: Erase and install", "Installer: Update card", "Installer: Update over Flash Drive", "System Update on the handheld"]) expect(form).toContain(o);
    const [c] = await signedIn("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Sound stops after sleep", handheld: "R36S", found_on: "1.1.1", installed: "System Update on the handheld", confirm: "new" } });
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);
    expect(await one("SELECT installed FROM requests WHERE id = ?", id)).toEqual({ installed: "System Update on the handheld" });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain("found on 1.1.1 · System Update on the handheld");
  });
  it("drops an install answer that is not one of the four", async () => {
    const [c] = await signedIn("sami");
    const r = await call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Sound stops after sleep", handheld: "R36S", found_on: "1.1.1", installed: "<b>x</b>", confirm: "new" } });
    const id = Number(r.headers.get("location").match(/\/board\/(\d+)/)[1]);
    expect(await one("SELECT installed FROM requests WHERE id = ?", id)).toEqual({ installed: null });
  });
  it("keeps the typed handheld, the board and the install answer when the form comes back with an error", async () => {
    const [c] = await signedIn("sami");
    const back = await text(call("/board/new", { method: "POST", cookie: c, form: { kind: "bug", title: "Sound stops", handheld: "R36S", board: "R36S-V21", installed: "Installer: Update card" } }));
    expect(back).toMatch(/<option selected>R36S-V21<\/option>/);
    expect(back).toMatch(/<option selected>Installer: Update card<\/option>/);
  });
  it("says what helps for a game, a restart, a card and Wi-Fi", async () => {
    const form = await text(call("/board/new?kind=bug"));
    for (const s of ["A game or port", "Last Restart", "brand and size", "USB adapter"]) expect(form).toContain(s);
  });
});

describe("logs when the screen stays black", () => {
  it("says to copy the handheld's own logs folder from the card", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p, handheld: "TrimUI Brick" });
    expect(await text(call(`/board/${id}`, { cookie: c }))).toContain(".userdata/brick/logs");
  });
});

describe("asking the reporter", () => {
  it("a developer on it asks for chosen things; the reporter and voters hear it; the page waits for an answer", async () => {
    const reporter = await person("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: reporter });
    const voter = await person("v"); await vote(id, voter);
    const [d] = await claimer(id);
    expect(await text(call(`/board/${id}`, { cookie: d }))).toContain("Ask the reporter");
    const r = await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: [["need", "board"], ["need", "restart"], ["note", "Does it happen with the cable in?"]] });
    expect(r.status).toBe(303);
    const told = (await env.DB.prepare("SELECT person_id, text FROM updates ORDER BY person_id").all()).results;
    expect(told.map(t => t.person_id).sort()).toEqual([reporter, voter].sort());
    expect(told[0].text).toBe(`kai asks you about #${id}: your board, the Last Restart code. Open the page to answer.`);
    const page = await text(call(`/board/${id}`));
    expect(page).toContain("Waiting for an answer");
    expect(page).toContain("Printed on the board under the back cover");
    expect(page).toContain("Does it happen with the cable in?");
    expect(await text(call("/board"))).toContain("Waiting for an answer");
  });
  it("asking for logs alone", async () => {
    const reporter = await person("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: reporter });
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "logs" } });
    expect((await one("SELECT text FROM updates")).text).toBe(`kai asks you about #${id}: your logs. Open the page to answer.`);
  });
  it("a stranger, a plain developer, an empty ask and unknown items are refused", async () => {
    const id = await request({ status: "accepted", kind: "bug", person_id: await person("sami") });
    const [s] = await signedIn("stranger");
    expect((await call(`/board/${id}/ask`, { method: "POST", cookie: s, form: { need: "logs" } })).status).toBe(404);
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "rootpw" } });
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { note: "only a note" } });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
  });
  it("asks once a day at most", async () => {
    const id = await request({ status: "accepted", kind: "bug", person_id: await person("sami") });
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "logs" } });
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "card" } });
    expect((await one("SELECT COUNT(*) AS n FROM updates")).n).toBe(1);
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: "logs" });
  });
  it("a maintainer asks again the same day, and the newest ask shows", async () => {
    const id = await request({ status: "accepted", kind: "bug", person_id: await person("sami") });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/${id}/ask`, { method: "POST", cookie: m, form: { need: "logs" } });
    const page = await text(call(`/board/${id}`, { cookie: m }));
    expect(page).toContain("Ask the reporter");
    expect(page).not.toContain("One ask a day.");
    await call(`/board/${id}/ask`, { method: "POST", cookie: m, form: { need: "card" } });
    expect((await one("SELECT COUNT(*) AS n FROM updates")).n).toBe(2);
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: "card" });
  });
  it("the reporter's comment answers it: the asker hears, the wait ends", async () => {
    const [c, reporter] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: reporter });
    const [d, did] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "board" } });
    await call(`/board/${id}/comment`, { method: "POST", cookie: c, form: { body: "It is an R36S-V21." } });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
    expect((await one("SELECT text FROM updates WHERE person_id = ?", did)).text).toBe(`sami answered on #${id}.`);
    expect(await text(call(`/board/${id}`))).not.toContain("Waiting for an answer");
  });
  // A file form, as the page sends it
  const send = (path, cookie, fields) => { const fd = new FormData(); for (const [k, v] of Object.entries(fields)) fd.append(k, v);
    return worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} }); };
  it("the reporter's picture, or video, under Pictures answers it too", async () => {
    for (const [file, name] of [[png(), "p.png"], [mp4(), "v.mp4"]]) {
      await wipe();
      const [c, reporter] = await signedIn("sami");
      const id = await request({ status: "accepted", kind: "bug", person_id: reporter });
      const [d, did] = await claimer(id);
      await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "picture" } });
      expect((await send(`/board/${id}/media`, c, { file: new File([file], name) })).status).toBe(303);
      expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
      expect((await one("SELECT text FROM updates WHERE person_id = ?", did)).text).toBe(`sami answered on #${id}.`);
    }
  });
  it("a comment that is kept answers it, even when its pictures did not save", async () => {
    const [c, reporter] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: reporter });
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "board" } });
    // The day's 30 uploads already spent, so the comment's picture is refused
    const other = await request({ status: "accepted", kind: "bug", person_id: reporter });
    await env.DB.batch(Array.from({ length: 30 }, (_, i) => env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, created_at) VALUES (?, ?, ?, 'image/png', 10, ?, ?)").bind(`x/${i}`, other, reporter, i, Date.now())));
    const r = await send(`/board/${id}/comment`, c, { body: "It is an R36S-V21, here is the board.", pics: new File([png()], "b.png") });
    expect(r.headers.get("set-cookie")).toContain("zb_ok=commented-no-pics");
    expect(await one("SELECT COUNT(*) AS n FROM comments WHERE request_id = ?", id)).toEqual({ n: 1 });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
  });
  it("a voter's comment or logs answer it: the ask went to them too, and the asker hears who", async () => {
    for (const how of ["comment", "logs"]) {
      await wipe();
      const id = await request({ status: "accepted", kind: "bug", person_id: await person("sami") });
      const [d, did] = await claimer(id);
      await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "logs" } });
      const [v, voter] = await signedIn("vera");
      await vote(id, voter);
      if (how === "comment") await call(`/board/${id}/comment`, { method: "POST", cookie: v, form: { body: "Same here, on a V21." } });
      else expect((await send(`/board/${id}/logs`, v, { file: new File([await tarGz(["zyperos-logs/about.txt"])], "zyperos-logs.tar.gz") })).status).toBe(303);
      expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
      expect(await one("SELECT COUNT(*) AS n FROM updates WHERE person_id = ? AND text = ?", did, `vera answered on #${id}.`)).toEqual({ n: 1 });
    }
  });
  it("a post with no reporter on the Board (moved from Discord): anyone answers it, but not the asking side", async () => {
    const id = await request({ status: "accepted", kind: "bug", person_id: null });
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "retry" } });
    // The asker's own note, and another developer working on it, are not answers
    await call(`/board/${id}/comment`, { method: "POST", cookie: d, form: { body: "Here is the test build." } });
    const [k2, kid2] = await signedIn("lee", { github: "lee-dev" });
    await env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, kid2).run();
    await call(`/board/${id}/comment`, { method: "POST", cookie: k2, form: { body: "Looking at the fan driver now." } });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: "retry" });
    const [t] = await signedIn("jw");
    await call(`/board/${id}/comment`, { method: "POST", cookie: t, form: { body: "Tried the new build: the fan still stops after 2 seconds." } });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
  });
  it("someone else's comment does not end the wait; the developer can mark it answered", async () => {
    const id = await request({ status: "accepted", kind: "bug", person_id: await person("sami") });
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "board" } });
    const [o] = await signedIn("other");
    await call(`/board/${id}/comment`, { method: "POST", cookie: o, form: { body: "Mine does it too on a V22." } });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: "board" });
    await call(`/board/${id}/answered`, { method: "POST", cookie: d });
    expect(await one("SELECT asked FROM requests WHERE id = ?", id)).toEqual({ asked: null });
  });
  it("reminds once after 7 days, and the profile lists what waits for you", async () => {
    const [c, reporter] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: reporter });
    const [d] = await claimer(id);
    await call(`/board/${id}/ask`, { method: "POST", cookie: d, form: { need: "logs" } });
    expect(await text(call("/board/me", { cookie: c }))).toContain("Waiting for your answer");
    const ctx = { waitUntil() {} };
    await expireClaims(env, ctx, Date.now() + 6 * 86400000);
    expect((await one("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?", reporter)).n).toBe(1);
    await expireClaims(env, ctx, Date.now() + 8 * 86400000);
    await expireClaims(env, ctx, Date.now() + 9 * 86400000);
    const all = (await env.DB.prepare("SELECT text FROM updates WHERE person_id = ? ORDER BY id").bind(reporter).all()).results;
    expect(all.length).toBe(2);
    expect(all[1].text).toBe(`Still waiting for your answer on #${id}: your logs.`);
  });
});
