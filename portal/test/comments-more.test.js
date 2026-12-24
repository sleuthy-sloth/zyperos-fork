// Comments: a Helpful vote (up only) and up to 3 pictures.
import "../public/board/board.js";
const ZB = globalThis.ZB;
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request } from "./helpers.js";
import { jpeg, png, zip } from "./fixtures.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const page = async (id, cookie) => (await call(`/board/${id}`, { cookie })).text();
const WHICH = "Files here can be pictures (JPEG, PNG, WebP), a video (MP4, MOV) or logs (.zip, .tar.gz, .txt, .log, .dtb, .dtbo).";
async function comment(id, cookie, body, files = [], over = {}) {
  const fd = new FormData(); fd.append("body", body);
  for (const f of files) fd.append("pics", f);
  return worker.fetch(new Request(`https://zyperos.com/board/${id}/comment`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }),
    { ...env, ORIGIN: "https://zyperos.com", ...over }, { waitUntil() {} });
}
const pic = (bytes, name = "a.jpg", type = "image/jpeg") => new File([bytes], name, { type });

describe("the comment box and the Helpful pill", () => {
  it("Helpful is a pill in the name row; your own comment shows its count, without a button", async () => {
    const [a] = await signedIn("author"); const [b] = await signedIn("reader");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Holding SELECT fixes it.");
    const cid = (await one("SELECT id FROM comments")).id;
    expect(await page(id, b)).toMatch(/<div class="who"><b>author<\/b>.*<form method="post" action="\/board\/comment\/\d+\/helpful" class="hpf"><button class="hp" aria-pressed="false" aria-label="Helpful, 0">/);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    const own = await page(id, a);
    expect(own).toMatch(/<span class="hp own" title="Your comment">.*Helpful · 1<\/span>/);
    expect(own).not.toContain('class="hpf"');
  });
  it("the box has one button for files, what it takes, who opens a log, and Comment, on a bug and an idea", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const h = await page(id, a), box = x => x.split('class="composer"')[1].split("</form>")[0].replaceAll(/\/board\/\d+/g, "");
    expect(box(await page(await request({ status: "accepted", kind: "bug" }), a))).toBe(box(h));
    expect(h).toContain('class="composer"');
    expect(h).toContain('<div class="thumbs" data-thumbs hidden></div>');
    expect(h).toContain('<input id="cpics" class="sr" type="file" name="pics" accept="image/jpeg,image/png,image/webp,video/mp4,video/quicktime,video/webm,.gz,.tgz,.zip,.txt,.log,.dtb,.dtbo,application/gzip,application/zip,text/plain" multiple>');
    expect(h).toMatch(/multiple><label class="addf" for="cpics"><svg[^]*?<\/svg>Add files<\/label>/);
    expect(h).toContain('<p class="cnote">Logs are private: only you, the developers working on it and maintainers can open them.</p>');
    expect(h).toContain('<span class="pcount" data-pcount>Up to 3 pictures, 1 video, and logs</span><button type="button" class="btn quiet small" data-vcancel hidden>Cancel</button><button class="btn pri" type="submit">Comment</button>');
  });
  it("counts the pictures and keeps at most 3, and 1 video", () => {
    expect(ZB.picCount(0, 0)).toBe("Up to 3 pictures, 1 video, and logs");
    expect(ZB.picCount(1, 0, 2)).toBe("2 log files, 1 of 3 pictures");
    expect(ZB.picCount(2, 0)).toBe("2 of 3 pictures");
    expect(ZB.picCount(1, 1)).toBe("1 of 3 pictures, 1 video");
    expect(ZB.picCount(0, 1)).toBe("1 video");
    expect(ZB.keepPics(["a", "b", "c", "d"], -1)).toEqual(["a", "b", "c"]);
    expect(ZB.keepPics(["a", "b", "c"], 1)).toEqual(["a", "c"]);
    const v = n => ({ name: n, type: "video/mp4" });
    expect(ZB.keepPics(["a", v("v1"), "b", v("v2"), "c", "d"], -1)).toEqual(["a", v("v1"), "b", "c"]);
    // Logs beside them are the Board's to count
    const l = { name: "logs.zip" };
    expect(ZB.keepPics(["a", l, "b", "c", l, "d"], -1)).toEqual(["a", l, "b", "c", l]);
  });
  it("says why a file is not taken when it is picked, in the server's words", async () => {
    const f = (name, size = 5, type = "") => ({ name, size, type }), M = 1024 * 1024;
    for (const n of ["a.zip", "zyperos-logs.tar.gz", "a.TGZ", "a.txt", "a.log", "board.dtb", "x.dtbo", "p.png", "p.JPG", "v.mov"]) expect(ZB.whyNot(f(n)), n).toBe("");
    for (const n of ["save.srm", "a.pdf", "a.heic", "a.rar", "noext"]) expect(ZB.whyNot(f(n)), n).toBe(WHICH);
    expect([ZB.whyNot(f("a.zip", 11 * M)), ZB.whyNot(f("a.png", 6 * M)), ZB.whyNot(f("a", 5, "image/png"))]).toEqual(["A log file can be 10 MB at most.", "Pictures can be 5 MB at most.", ""]);
    const [a] = await signedIn("author"), id = await request({ status: "accepted" });
    const r = await comment(id, a, "Look", [pic(new Uint8Array(40).fill(7), "save.srm", "")]);
    expect([r.status, await r.text()]).toEqual([400, expect.stringContaining(`<h1>${WHICH}</h1>`)]);
  });
  it("a Helpful press flips the pill and its count at once (no reload)", () => {
    expect(ZB.helpfulNext(false, 2)).toEqual({ pressed: true, count: 3, text: " Helpful · 3", label: "Helpful, 3" });
    expect(ZB.helpfulNext(true, 3)).toEqual({ pressed: false, count: 2, text: " Helpful · 2", label: "Helpful, 2" });
    expect(ZB.helpfulNext(true, 0).count).toBe(0);
  });
  it("makes a video at most 1280 px on its long side, in even numbers", () => {
    expect(ZB.videoSize(1920, 1080)).toEqual([1280, 720]);
    expect(ZB.videoSize(1080, 1920)).toEqual([720, 1280]);
    expect(ZB.videoSize(640, 480)).toEqual([640, 480]);
    expect(ZB.videoSize(1001, 563)).toEqual([1000, 562]);
  });
  it("tells a video by its type or name, and which may go as they are", () => {
    expect(ZB.isVideoFile({ type: "video/quicktime", name: "IMG_1.MOV" })).toBe(true);
    expect(ZB.isVideoFile({ type: "", name: "clip.mp4" })).toBe(true);
    expect(ZB.isVideoFile({ type: "image/png", name: "a.png" })).toBe(false);
    expect(ZB.asIs({ type: "video/mp4", name: "a.mp4", size: 20e6 })).toBe(true);
    expect(ZB.asIs({ type: "video/mp4", name: "a.mp4", size: 30e6 })).toBe(false);
    expect(ZB.asIs({ type: "video/webm", name: "a.webm", size: 1e6 })).toBe(false);
  });
});

