// The pack's leaderboard: a podium for the top 3, your place in it, and tabs
// for the season, all time, testers and what shipped
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, signedIn, person } from "./helpers.js";
import { award } from "../src/bones.js";

beforeEach(wipe);
const page = async (q = "", cookie) => (await call("/board/pack" + q, cookie ? { cookie } : {})).text();
const podium = h => (h.match(/<div class="podium"[^]*?<\/div><!-- \/podium -->/) || [""])[0];

describe("the podium", () => {
  it("puts the top 3 on it, first in the middle, and the rest in the list", async () => {
    for (const [n, b] of [["ana", 40], ["bo", 30], ["cy", 20], ["di", 10]]) await award(env, await person(n), "bug_ok", "req:" + n, b);
    const h = await page();
    const pod = podium(h);
    expect(pod).toMatch(/class="step second"[^]*?bo[^]*?class="step first"[^]*?ana[^]*?class="step third"[^]*?cy/);
    expect(pod).not.toContain("<b>di</b>");
    expect(h.slice(h.indexOf("<!-- /podium -->"))).toMatch(/<span class="pos">4<\/span>[^]*?di/);
  });
});

describe("your place", () => {
  it("says where you are and how many bones pass the next person", async () => {
    for (const [n, b] of [["ana", 40], ["bo", 30], ["cy", 10]]) await award(env, await person(n), "bug_ok", "req:" + n, b);
    const [c, me] = await signedIn("me");
    await award(env, me, "bug_ok", "req:me", 5);
    const h = await page("", c);
    expect(h).toContain("You&#39;re #4 with 5 bones");
    expect(h).toContain("6 more to pass cy");
  });
  it("leading, and with no bones yet", async () => {
    const [c, me] = await signedIn("me");
    expect(await page("", c)).toContain("No bones yet this season");
    await award(env, me, "bug_ok", "req:me", 5);
    expect(await page("", c)).toContain("You lead the pack");
  });
});

describe("the tabs", () => {
  it("count the season, all time, tests, and what shipped", async () => {
    const old = await person("oldtimer"), tester = await person("tester"), shipper = await person("shipper");
    await award(env, old, "bug_ok", "req:o", 50);
    await env.DB.prepare("UPDATE bones SET season = '1.1.1' WHERE person_id = ?").bind(old).run();
    await award(env, tester, "answer", "rep:1", 8);
    await award(env, shipper, "bug_fixed", "req:s", 12);
    const season = await page(), all = await page("?tab=all"), tests = await page("?tab=testers"), shipped = await page("?tab=shipped");
    expect(season).not.toContain("oldtimer");
    expect(all).toContain("oldtimer");
    expect(tests).toContain("tester"); expect(tests).not.toContain("shipper");
    expect(shipped).toContain("shipper"); expect(shipped).not.toContain(">tester<");
    expect(all).toContain('aria-current="page">All time');
  });
});
