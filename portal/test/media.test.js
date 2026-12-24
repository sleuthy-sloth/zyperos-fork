import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, signedIn, request } from "./helpers.js";
import worker from "../src/index.js";
import { jpeg, png, webp, mp4 } from "./fixtures.js";

beforeEach(wipe);
const JPEG = [0xff, 0xd8, 0xff, 0xe0], PNG = [0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a];
const WEBP = [0x52, 0x49, 0x46, 0x46, 0, 0, 0, 0, 0x57, 0x45, 0x42, 0x50];
// Real pictures (the upload reads them through), padded to the size
const file = (head, size = 1000, name = "a.jpg", type = "image/jpeg") => {
  const real = head === JPEG ? jpeg() : head === PNG ? png() : head === WEBP ? webp() : new Uint8Array(head);
  const b = new Uint8Array(Math.max(size, real.length)); b.set(real); return new File([b], name, { type });
};
async function upload(id, cookie, f) {
  const fd = new FormData(); fd.append("file", f);
  return worker.fetch(new Request(`https://zyperos.com/board/${id}/media`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: cookie } }),
    { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
}
const get = (path, cookie) => worker.fetch(new Request("https://zyperos.com" + path, { headers: cookie ? { Cookie: cookie } : {} }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });

describe("pictures", () => {
  it("JPEG, PNG and WebP from the author, by their first bytes", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    for (const f of [file(JPEG), file(PNG, 900, "b.png", "image/png"), file(WEBP, 800, "c.webp", "image/webp")]) expect((await upload(id, c, f)).status).toBe(303);
    const rows = (await env.DB.prepare("SELECT key, type FROM media WHERE request_id = ? ORDER BY created_at").bind(id).all()).results;
    expect(rows.map(r => r.type)).toEqual(["image/jpeg", "image/png", "image/webp"]);
    const r = await get("/board/media/" + rows[0].key);
    expect(r.status).toBe(200);
    expect(r.headers.get("content-type")).toBe("image/jpeg");
    expect(r.headers.get("cache-control")).toBe("public, max-age=3600, must-revalidate");
    expect(await (await get(`/board/${id}`)).text()).toContain(`src="/board/media/${rows[0].key}"`);
  });
  it("the page marks its pictures and videos, and its comments', for the viewer; the links stay the files", async () => {
    const [c, p] = await signedIn("sami");
    const id = await request({ status: "accepted", person_id: p });
    expect((await upload(id, c, file(PNG, 900, "b.png", "image/png"))).status).toBe(303);
    expect((await upload(id, c, new File([mp4()], "v.mp4", { type: "video/mp4" }))).status).toBe(303);
    const fd = new FormData(); fd.append("body", "The board, closer."); fd.append("pics", new File([jpeg()], "c.jpg", { type: "image/jpeg" }));
    await worker.fetch(new Request(`https://zyperos.com/board/${id}/comment`, { method: "POST", body: fd, headers: { Origin: "https://zyperos.com", Cookie: c } }), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} });
    const keys = (await env.DB.prepare("SELECT key, kind FROM media WHERE request_id = ? ORDER BY created_at").bind(id).all()).results;
    const h = await (await get(`/board/${id}`, c)).text();
    const pic = keys.find(k => k.kind === "picture"), vid = keys.find(k => k.kind === "video"), com = keys.find(k => k.kind === "comment");
    expect(h).toContain(`<a href="/board/media/${pic.key}" data-view><img src="/board/media/${pic.key}"`);
    expect(h).toMatch(new RegExp(`<video controls preload="metadata" playsinline src="/board/media/${vid.key}" aria-label="[^"]+" data-view></video>`));
    expect(h).toContain(`<a href="/board/media/${com.key}" data-view><img src="/board/media/${com.key}"`);
  });
  it("refuses a 4th, a 6 MB file, an SVG, and a name that lies", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    expect((await upload(id, c, file(JPEG, 6 * 1024 * 1024))).status).toBe(400);
    expect((await upload(id, c, file([0x3c, 0x73, 0x76, 0x67], 100, "x.svg", "image/svg+xml"))).status).toBe(400);
    expect((await upload(id, c, file([0x3c, 0x68, 0x74, 0x6d], 100, "x.jpg", "image/jpeg"))).status).toBe(400);
    for (let i = 0; i < 3; i++) await upload(id, c, file(JPEG));
    const r = await upload(id, c, file(JPEG));
    expect(r.status).toBe(400);
    expect(await r.text()).toContain("3 pictures");
  });
  it("only the author adds pictures", async () => {
    const [, p] = await signedIn("a");
    const [other] = await signedIn("b");
    const id = await request({ status: "accepted", person_id: p });
    expect((await upload(id, other, file(JPEG))).status).toBe(403);
  });
  it("a hidden request's pictures show to maintainers only", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    await upload(id, c, file(JPEG));
    const key = (await env.DB.prepare("SELECT key FROM media").first()).key;
    await env.DB.prepare("UPDATE requests SET status = 'hidden'").run();
    expect((await get("/board/media/" + key, c)).status).toBe(404);
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    expect((await get("/board/media/" + key, m)).status).toBe(200);
  });
});

describe("pictures stay in line", () => {
  it("no pictures on a closed, merged or hidden request", async () => {
    const [c, p] = await signedIn();
    for (const status of ["closed", "merged", "hidden"]) {
      const id = await request({ status, person_id: p });
      expect((await upload(id, c, file(JPEG))).status).toBe(403);
    }
  });
  it("3 at once still makes 3 at most", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    await Promise.all([0, 1, 2, 3, 4].map(() => upload(id, c, file(JPEG))));
    expect((await env.DB.prepare("SELECT COUNT(*) AS n FROM media").first()).n).toBe(3);
  });
  it("a picture is cached for a day at most, so hiding it takes effect", async () => {
    const [c, p] = await signedIn();
    const id = await request({ status: "accepted", person_id: p });
    await upload(id, c, file(JPEG));
    const key = (await env.DB.prepare("SELECT key FROM media").first()).key;
    expect((await get("/board/media/" + key)).headers.get("cache-control")).toBe("public, max-age=3600, must-revalidate");
  });
});
