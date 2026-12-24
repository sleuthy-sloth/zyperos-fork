// A coding tool downloads an item's logs: log_links gives one link a file,
// for the person who asked, with no website sign-in, for ten minutes; the
// download checks their rights again
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import worker from "../src/index.js";
import { wipe, signedIn, request, person } from "./helpers.js";
import { toolToken, session, tool } from "./oauth-helpers.js";

beforeEach(wipe);
async function as(name, o) {
  const [c, id] = await signedIn(name, o);
  const tok = await toolToken(c); const s = await session(tok);
  return { c, id, tok, sid: s.id };
}
const BYTES = new Uint8Array([0x1f, 0x8b, 0x08, 0, 1, 2, 3, 4, 5, 6]);
async function withLog(o = {}) {
  const reporter = await person("reporter");
  const id = await request({ status: "accepted", kind: "bug", person_id: reporter, ...o });
  const key = `l/${id}/AbCdEfGh12-zyperos-logs.tar.gz`;
  await env.DB.prepare("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, name, created_at) VALUES (?, ?, ?, 'application/octet-stream', ?, 100, 'log', 'zyperos-logs.tar.gz', ?)")
    .bind(key, id, reporter, BYTES.length, Date.now()).run();
  await env.MEDIA.put(key, BYTES);
  return { id, key, reporter };
}
// The link as curl opens it: no cookie
const open = url => { const u = new URL(url); return worker.fetch(new Request("https://zyperos.com" + u.pathname + u.search), { ...env, ORIGIN: "https://zyperos.com" }, { waitUntil() {} }); };

describe("log_links", () => {
  it("gives a maintainer one link a log that downloads the file with no sign-in, and says who read it", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const { id, key } = await withLog();
    const r = await tool(m.tok, m.sid, "log_links", { id });
    expect(r.isError).toBeFalsy();
    expect(r.data.logs).toHaveLength(1);
    expect(r.data.logs[0]).toMatchObject({ name: "zyperos-logs.tar.gz", size: BYTES.length });
    expect(r.data.logs[0].url).toMatch(new RegExp(`^https://zyperos\\.com/board/media/${key.replace(/[.]/g, "\\.")}\\?t=`));
    const res = await open(r.data.logs[0].url);
    expect(res.status).toBe(200);
    expect(res.headers.get("content-disposition")).toBe('attachment; filename="zyperos-logs.tar.gz"');
    expect(res.headers.get("cache-control")).toBe("private, no-store");
    expect(new Uint8Array(await res.arrayBuffer())).toEqual(BYTES);
    expect(await env.DB.prepare("SELECT person_id FROM log_reads WHERE key = ?").bind(key).first()).toMatchObject({ person_id: m.id });
    // Only the token's hash is kept
    const t = new URL(r.data.logs[0].url).searchParams.get("t");
    expect(await env.DB.prepare("SELECT 1 FROM log_links WHERE token_hash = ?").bind(t).first()).toBeNull();
  });

  it("opens no file without a link, with a wrong one, or once it ran out", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const { id, key } = await withLog();
    const url = (await tool(m.tok, m.sid, "log_links", { id })).data.logs[0].url;
    expect((await open(url.replace(/\?t=.*/, ""))).status).toBe(404);
    expect((await open(url.replace(/\?t=.*/, "?t=nottherighttoken"))).status).toBe(404);
    await env.DB.prepare("UPDATE log_links SET expires_at = ?").bind(Date.now() - 1).run();
    expect((await open(url)).status).toBe(404);
    expect(await env.MEDIA.head(key)).toBeTruthy();
  });

  it("a link opens only its own file", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const a = await withLog(), b = await withLog();
    const url = (await tool(m.tok, m.sid, "log_links", { id: a.id })).data.logs[0].url;
    const t = new URL(url).search;
    expect((await open(`https://zyperos.com/board/media/${b.key}${t}`)).status).toBe(404);
  });

  it("a link stops when its person may no longer read the logs", async () => {
    const m = await as("tarik", { github: "tarikbc", maint: true });
    const { id } = await withLog();
    const url = (await tool(m.tok, m.sid, "log_links", { id })).data.logs[0].url;
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(m.id).run();
    expect((await open(url)).status).toBe(404);
  });

  it("gives no links to a developer whose claim is not approved", async () => {
    const d = await as("dev", { github: "devname" });
    const { id } = await withLog();
    const r = await tool(d.tok, d.sid, "log_links", { id });
    expect(r.isError).toBe(true);
    expect(await env.DB.prepare("SELECT COUNT(*) AS n FROM log_links").first()).toMatchObject({ n: 0 });
  });
});
