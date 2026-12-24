// /bug and /idea on Discord: the form becomes a New post on the Board, in the
// person's name, under the Board's own rules
import { describe, it, expect, beforeEach, afterEach, vi } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, person } from "./helpers.js";
import { discordPost } from "../src/discordpost.js";

beforeEach(wipe);
afterEach(() => vi.restoreAllMocks());
const one = (sql, ...b) => env.DB.prepare(sql).bind(...b).first();
// A Discord id made years ago (its first 42 bits are the time since 2015)
const OLD = String((BigInt(Date.parse("2021-01-01") - 1420070400000) << 22n) + 7n);
const NEW = String((BigInt(Date.now() - 86400000 - 1420070400000) << 22n) + 7n);
const E = () => ({ ...env, ORIGIN: "https://zyperos.com", DISCORD_REVIEW_ID: "" });
const form = (o = {}) => ({ kind: "idea", title: "Stream the screen", body: "Over USB or Wi-Fi", handheld: "", user: { id: OLD, name: "Ben-Igel" }, ...o });

describe("a post from Discord", () => {
  it("waits for review, linked to the Discord account of someone not on the Board yet", async () => {
    const r = await discordPost(E(), form());
    expect(r.url).toBe(`https://zyperos.com/board/${r.id}`);
    const x = await one("SELECT kind, title, status, handheld, person_id, origin_provider, origin_id, origin_name FROM requests WHERE id = ?", r.id);
    expect(x).toEqual({ kind: "idea", title: "Stream the screen", status: "new", handheld: "Every handheld", person_id: null, origin_provider: "discord", origin_id: OLD, origin_name: "Ben-Igel" });
  });
  it("is the person's own, with their vote, when they signed in with that Discord", async () => {
    const p = await person("ben");
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(OLD, p).run();
    const r = await discordPost(E(), form({ kind: "bug", handheld: "r36s" }));
    expect(await one("SELECT person_id, handheld, kind FROM requests WHERE id = ?", r.id)).toEqual({ person_id: p, handheld: "R36S", kind: "bug" });
    expect(await one("SELECT COUNT(*) AS n FROM votes WHERE request_id = ? AND person_id = ?", r.id, p)).toEqual({ n: 1 });
  });
  it("keeps a handheld it does not know in the text", async () => {
    const r = await discordPost(E(), form({ handheld: "Miyoo Flip" }));
    const x = await one("SELECT handheld, body FROM requests WHERE id = ?", r.id);
    expect(x.handheld).toBe("Every handheld");
    expect(x.body).toContain("Handheld: Miyoo Flip");
  });
  it("follows the day's limits: three for a new Discord account, ten for others", async () => {
    for (const t of ["One", "Two", "Three"]) expect((await discordPost(E(), form({ user: { id: NEW, name: "new" }, title: t }))).id).toBeTruthy();
    expect((await discordPost(E(), form({ user: { id: NEW, name: "new" }, title: "Four" }))).error).toMatch(/^That's 3 in the last 24 hours\. Try again in (23|24) h\.$/);
    for (let i = 0; i < 10; i++) expect((await discordPost(E(), form({ title: "Idea " + i }))).id).toBeTruthy();
    expect((await discordPost(E(), form({ title: "Eleven" }))).error).toMatch(/^That's 10 in the last 24 hours/);
  });
  it("counts nothing for a maintainer", async () => {
    const p = await person("tarik");
    await env.DB.batch([
      env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(OLD, p),
      env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', 'gh1', ?, 'tarikbc')").bind(p),
      env.DB.prepare("INSERT INTO role_cache (github_id, role, checked_at) VALUES ('gh1', 'maint', ?)").bind(Date.now())]);
    for (let i = 0; i < 11; i++) expect((await discordPost(E(), form({ title: "Idea " + i }))).id).toBeTruthy();
    // The role ended on GitHub: the next post finds it out, and a new account's 3 a day count
    await env.DB.prepare("UPDATE role_cache SET checked_at = ?").bind(Date.now() - 2 * 86400000).run();
    vi.spyOn(globalThis, "fetch").mockResolvedValue(Response.json({ permission: "read", role_name: "read" }));
    expect((await discordPost(E(), form({ title: "Twelve" }))).error).toMatch(/^That's 3 in the last 24 hours/);
  });
  it("refuses a blocked person and an empty title", async () => {
    const p = await person("bad");
    await env.DB.prepare("UPDATE people SET blocked = 1 WHERE id = ?").bind(p).run();
    await env.DB.prepare("INSERT INTO identities (provider, provider_id, person_id) VALUES ('discord', ?, ?)").bind(OLD, p).run();
    expect((await discordPost(E(), form())).error).toBeTruthy();
    expect((await discordPost(E(), form({ title: "  ", user: { id: NEW + "1", name: "x" } }))).error).toBeTruthy();
  });
});