describe("Helpful", () => {
  it("counts once a person, toggles off, and not on your own comment", async () => {
    const [a, pa] = await signedIn("author"); const [b] = await signedIn("reader");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Holding SELECT fixes it.");
    const cid = (await one("SELECT id FROM comments")).id;
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    expect(await page(id, b)).toMatch(/<button class="hp" aria-pressed="true" aria-label="Helpful, 1">.*Helpful · 1<\/button>/);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: a });
    expect((await one("SELECT COUNT(*) AS n FROM comment_votes")).n).toBe(1);
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: b });
    expect((await one("SELECT COUNT(*) AS n FROM comment_votes")).n).toBe(0);
  });
  it("a comment with 3 counted votes is marked Most helpful; young accounts do not count", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    await comment(id, a, "The fix.");
    const cid = (await one("SELECT id FROM comments")).id;
    for (const n of ["r1", "r2"]) await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: (await signedIn(n))[0] });
    const [y] = await signedIn("young", { young: true, discordCreatedAt: Date.now() - 86400000 });
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: y });
    expect(await page(id)).not.toContain("Most helpful");
    await call(`/board/comment/${cid}/helpful`, { method: "POST", cookie: (await signedIn("r3"))[0] });
    expect(await page(id)).toContain("Most helpful");
  });
});

