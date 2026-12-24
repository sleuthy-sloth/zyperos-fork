// Logs on a bug: added any time by the people it affects, seen by them and
// developers only, asked for by a developer, with how to get them
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, call, signedIn, request, person, vote } from "./helpers.js";
import { tarGz, zip } from "./fixtures.js";

beforeEach(wipe);
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
const GZ = [0x1f, 0x8b, 0x08, 0], ZIP = [0x50, 0x4b, 0x03, 0x04];
// Real archives (the checks read inside them); other bytes padded to the size
const GZB = await tarGz(["zyperos-logs/boot.log", "zyperos-logs/about.txt"]), ZIPB = zip(["logs/boot.log"]);
const file = (bytes, name, size) => {
  const real = bytes === GZ ? GZB : bytes === ZIP ? ZIPB : null;
  if (real && !size) return new File([real], name);
  const b = new Uint8Array(size || 2000); if (Array.isArray(bytes)) b.set(real || bytes); else b.set(new TextEncoder().encode(bytes)); return new File([b], name);
};
const textFile = (s, name) => new File([new TextEncoder().encode(s)], name);
async function addLog(id, cookie, f) {
  const fd = new FormData(); fd.append("file", f);
  return worker.fetch(new Request(`https://zyperos.com/board/${id}/logs`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }),
    { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
}
const get = (path, cookie) => worker.fetch(new Request("https://zyperos.com" + path, { headers: cookie ? { Cookie: cookie } : {} }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });

describe("adding logs", () => {
  it("the reporter adds the Download logs file, a .gz, a .zip or a text log", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    for (const f of [file(GZ, "zyperos-logs.tar.gz"), file(ZIP, "logs.zip"), textFile("boot ok\nwifi up\n", "zyperos-setup.txt")]) expect((await addLog(id, c, f)).status).toBe(303);
    expect((await env.DB.prepare("SELECT name FROM media WHERE kind = 'log' ORDER BY created_at").all()).results.map(r => r.name)).toEqual(["zyperos-logs.tar.gz", "logs.zip", "zyperos-setup.txt"]);
  });
  it("anyone signed in can add theirs, later too, and follows it from then on; a blocked person cannot", async () => {
    const id = await request({ status: "progress", kind: "bug" });
    const [v, vid] = await signedIn("voter");
    await vote(id, vid);
    expect((await addLog(id, v, file(GZ, "mine.tar.gz"))).status).toBe(303);
    const [s, sid] = await signedIn("stranger");
    expect(await (await get(`/board/${id}`, s)).text()).toContain(`action="/board/${id}/logs"`);
    for (let i = 0; i < 2; i++) expect((await addLog(id, s, file(GZ, "x.tar.gz"))).status).toBe(303);
    expect((await env.DB.prepare("SELECT person_id FROM follows WHERE request_id = ?").bind(id).all()).results.filter(x => x.person_id === sid)).toHaveLength(1);
    const [b, bid] = await signedIn("blocked");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(bid).run();
    const r = await addLog(id, b, file(GZ, "x.tar.gz"));
    expect([r.status, await r.text()]).toEqual([403, expect.stringContaining("You cannot add logs here.")]);
    expect(await (await get(`/board/${id}`, b)).text()).not.toContain(`action="/board/${id}/logs"`);
  });
  it("an idea takes the files a bug takes, from the same people, and keeps them as private", async () => {
    const [c, p] = await signedIn("sami"), [v, vid] = await signedIn("voter"), [s] = await signedIn("stranger");
    const id = await request({ status: "accepted", kind: "idea", person_id: p });
    const page = async cookie => (await get(`/board/${id}`, cookie)).text();
    // A visitor sees the way in: sign in. Anyone signed in has the button
    let t = await page();
    expect(t).toContain("Add files");
    expect(t).toContain("Sign in to add your files");
    expect(t).not.toContain("No logs yet.");
    t = await page(s);
    expect(t).not.toContain("follow it first");
    expect(t).toContain(`action="/board/${id}/logs"`);
    await vote(id, vid);
    for (const k of [c, v]) expect(await page(k)).toContain(`action="/board/${id}/logs"`);
    expect((await addLog(id, c, file(ZIP, "stock-dtb.zip"))).status).toBe(303);
    expect((await addLog(id, v, textFile("boot ok\n", "boot.txt"))).status).toBe(303);
    // Each sees their own; a stranger sees how many there are, and opens none
    expect(await page(c)).toContain("stock-dtb.zip");
    expect(await page(v)).not.toContain("stock-dtb.zip");
    t = await page(s);
    expect(t).toContain("2 log files");
    expect(t).not.toContain("stock-dtb.zip");
    const m = await one("SELECT key FROM media WHERE name = 'stock-dtb.zip'");
    expect((await get(`/board/media/${m.key}`, s)).status).not.toBe(200);
  });
  it("refuses an HTML page, a binary that is not an archive, 11 MB, and an 11th log", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    expect((await addLog(id, c, file([0x7f, 0x45, 0x4c, 0x46, 2, 1, 1, 0, 0, 0, 3, 0, 0xb7], "a.log"))).status).toBe(400);
    expect((await addLog(id, c, file(GZ, "big.tar.gz", 11 * 1024 * 1024))).status).toBe(400);
    for (let i = 0; i < 10; i++) await addLog(id, c, file(GZ, `l${i}.tar.gz`));
    const r = await addLog(id, c, file(GZ, "one-more.tar.gz"));
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("no room for more log files");
  });
  it("drops the zero bytes at a text log's end, and says what is wrong with one that has them inside", async () => {
    const [c, p] = await signedIn("sami"), id = await request({ status: "accepted", kind: "bug", person_id: p });
    const kept = async () => { const m = await one("SELECT key, size FROM media WHERE kind = 'log' ORDER BY slot DESC"); return [m.size, await (await env.MEDIA.get(m.key)).text()]; };
    // Short, and one whose padding fills a block
    for (const [text, zeros] of [["U-Boot 2026\nboot ok\n", 1], ["boot ok\n", 512], ["a line\n".repeat(3000), 4096]]) {
      expect((await addLog(id, c, textFile(text + "\0".repeat(zeros), "uboot.log"))).status).toBe(303);
      expect(await kept()).toEqual([text.length, text]);
    }
    const refused = async (f, why) => { const r = await addLog(id, c, f); expect(r.status, f.name).toBe(400); expect(await r.text(), f.name).toContain(why); };
    await refused(textFile("boot\0ok\n", "a.log"), "it has zero bytes in it. Save it as text (UTF-8), or put it in a .zip.");
    await refused(textFile("boot\0ok\n\0\0\0", "b.txt"), "it has zero bytes in it");
    // Text as Windows saves it (UTF-16)
    await refused(new File([new Uint8Array([0xff, 0xfe, 0x62, 0, 0x6f, 0])], "c.txt"), "it has zero bytes in it");
    await refused(textFile("\0".repeat(2048), "d.log"), "This file is empty: it holds only zero bytes.");
    await refused(file([1, 2, 3], "dump.bin"), "Logs can be File Transfer&#39;s Download logs file (.tar.gz), a .zip, a .txt or .log file, or a device tree (.dtb, .dtbo).");
    expect((await one("SELECT COUNT(*) AS n FROM media")).n).toBe(3);
    // An archive keeps every byte, under any name: a .zip ends with zero bytes of its own
    expect((await addLog(id, c, new File([ZIPB], "zyperos.log"))).status).toBe(303);
    expect((await kept())[0]).toBe(ZIPB.length);
  });
  describe("the places for log files", () => {
    const askFor = (id, m, need = "logs") => call(`/board/${id}/ask`, { method: "POST", cookie: m, form: { need } });
    const fill = (id, person, n, at = Date.now()) => n && env.DB.batch(Array.from({ length: n }, (_, i) => env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at) SELECT ?, ?, ?, 'x', 1, 100 + (SELECT COUNT(*) FROM media WHERE request_id = ?2 AND kind = 'log'), 'log', 'x.log', ?").bind(`l/${id}/${at}-${i}-${Math.random()}`, id, person, at)));
    async function bug() {
      const [c, p] = await signedIn("sami"), [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
      return { c, p, m, id: await request({ status: "accepted", kind: "bug", person_id: p }), other: await person("old") };
    }
    const says = async (id, c) => (await get(`/board/${id}`, c)).text();
    const small = n => textFile("ok", `l${n}.log`);
    it("are 10 without an ask; the page says how many are left, and when there are none, what to do", async () => {
      const { c, id, other, m } = await bug();
      expect(await says(id, c)).toContain("There is room for 10 more log files here. A .zip counts as one.");
      await fill(id, other, 9);
      expect(await says(id, c)).toContain("There is room for 1 more log file here.");
      expect((await addLog(id, c, small(1))).status).toBe(303);
      const t = await says(id, c);
      expect(t).toContain("This item has no room for more log files. Write a comment, and ask a maintainer to ask you for your logs again: that makes room for 10 more.");
      expect(t).not.toContain('id="logf"');
      // An ask for something else is no ask for logs
      await askFor(id, m, "board");
      expect((await addLog(id, c, small(2))).status).toBe(400);
    });
    it("are 10 more from each new ask for logs, whatever was asked with them, 50 in all", async () => {
      const { c, id, other, m } = await bug(), t0 = Date.now(), clock = vi.spyOn(Date, "now");
      let have = 0;
      for (let ask = 0; ask < 6; ask++) {
        clock.mockReturnValue(t0 + ask * 1000);
        if (ask) await askFor(id, m, ask % 2 ? "logs" : "version,logs");
        clock.mockReturnValue(t0 + ask * 1000 + 500);
        const left = ask < 5 ? 10 : 0;
        if (left) expect(await says(id, c), `ask ${ask}`).toContain(`There is room for ${left} more log files here.`);
        await fill(id, other, left, t0 + ask * 1000 + 500);
        have += left;
        expect((await addLog(id, c, small(ask))).status, `ask ${ask}`).toBe(400);
      }
      expect(have).toBe(50);
      expect(await says(id, c)).toContain("This item has 50 log files, the most it can have. Write a comment, and a maintainer says where to send more.");
      clock.mockRestore();
    });
    it("do not add up over asks that nobody used, and an ask that was answered still counts", async () => {
      const { c, id, other, m } = await bug(), t0 = Date.now(), clock = vi.spyOn(Date, "now").mockReturnValue(t0);
      await askFor(id, m); await askFor(id, m);
      expect(await says(id, c)).toContain("There is room for 10 more log files here.");
      await fill(id, other, 10, t0 + 1);
      clock.mockReturnValue(t0 + 2000);
      await askFor(id, m);
      clock.mockReturnValue(t0 + 3000);
      expect((await addLog(id, c, small(1))).status).toBe(303);
      expect((await one("SELECT asked FROM requests WHERE id = ?", id)).asked).toBeNull();
      expect(await says(id, c)).toContain("There is room for 9 more log files here.");
      clock.mockRestore();
    });
    it("more files than places are refused together, with the way out", async () => {
      const { c, id, other } = await bug();
      await fill(id, other, 8);
      const fd = new FormData();
      for (let i = 0; i < 3; i++) fd.append("file", small(i));
      const r = await worker.fetch(new Request(`https://zyperos.com/board/${id}/logs`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: c } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
      expect(r.status).toBe(400);
      expect(await r.text()).toContain("There is room for 2 more log files here, and you picked 3. Put them in one .zip: it counts as one file.");
      expect((await one("SELECT COUNT(*) AS n FROM media")).n).toBe(8);
    });
    it("no name, comment or other line of the history passes for an ask", async () => {
      const { c, id, other } = await bug();
      await fill(id, other, 10, 1);
      for (const text of ["x asked for your logs answered", "x asked for your logs (y)", "Done means: added \"asked for your logs\"", "x asked for your logs, a pony", "asked for your logs"]) await env.DB.prepare("INSERT INTO events (request_id, text, created_at) VALUES (?, ?, ?)").bind(id, text, Date.now()).run();
      expect((await addLog(id, c, small(1))).status).toBe(400);
      expect(await says(id, c)).toContain("no room for more log files");
    });
  });
  it("cleans the file name", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await addLog(id, c, file(GZ, "../../<script>logs.tar.gz"));
    expect((await one("SELECT name FROM media WHERE kind = 'log'")).name).toBe("script-logs.tar.gz");
  });
});

describe("who sees logs", () => {
  it("the uploader and developers download them, as a file; the public sees only that they exist", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await addLog(id, c, textFile("<html><script>alert(1)</script>", "x.log"));
    const key = (await one("SELECT key FROM media WHERE kind = 'log'")).key;
    const mine = await get("/board/media/" + key, c);
    expect(mine.status).toBe(200);
    expect(mine.headers.get("content-disposition")).toBe('attachment; filename="x.log"');
    expect(mine.headers.get("content-type")).toBe("application/octet-stream");
    expect(mine.headers.get("cache-control")).toBe("private, no-store");
    const [d, did] = await signedIn("kai", { github: "kai-dev" });
    expect((await get("/board/media/" + key, d)).status).toBe(404);
    await env.DB.batch([env.DB.prepare("INSERT INTO claims (request_id, approved, last_activity, created_at) VALUES (?, 1, 1, 1)").bind(id),
      env.DB.prepare("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)").bind(id, did)]);
    expect((await get("/board/media/" + key, d)).status).toBe(200);
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await get("/board/media/" + key, m)).status).toBe(200);
    expect((await get("/board/media/" + key)).status).toBe(404);
    const [s] = await signedIn("other");
    expect((await get("/board/media/" + key, s)).status).toBe(404);
    const page = await (await get(`/board/${id}`)).text();
    expect(page).toContain("1 log file");
    expect(page).not.toContain(key);
  });
});

