// Uploads: pictures lose what phones hide in them (place, phone, time) but keep
// their turn; log archives may not hide programs or paths outside the folder;
// a device tree must read as one; one person uploads at most 30 files and 60 MB a day
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, signedIn, request } from "./helpers.js";
import { jpeg, png, webp, zip, tarGz, dtb } from "./fixtures.js";

beforeEach(wipe);
const post = (path, cookie, f) => { const fd = new FormData(); fd.append("file", f);
  return worker.fetch(new Request("https://zyperos.com" + path, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} }); };
const stored = async () => new Uint8Array(await (await env.MEDIA.get((await env.DB.prepare("SELECT key FROM media ORDER BY created_at DESC").first()).key)).arrayBuffer());
const has = (bytes, s) => new TextDecoder("latin1").decode(bytes).includes(s);
const mine = async () => { const [c, p] = await signedIn("sami"); return [c, await request({ status: "accepted", kind: "bug", person_id: p })]; };

describe("picture metadata", () => {
  it("a JPEG keeps its picture and its turn, and loses the place, the comment and the rest of Exif", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/media`, c, new File([jpeg()], "p.jpg"))).status).toBe(303);
    const b = await stored();
    expect(has(b, "GPS-21.5S")).toBe(false);
    expect(has(b, "Sami's phone")).toBe(false);
    expect([b[0], b[1]]).toEqual([0xff, 0xd8]);
    expect(has(b, "Exif")).toBe(true);
    // Orientation 6 (turned) kept, so a phone picture shows upright
    const i = [...b].findIndex((x, k) => x === 0x01 && b[k + 1] === 0x12);
    expect(b[i + 9]).toBe(6);
    expect([...b.slice(-7)]).toEqual([0x12, 0x34, 0xff, 0x00, 0x56, 0xff, 0xd9]);
  });
  it("a PNG loses its text and time chunks", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/media`, c, new File([png()], "p.png"))).status).toBe(303);
    const b = await stored();
    expect(has(b, "GPS-21.5S")).toBe(false); expect(has(b, "tIME")).toBe(false); expect(has(b, "IDAT")).toBe(true); expect(has(b, "IEND")).toBe(true);
  });
  it("a WebP loses its Exif and XMP, with its header's flags and size right", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/media`, c, new File([webp()], "p.webp"))).status).toBe(303);
    const b = await stored();
    expect(has(b, "GPS-21.5S")).toBe(false); expect(has(b, "EXIF")).toBe(false); expect(has(b, "VP8 ")).toBe(true);
    expect(b[20] & 0x0c).toBe(0);
    expect(b[4] | b[5] << 8 | b[6] << 16).toBe(b.length - 8);
  });
  it("a picture that does not read as one is refused", async () => {
    const [c, id] = await mine();
    const bad = new Uint8Array(500); bad.set([0xff, 0xd8, 0xff, 0xe0]);
    expect((await post(`/board/${id}/media`, c, new File([bad], "p.jpg"))).status).toBe(400);
  });
});

describe("log archives", () => {
  it("a .zip or .tar.gz of log files is taken", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log", "logs/wifi.log"])], "logs.zip"))).status).toBe(303);
    expect((await post(`/board/${id}/logs`, c, new File([await tarGz(["zyperos-logs/about.txt", "zyperos-logs/boot-1.log"])], "zyperos-logs.tar.gz"))).status).toBe(303);
    // A port's folder may carry any name: only files are checked by their ending
    expect((await post(`/board/${id}/logs`, c, new File([zip(["ports/doom.sh/", "ports/doom.sh/log.txt", "wifi.log.1"])], "ports.zip"))).status).toBe(303);
  });
  it("an archive with a program, a script or a path outside its folder is refused", async () => {
    const [c, id] = await mine();
    for (const [f, n] of [[zip(["logs/boot.log", "logs/viewer.exe"]), "a.zip"], [zip(["../../.bashrc"]), "b.zip"], [zip(["/etc/x.log"]), "c.zip"],
      [await tarGz(["logs/boot.log", "logs/run.sh"]), "d.tar.gz"], [zip(["Logs/OPEN-ME.LNK"]), "e.zip"]]) {
      const r = await post(`/board/${id}/logs`, c, new File([f], n));
      expect(r.status, n).toBe(400);
      expect(await r.text()).toContain("only log files");
    }
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM media").first()).n).toBe(0);
  });
  it("a .zip that cannot be read is refused", async () => {
    const [c, id] = await mine();
    const b = new Uint8Array(2000); b.set([0x50, 0x4b, 0x03, 0x04]);
    expect((await post(`/board/${id}/logs`, c, new File([b], "x.zip"))).status).toBe(400);
  });
});

describe("device trees", () => {
  const get = (path, cookie) => worker.fetch(new Request("https://zyperos.com" + path, { headers: { Cookie: cookie } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
  it("a board's .dtb or .dtbo is taken as it is, kept with the logs and opened as a download", async () => {
    const [c, id] = await mine();
    const t = dtb();
    expect((await post(`/board/${id}/logs`, c, new File([t], "rk3326-r36s-linux.dtb"))).status).toBe(303);
    // A copy read off a partition: zeros after the tree
    expect((await post(`/board/${id}/logs`, c, new File([dtb({ tail: new Array(512).fill(0) })], "panel.dtbo"))).status).toBe(303);
    const rows = (await env.DB.prepare("SELECT key, name, kind, type FROM media ORDER BY created_at").all()).results;
    expect(rows.map(r => [r.name, r.kind, r.type])).toEqual([["rk3326-r36s-linux.dtb", "log", "application/octet-stream"], ["panel.dtbo", "log", "application/octet-stream"]]);
    expect([...await stored()]).toEqual([...dtb({ tail: new Array(512).fill(0) })]);
    const r = await get("/board/media/" + rows[0].key, c);
    expect(r.status).toBe(200);
    expect(r.headers.get("content-disposition")).toBe('attachment; filename="rk3326-r36s-linux.dtb"');
    expect([...new Uint8Array(await r.arrayBuffer())]).toEqual([...t]);
  });
  it("a logs archive may hold the board's device tree beside the logs", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log", "stock/rk3326-r36s-linux.dtb"])], "logs.zip"))).status).toBe(303);
    expect((await post(`/board/${id}/logs`, c, new File([await tarGz(["zyperos-logs/boot.log", "zyperos-logs/overlays/panel.DTBO"])], "zyperos-logs.tar.gz"))).status).toBe(303);
    // Only the ending counts: a program named like a tree's folder is still refused
    const r = await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log", "stock.dtb/run.sh"])], "x.zip"));
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("only log files (.log, .txt) and device trees (.dtb, .dtbo)");
  });
  it("a file named .dtb that is not a device tree is refused by its first bytes", async () => {
    const [c, id] = await mine();
    const head = dtb(); head[7] += 8; // a size past the file's end
    const old = dtb(); old[23] = 16; // version 16
    for (const [f, n] of [[new TextEncoder().encode("boot ok\n"), "a.dtb"], [zip(["logs/boot.log"]), "b.dtb"], [png(), "c.dtbo"],
      [await tarGz(["zyperos-logs/boot.log"]), "d.dtb"], [dtb({ tail: [0x4d, 0x5a] }), "e.dtb"], [head, "f.dtb"], [old, "g.dtb"]]) {
      const r = await post(`/board/${id}/logs`, c, new File([f], n));
      expect(r.status, n).toBe(400);
      expect(await r.text(), n).toContain("not a device tree");
    }
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM media").first()).n).toBe(0);
  });
  it("a device tree is 1 MB at most, and one with another name is no log", async () => {
    const [c, id] = await mine();
    const big = await post(`/board/${id}/logs`, c, new File([dtb({ tail: new Array(1024 * 1024).fill(0) })], "big.dtb"));
    expect(big.status).toBe(400);
    expect(await big.text()).toContain("1 MB at most");
    const other = await post(`/board/${id}/logs`, c, new File([dtb()], "board.bin"));
    expect(other.status).toBe(400);
    expect(await other.text()).toContain("or a device tree (.dtb, .dtbo)");
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM media").first()).n).toBe(0);
  });
});

describe("what the review found", () => {
  it("a tar's links, PAX records and huge long names are refused", async () => {
    const [c, id] = await mine();
    for (const [e, n] of [[[{ name: "logs/boot.log", type: "2", data: "" }], "link"], [[{ name: "PaxHeader", type: "x", data: "30 path=logs/run.exe\n" }, "logs/boot.log"], "pax"],
      [[{ name: "././@LongLink", type: "L", data: "a".repeat(5000) + ".log" }, "x"], "long"]]) {
      expect((await post(`/board/${id}/logs`, c, new File([await tarGz(e)], n + ".tar.gz"))).status, n).toBe(400);
    }
  });
  it("a zip's links, a local name that differs, and names a log never has are refused", async () => {
    const [c, id] = await mine();
    for (const [z, n] of [[zip(["logs/boot.log"], { attrs: 0xa1ff0000 }), "symlink"], [zip(["logs/boot.log"], { local: ["logs/boot.exe"] }), "differs"],
      [zip(["logs/evil.exe."]), "dot"], [zip(["logs/a.log\u0000.exe"]), "nul"], [zip(["logs/notes.docx"]), "other"], [zip(["zyperos-logs.tar.gz"]), "nested"]]) {
      expect((await post(`/board/${id}/logs`, c, new File([z], n + ".zip"))).status, n).toBe(400);
    }
  });
  it("a zip's second name, a file its index does not list, and a Mac zip's trailers", async () => {
    const [c, id] = await mine();
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log"], { unicode: "logs/boot.exe" })], "u.zip"))).status).toBe(400);
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log"], { hidden: ["logs/run.exe"] })], "h.zip"))).status).toBe(400);
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log"], { uncounted: ["logs/run.exe"] })], "n.zip"))).status).toBe(400);
    const tail = zip(["logs/boot.log"]), more = new Uint8Array(tail.length + 4); more.set(tail);
    expect((await post(`/board/${id}/logs`, c, new File([more], "t.zip"))).status).toBe(400);
    expect((await post(`/board/${id}/logs`, c, new File([zip(["logs/boot.log", "__MACOSX/logs/._boot.log"], { descriptor: true })], "mac.zip"))).status).toBe(303);
  });
  it("a JPEG loses what follows its end and segments a picture does not need; PNG and WebP keep only picture chunks", async () => {
    const [c, id] = await mine();
    const j = jpeg(); const tail = new TextEncoder().encode("GPS-AFTER-END");
    const withTail = new Uint8Array(j.length + tail.length); withTail.set(j); withTail.set(tail, j.length);
    await post(`/board/${id}/media`, c, new File([withTail], "p.jpg"));
    expect(has(await stored(), "GPS-AFTER-END")).toBe(false);
    const pg = png(); const priv = new Uint8Array([0, 0, 0, 8, ...new TextEncoder().encode("gpSsGPS-PRIV"), 0, 0, 0, 0]);
    const p2 = new Uint8Array(pg.length + priv.length); p2.set(pg.subarray(0, 33)); p2.set(priv, 33); p2.set(pg.subarray(33), 33 + priv.length);
    await post(`/board/${id}/media`, c, new File([p2], "p.png"));
    expect(has(await stored(), "GPS-PRIV")).toBe(false);
  });
  it("uploads at the same moment stop at the day's 30 files", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    for (let i = 0; i < 28; i++) await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES (?, ?, ?, 'x', 1, ?, 'log', ?)").bind("l/x/" + i, id, p, 200 + i, Date.now()).run();
    const id2 = await request({ status: "accepted", kind: "bug", person_id: p });
    await Promise.all([0, 1, 2, 3, 4].map(i => post(`/board/${id2}/logs`, c, new File([new TextEncoder().encode("boot ok " + i)], `b${i}.log`))));
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM media WHERE person_id = ?").bind(p).first()).n).toBeLessThanOrEqual(30);
  });
});

describe("a day's uploads", () => {
  it("stop at 60 MB or 30 files a person, across requests", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", kind: "bug", person_id: p });
    await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES ('l/1/a', ?, ?, 'x', ?, 100, 'log', ?)").bind(id, p, 59 * 1048576, Date.now()).run();
    const r = await post(`/board/${id}/logs`, c, new File([new Uint8Array(2 * 1048576).fill(65)], "big.txt"));
    expect(r.status).toBe(429);
    expect(await r.text()).toContain("tomorrow");
    await env.DB.prepare("UPDATE media SET size = 1, created_at = ?").bind(Date.now() - 2 * 86400000).run();
    expect((await post(`/board/${id}/media`, c, new File([png()], "p.png"))).status).toBe(303);
  });
});
