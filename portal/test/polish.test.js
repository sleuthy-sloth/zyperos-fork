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
  it("says a place once: its pill is the current one, and the path beside Board is for the other pages", async () => {
    const [m] = await signedIn("Tarik Caramanico", { github: "tarikbc", maint: true }), bar = async (path, cookie, o = {}) => { const t = await text(call(path, { cookie, ...o })); return t.slice(t.indexOf('<nav class="bbar"'), t.indexOf('class="corner"')); };
    const places = b => [...b.matchAll(/<a class="pill" href="([^"]+)"(?: aria-current="(\w+)")?>([^<]+?)(?: <b>\d+<\/b>)?<\/a>/g)].map(x => [x[3], x[2] || ""]);
    for (const [path, name] of [["/board/control-room", "Control Room"], ["/board/control-room?open=work", "Control Room"], ["/board/inbox", "To review"], ["/board/inbox/tips", "Tips"], ["/board/inbox/tips?all=1", "Tips"]]) {
      const b = await bar(path, m);
      expect(places(b), path).toEqual(["Control Room", "To review", "Tips"].map(n => [n, n === name ? "page" : ""]));
      expect(b.split(name), path).toHaveLength(2);
      expect(b).not.toContain('class="here"');
    }
    // A page of a place has its own name, and the place is marked all the same
    let b = await bar("/board/inbox/sessions", m);
    expect(b).toContain('<span class="here">From your sessions</span>');
    expect(places(b)[1]).toEqual(["To review", "true"]);
    b = await bar("/board", m);
    expect(places(b).map(x => x[1])).toEqual(["", "", ""]);
    expect(b).toContain("<span>Tarik Caramanico</span></a>");
    // A reporter, and somebody signed out: no places
    const [c] = await signedIn("sami"), id = await request({ status: "accepted" });
    b = await bar(`/board/${id}`, c);
    expect([b.includes("pill"), b.includes('class="places"'), b.includes('class="bell"'), b.includes(`<span class="here">#${id}</span>`)]).toEqual([false, false, true, true]);
    b = await bar("/board");
    expect([b.includes("pill"), b.includes(">Sign in</a>"), b.includes('class="here"')]).toEqual([false, true, false]);
    // In another language too
    expect((await bar("/board/control-room", m + "; zy_lang=pt-BR")).split("Sala de controle")).toHaveLength(2);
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