describe("how to get them, and asking for them", () => {
  it("a bug's page says how to get your logs; the form says logs come after Send", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    const t = await (await get(`/board/${id}`, c)).text();
    expect(t).toContain("How to get your logs");
    expect(t).toContain("Download logs");
    expect(t).toContain("Last Restart");
    expect(await (await call("/board/new?kind=bug")).text()).toContain("Your logs and pictures, after you send");
  });

  it("the form says beside Send that files are added on the next page, signed out and signed in", async () => {
    const [c] = await signedIn("sami");
    const foot = t => t.match(/<div class="formfoot">[\s\S]*?<\/button><\/div>/)[0];
    for (const cookie of ["", c]) {
      const bug = foot(await (await get("/board/new?kind=bug", cookie)).text());
      expect(bug).toContain("You add pictures, videos and logs on the next page, after you send.");
      expect(bug.indexOf("on the next page")).toBeLessThan(bug.indexOf(">Send</button>"));
      expect(foot(await (await get("/board/new?kind=idea", cookie)).text())).toContain("You add pictures, videos and files on the next page, after you send.");
    }
  });
});

describe("signed out", () => {
  it("a bug shows how to get logs and a way to sign in to add them", async () => {
    const id = await request({ status: "accepted", kind: "bug" });
    const t = await (await get(`/board/${id}`)).text();
    expect(t).toContain("How to get your logs");
    expect(t).toContain("Sign in to add your logs");
  });
});

