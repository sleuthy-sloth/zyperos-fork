// Every answer says who may keep it (said() in src/index.js): each GET route
// of the table, signed out and as a maintainer, and the addresses outside it.
import { describe, it, expect, beforeEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import worker, { ROUTES } from "../src/index.js";
import { wipe, call, request, signedIn } from "./helpers.js";
import { toolToken, session } from "./oauth-helpers.js";

const run = (sql, ...b) => env.DB.prepare(sql).bind(...b).run();
beforeEach(wipe);

// What anybody may keep, and for how long. The same bytes for everyone
const HOUR = "public, max-age=3600", OPEN = {
  "/board/1/card.png": HOUR, "/board/readme.png": HOUR, "/board/readme-dark.png": HOUR, "/board/readme-community.png": HOUR, "/board/readme-community-stars.png": HOUR,
  "/board/community.json": HOUR, "/board/tips/latest.json": "public, max-age=60", "/board/media/r/1/aaaa.png": HOUR + ", must-revalidate", "/board/media/r/1/bbbb.mp4": HOUR + ", must-revalidate",
};
// An address for each other route
const OWN = ["/board", "/board/new", "/board/r", "/board/api/similar?q=words", "/board/1", "/board/control-room", "/board/control-room/stamp", "/board/inbox", "/board/inbox?drafts=1", "/board/inbox/2/close", "/board/1/edit", "/board/inbox/2/merge", "/board/inbox/2/merge/1",
  "/board/v/1.1.3", "/board/founding", "/board/discord", "/board/inbox/sessions", "/board/inbox/sessions/1/approve", "/board/oauth/authorize", "/board/pack", "/board/u/1", "/board/t", "/board/t/logs/1", "/board/t/1.1.3-rc.1", "/board/t/1.1.3-rc.1/review", "/board/t/1.1.3-rc.1/grid", "/board/t/1.1.3-rc.1/edit", "/board/t/1.1.3-rc.1/report/1",
  "/board/api/me", "/board/media/l/1/zyperos-logs.tar.gz", "/board/media/r/2/cccc.png", "/board/signin", "/board/signin/email/abc", "/board/signin/name", "/board/signin/discord", "/board/signin/discord/callback", "/board/updates", "/board/privacy", "/board/developers", "/board/me/delete", "/board/me",
  "/tips/thanks", "/board/tips/ask.json", "/board/tips/role", "/board/inbox/tips",
  // Outside the table: what is not there, the tools' own addresses
  "/board/no-such-page", "/board/mcp", "/board/oauth/token"];
const PRIVATE = /^(private(, no-store)?|no-store)$/;

async function board() {
  const [cookie, p] = await signedIn("tarik", { github: "tarikbc", maint: true });
  const one = await request({ status: "accepted", title: "One" }), two = await request({ title: "Two" });
  expect([one, two]).toEqual([1, 2]);
  await run("INSERT INTO mcp_drafts (id, person_id, client, tool, args, summary, request_id, created_at) VALUES (1, ?, 'x', 'comment', '{\"id\":1,\"body\":\"b\"}', 's', 1, 1)", p);
  await run("INSERT INTO runs (version, created_at) VALUES ('1.1.3-rc.1', 1)");
  await run("INSERT INTO reports (id, version, person_id, handheld, created_at, sent_at) VALUES (1, '1.1.3-rc.1', ?, 'GKD Pixel 2', 1, 1)", p);
  for (const [slot, [key, type, kind, name]] of [["r/1/aaaa.png", "image/png", "picture", null], ["r/1/bbbb.mp4", "video/mp4", "video", null], ["r/2/cccc.png", "image/png", "picture", null], ["l/1/zyperos-logs.tar.gz", "application/octet-stream", "log", "zyperos-logs.tar.gz"]].entries()) {
    await env.MEDIA.put(key, "bytes");
    await run("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at) VALUES (?, ?, ?, ?, 5, ?, ?, ?, 1)", key, Number(key.split("/")[1]), p, type, slot, kind, name);
  }
  return cookie;
}
const LIVE = { PAGE_CACHE_SECONDS: "300", DISCORD_CLIENT_ID: "d", DISCORD_CLIENT_SECRET: "s", RESEND_KEY: "k" };

describe("Cache-Control", () => {
  it("is on every answer of every GET route, and what is not for everybody is private", async () => {
    vi.spyOn(globalThis, "fetch").mockImplementation(async () => new Response("{}", { status: 500 }));
    const cookie = await board(), paths = [...Object.keys(OPEN), ...OWN], ok = {};
    // A route with no address here is one that nobody looked at
    for (const [method, re] of ROUTES) if (method === "GET") expect(paths.some(p => re.test(p.split("?")[0])), `add an address for ${re} to this test`).toBe(true);
    for (const [who, c] of [["signed out", undefined], ["a maintainer", cookie]]) for (const path of paths) {
      const r = await call(path, { cookie: c, envOver: LIVE }), says = r.headers.get("cache-control"), at = `${path}, ${who}: ${r.status}`;
      await r.text();
      if (r.status === 200) ok[path] = true;
      expect(says, at).toBeTruthy();
      if (path in OPEN && r.status === 200) expect(says, at).toBe(OPEN[path]); else expect(says, at).toMatch(PRIVATE);
    }
    // The ones that hold something of a person did answer with it
    for (const path of [...Object.keys(OPEN), "/board/1", "/board/control-room", "/board/control-room/stamp", "/board/inbox", "/board/inbox/sessions", "/board/me", "/board/updates", "/board/media/l/1/zyperos-logs.tar.gz", "/board/media/r/2/cccc.png", "/board/t/1.1.3-rc.1/report/1"]) expect(ok[path], path).toBe(true);
  });
  it("is private for a tool's answers, a form's and a kept page's, and the copy that is kept has its own", async () => {
    const cookie = await board(), tok = await toolToken(cookie), s = await session(tok);
    const mcp = await call("/board/mcp", { method: "POST", headers: { Authorization: "Bearer " + tok, "mcp-session-id": s.id, "content-type": "application/json", accept: "application/json, text/event-stream" }, body: JSON.stringify({ jsonrpc: "2.0", id: 1, method: "tools/list" }) });
    expect(mcp.status).toBe(200); expect(mcp.headers.get("cache-control")).toMatch(PRIVATE); await mcp.text();
    const form = await call("/board/1/vote", { method: "POST", cookie, form: {} });
    expect([form.status, form.headers.get("cache-control")]).toEqual([303, "private, no-store"]);
    const put = vi.spyOn(caches.default, "put"), path = `/board/1?t=${Date.now()}`;
    for (const hit of [null, "hit"]) { const r = await call(path, { envOver: LIVE }); expect([r.headers.get("x-board-cache"), r.headers.get("cache-control")]).toEqual([hit, "private, no-store"]); await r.text(); }
    // The last copy, for a day when the database refuses (src/soft.js), and the one of the next 5 minutes
    expect(put.mock.calls.map(([, copy]) => copy.headers.get("cache-control"))).toEqual(["max-age=86400", "max-age=300"]);
  });
  it("lets nobody keep what it says when the database refuses", async () => {
    const cookie = await board(), no = async () => { throw new Error("D1_ERROR: Your account has exceeded D1's free tier daily row read limit"); };
    const st = { bind: () => st, first: no, all: no, run: no }, envOver = { ...LIVE, DB: { prepare: () => st, batch: no } };
    vi.spyOn(console, "error").mockImplementation(() => {});
    for (const path of ["/board", "/board/1", "/board/me", "/board/control-room", "/board/control-room/stamp", "/board/tips/ask.json", "/board/1/card.png"]) for (const c of [undefined, cookie]) {
      const r = await call(path, { cookie: c, envOver }); await r.text();
      expect(r.headers.get("cache-control"), `${path}: ${r.status}`).toMatch(PRIVATE);
    }
  });
  it("is private for the answers given in the Control Room's own lane", async () => {
    const cookie = await board();
    for (const path of ["decisions/1", "decisions/1/undo", "pulls/7/hold", "pulls/7/hold/undo"]) for (const [who, c] of [["signed out", undefined], ["a maintainer", cookie]]) {
      const r = await call(`/board/control-room/${path}`, { method: "POST", cookie: c, form: { answer: "x", version: "1", seen: "1" } }); await r.text();
      expect(r.headers.get("cache-control"), `${path}, ${who}: ${r.status}`).toMatch(PRIVATE);
    }
  });
  it("leaves a file of the Board's own as the assets say it", async () => {
    const own = await call("/board/board.css", { envOver: { ASSETS: { fetch: async () => new Response("a{}", { headers: { "cache-control": "public, max-age=0, must-revalidate" } }) } } });
    expect(own.headers.get("cache-control")).toBe("public, max-age=0, must-revalidate");
    expect(typeof worker.fetch).toBe("function");
  });
});