describe("logs in comments", () => {
  const ZIPB = zip(["logs/boot.log"]), log = (b = ZIPB, name = "logs.zip") => new File([b], name);
  const logs = async () => (await env.DB.prepare("SELECT key, kind, name, comment_id, person_id, slot FROM media ORDER BY created_at, slot").all()).results;
  const follows = async id => (await env.DB.prepare("SELECT person_id FROM follows WHERE request_id = ?").bind(id).all()).results.map(x => x.person_id);
  const n = async t => (await one(`SELECT COUNT(*) AS n FROM ${t}`)).n;
  it("another person's zip is kept as the item's log, private, and the comment says only that there is one", async () => {
    const [, rp] = await signedIn("reporter"), [a, aid] = await signedIn("tester"), [b] = await signedIn("other"), [d] = await signedIn("kai", { github: "kai" }), [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    const id = await request({ status: "accepted", kind: "bug", person_id: rp });
    const r = await comment(id, a, "It froze again.", [log()]);
    expect([r.status, r.headers.get("location")]).toEqual([303, `/board/${id}#c-last`]);
    const cid = (await one("SELECT id FROM comments")).id, [x] = await logs();
    expect(await logs()).toEqual([{ key: expect.stringMatching(new RegExp(`^l/${id}/.*-logs\\.zip$`)), kind: "log", name: "logs.zip", comment_id: cid, person_id: aid, slot: 100 }]);
    await call(`/board/${id}/claim`, { method: "POST", cookie: d });
    const open = async c => (await call(`/board/media/${x.key}`, { cookie: c })).status;
    expect([await open(a), await open(d), await open(m), await open(b), await open(undefined)]).toEqual([200, 200, 200, 404, 404]);
    // One quiet line, for everybody, and no picture; the name only for who may open it
    for (const c of [undefined, b, a, m]) {
      const t = await page(id, c), card = t.split('id="c-last"')[1].split("</li>")[0];
      expect(card).toContain('<p class="small clogs"><a href="#logs">1 log file added. Only the developers working on it and maintainers can open it.</a></p>');
      expect(card).not.toMatch(/<img|class="cpics"|logs\.zip/);
      expect(t.includes("logs.zip</a>")).toBe(c === a || c === m);
      expect(t).toContain("1 log file. Only whoever added each one");
      // Said once in the Activity
      expect(t).not.toContain("added a log file");
    }
  });
  it("its writer follows the item from then on, once, and hears nothing of it", async () => {
    const [rc, rp] = await signedIn("reporter"), [a, aid] = await signedIn("tester"), id = await request({ status: "accepted", kind: "idea", person_id: rp });
    await comment(id, a, "Only words");
    expect(await follows(id)).toEqual([]);
    await comment(id, a, "And a log", [log()]);
    await comment(id, a, "And one more", [log(), log(new TextEncoder().encode("boot ok"), "boot.txt")]);
    expect(await follows(id)).toEqual([aid]);
    expect((await one("SELECT COUNT(*) AS n FROM updates WHERE person_id = ?", aid)).n).toBe(0);
    // The reporter hears of their own item anyway
    await comment(id, rc, "Mine", [log()]);
    expect(await follows(id)).toEqual([aid]);
    expect(await page(id)).toContain("2 log files added. Only the developers working on it and maintainers can open them.");
  });
  it("a picture and a zip together are each what they are; a picture named as a log is no picture", async () => {
    const [a] = await signedIn("tester"), id = await request({ status: "accepted" });
    expect((await comment(id, a, "Both", [pic(jpeg()), log()])).status).toBe(303);
    expect((await logs()).map(x => x.kind).sort()).toEqual(["comment", "log"]);
    const r = await comment(id, a, "Secret", [pic(jpeg(), "about.txt")]);
    expect(r.status).toBe(400);
    expect(await n("media")).toBe(2);
  });
  it("one bad file refuses the whole comment with the Logs block's words, and gives the text back", async () => {
    const [a] = await signedIn("tester"), id = await request({ status: "accepted" });
    for (const [files, why] of [[[log(zip(["logs/boot.log", "run.sh"]))], "this one has something else"], [[pic(jpeg()), log(new Uint8Array(20).fill(1), "x.zip")], "Logs can be File Transfer"], [[log(new Uint8Array(100), "board.dtb")], "That file is not a device tree"], [[log(new Uint8Array(11 * 1024 * 1024), "big.zip")], "A log file can be 10 MB at most."]]) {
      const r = await comment(id, a, "My <long> words\nof an hour", files), t = await r.text();
      expect(r.status, why).toBe(400);
      expect(t).toContain(why);
      expect(t).toContain("Your comment was not saved, nor any file picked with it. This is what you wrote:");
      expect(t).toContain('<blockquote class="exact unsaved">My &lt;long&gt; words\nof an hour</blockquote>');
      expect(t).toContain('data-copy="My &lt;long&gt; words\nof an hour"');
    }
    expect([await n("comments"), await n("media"), await n("follows")]).toEqual([0, 0, 0]);
  });
  it("no room on the item, at first and for good, and the day's uploads refuse it in today's words", async () => {
    const [a, aid] = await signedIn("tester"), id = await request({ status: "accepted", kind: "bug" }), [, old] = await signedIn("old");
    const fill = (from, to, who = old, at = 1) => env.DB.batch(Array.from({ length: to - from }, (_, i) => env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at) VALUES (?, ?, ?, 'x', 1, ?, 'log', 'a', ?)").bind(`l/${who}-${from + i}`, id, who, 100 + from + i, at)));
    await fill(0, 9);
    let r = await comment(id, a, "Two", [log(), log()]);
    expect([r.status, await r.text()]).toEqual([400, expect.stringContaining("There is room for 1 more log file here, and you picked 2.")]);
    await fill(9, 10);
    r = await comment(id, a, "One", [log()]);
    expect([r.status, await r.text()]).toEqual([400, expect.stringContaining("This item has no room for more log files.")]);
    // With no log it is a comment like any other
    expect((await comment(id, a, "Words")).status).toBe(303);
    await fill(10, 50);
    await env.DB.prepare("INSERT INTO events (request_id, text, person_id, created_at) VALUES (?, 'kai asked for your logs', ?, 5)").bind(id, old).run();
    r = await comment(id, a, "One", [log()]);
    expect(await r.text()).toContain("This item has 50 log files, the most it can have.");
    const other = await request({ status: "accepted" });
    await fill(50, 79, aid, Date.now());
    // A picture beside it counts too
    r = await comment(other, a, "Too many", [pic(jpeg()), log()]);
    expect([r.status, await r.text()]).toEqual([429, expect.stringContaining("That is a day&#39;s uploads. You can add more tomorrow.")]);
    expect((await comment(other, a, "Just fits", [log()])).status).toBe(303);
    expect(await n("comments")).toBe(2);
  });
  it("a blocked person and a closed post are refused as before; a log needs words, and makes \"same here\" a comment", async () => {
    const [a, aid] = await signedIn("tester"), id = await request({ status: "accepted" }), shut = await request({ status: "closed" });
    let r = await comment(shut, a, "Late", [log()]);
    expect([r.status, await r.text()]).toEqual([400, expect.stringContaining("This request takes no more comments.")]);
    r = await comment(id, a, " ", [log()]);
    expect([r.status, await r.text()]).toEqual([400, expect.stringContaining("Write a few words too: a comment needs text.")]);
    expect((await comment(id, a, " ")).status).toBe(303);
    expect((await comment(id, a, "Same here", [log()])).status).toBe(303);
    expect(await n("comments")).toBe(1);
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(aid).run();
    r = await comment(id, a, "Again", [log()]);
    expect([r.status, await r.text()]).toEqual([403, expect.stringContaining("You cannot comment here.")]);
    expect(await n("media")).toBe(1);
  });
  it("stays under Logs when its comment is hidden, for who may open it", async () => {
    const [a] = await signedIn("tester"), id = await request({ status: "accepted", kind: "bug" });
    await comment(id, a, "Here", [pic(jpeg()), log()]);
    await env.DB.prepare("UPDATE comments SET hidden = 1").run();
    const [l] = (await logs()).filter(x => x.kind === "log"), [p] = (await logs()).filter(x => x.kind === "comment");
    expect([(await call(`/board/media/${l.key}`, { cookie: a })).status, (await call(`/board/media/${p.key}`, { cookie: a })).status]).toEqual([200, 404]);
    expect(await page(id, a)).toContain("logs.zip</a>");
  });
  it("a store that does not take the log keeps the comment, and says so", async () => {
    const [a] = await signedIn("tester"), id = await request({ status: "accepted" });
    const r = await comment(id, a, "Here", [log()], { MEDIA: { put: async () => { throw new Error("R2"); } } });
    expect(r.headers.get("set-cookie")).toContain("zb_ok=commented-no-logs");
    expect([await n("comments"), await n("media"), await n("follows")]).toEqual([1, 0, 0]);
    expect(await (await call("/board/board.js")).text()).toContain('"commented-no-logs": T(');
  });
});

describe("pictures in comments", () => {
  it("up to 3, cleaned, shown with the comment", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const r = await comment(id, a, "Like this:", [pic(jpeg()), pic(png(), "b.png", "image/png"), pic(jpeg()), pic(jpeg())]);
    expect(r.status).toBe(303);
    const rows = (await env.DB.prepare("SELECT key, comment_id, type FROM media ORDER BY slot").all()).results;
    expect(rows.length).toBe(3);
    expect(rows.every(x => x.comment_id)).toBe(true);
    const h = await page(id);
    for (const x of rows) expect(h).toContain(`/board/media/${x.key}`);
    const got = new Uint8Array(await (await call(`/board/media/${rows[0].key}`)).arrayBuffer());
    expect(new TextDecoder("latin1").decode(got)).not.toContain("GPS-21.5S");
  });
  it("refuses a file that is not a picture, and keeps no comment for it", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    const r = await comment(id, a, "See this", [pic(new Uint8Array([1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16]), "x.jpg")]);
    expect(r.status).toBe(400);
    expect((await one("SELECT COUNT(*) AS n FROM comments")).n).toBe(0);
  });
  it("a hidden comment's pictures are not served", async () => {
    const [a] = await signedIn("author");
    const id = await request({ status: "accepted" });
    await comment(id, a, "Pic", [pic(jpeg())]);
    await env.DB.prepare("UPDATE comments SET hidden = 1").run();
    const key = (await one("SELECT key FROM media")).key;
    expect((await call(`/board/media/${key}`)).status).toBe(404);
  });
});