describe("who reads the logs: a developer's GitHub account 30 days old, or let in", () => {
  async function bugWithLog(opts = {}) {
    const [rc, rp] = await signedIn("reporter");
    const id = await request({ status: "accepted", kind: "bug", person_id: rp, needs_design: opts.design ? 1 : 0 });
    await addLog(id, rc, file(GZ, "zyperos-logs.tar.gz"));
    const key = (await one("SELECT key FROM media WHERE kind = 'log'")).key;
    return { id, key, rc };
  }
  const claim = (id, c) => call(`/board/${id}/claim`, { method: "POST", cookie: c });
  it("a developer on the claim with an older GitHub account reads them, and the reporter sees who did", async () => {
    const { id, key, rc } = await bugWithLog();
    const [d] = await signedIn("olddev", { github: "olddev" });
    await claim(id, d);
    expect((await get(`/board/media/${key}`, d)).status).toBe(200);
    expect(await (await get(`/board/${id}`, rc)).text()).toContain("Downloaded by olddev");
  });
  it("a new GitHub account is told why and when, and a maintainer can let it in", async () => {
    const { id, key } = await bugWithLog();
    const [d, did] = await signedIn("newdev", { github: "newdev", githubDays: 10 });
    await claim(id, d);
    const r = await get(`/board/media/${key}`, d);
    expect(r.status).toBe(403);
    expect(await r.text()).toContain("Logs open for developers whose GitHub account is 30 days old, or once a maintainer lets you in. Yours is 10 days old.");
    expect(await (await get(`/board/${id}`, d)).text()).toContain("Logs open for developers whose GitHub account is 30 days old");
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect(await (await get(`/board/${id}`, m)).text()).toContain("Let newdev read logs");
    expect((await call(`/board/${id}/logs/allow`, { method: "POST", cookie: m, form: { person: String(did) } })).status).toBe(303);
    expect((await get(`/board/media/${key}`, d)).status).toBe(200);
  });
  it("a claim still waiting for a maintainer opens no logs, and says so", async () => {
    const { id, key } = await bugWithLog({ design: true });
    const [d] = await signedIn("olddev", { github: "olddev" });
    await claim(id, d);
    const r = await get(`/board/media/${key}`, d);
    expect(r.status).toBe(403);
    expect(await r.text()).toContain("The logs open once a maintainer approves your claim.");
  });
  it("only a maintainer lets someone in", async () => {
    const { id } = await bugWithLog();
    const [d, did] = await signedIn("newdev", { github: "newdev", githubDays: 10 });
    expect((await call(`/board/${id}/logs/allow`, { method: "POST", cookie: d, form: { person: String(did) } })).status).toBe(404);
    expect(await one("SELECT logs_ok FROM people WHERE id = ?", did)).toEqual({ logs_ok: 0 });
  });
});

