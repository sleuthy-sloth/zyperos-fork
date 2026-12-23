// Polish round: the Board's header, one-line messages, pixel glyphs
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, request } from "./helpers.js";

beforeEach(wipe);
const text = async r => (await r).text();

describe("the Board's header", () => {
  it("shows Zyper, Board, and where you are, with no second Board link under it", async () => {
    const id = await request({ status: "accepted", title: "Swap buttons" });
    const t = await text(call(`/board/${id}`));
    expect(t).toMatch(new RegExp(`<nav class="bbar"[\\s\\S]*?>Board</a>[\\s\\S]*?#${id}[\\s\\S]*?class="corner"><div class="zy tiny"`));
    expect(t).not.toContain('class="back" href="/board"');
  });
  it("knows who is signed in on every page, the post form too", async () => {
    const [c] = await signedIn("sami");
    for (const path of ["/board/new", "/board/new?kind=bug", "/board/privacy", "/board/signin"]) {
      expect(await text(call(path, { cookie: c }))).toContain('href="/board/me"');
    }
    expect(await text(call("/board/new"))).toContain('href="/board/signin?return=%2Fboard%2Fnew"');
  });
});

describe("one-line messages", () => {
  it("an action leaves a short message for the next page", async () => {
    const id = await request({ status: "accepted" });
    const [c] = await signedIn("sami");
    const voted = await call(`/board/${id}/vote`, { method: "POST", cookie: c });
    expect(voted.headers.get("set-cookie")).toContain("zb_ok=voted;");
    const followed = await call(`/board/${id}/follow`, { method: "POST", cookie: c });
    expect(followed.headers.get("set-cookie")).toContain("zb_ok=unfollowed;");
    const said = await call(`/board/${id}/comment`, { method: "POST", cookie: c, form: { body: "hello there" } });
    expect(said.headers.get("set-cookie")).toContain("zb_ok=commented;");
  });
});

describe("pixel glyphs", () => {
  it("a bug and an idea wear their pixel glyph on the board and the post form", async () => {
    await request({ status: "accepted", kind: "bug", title: "A bug" });
    await request({ status: "accepted", kind: "idea", title: "An idea" });
    const t = await text(call("/board"));
    expect(t).toContain('class="px px-bug"');
    expect(t).toContain('class="px px-idea"');
    expect(await text(call("/board/new"))).toMatch(/class="px px-bug[^"]*"[\s\S]*class="px px-idea/);
  });
});

describe("small words", () => {
  it("1 comment, and the maintainer's list is To review", async () => {
    const id = await request({ status: "accepted", title: "One" });
    const [m] = await signedIn("tarik", { github: "tarikbc", maint: true });
    await call(`/board/${id}/comment`, { method: "POST", cookie: m, form: { body: "a note" } });
    const t = await text(call("/board", { cookie: m }));
    expect(t).toContain("· 1 comment ·");
    expect(t).toContain(">To review<");
  });
});
