// A row of the board's list carries both layouts: the full info line (wide
// screens) and the phone's short one (status, the handheld when it is one,
// the comments' count), with the kind's mark before the title for phones
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person } from "./helpers.js";
beforeEach(wipe);

describe("a list row's number", () => {
  it("is once in the row, in the title's link before the title, for both layouts, and is in no label", async () => {
    const id = await request({ status: "accepted", title: "A photo viewer" }), li = (await (await call("/board")).text()).match(/<li class="row[^]*?<\/li>/)[0];
    expect(li.split(`#${id}`)).toHaveLength(2);
    expect(li).toMatch(new RegExp(`<a class="rt" href="/board/${id}"><span class="ti"><span class="kd">[^]*?</span><span class="itemno">#${id}</span> A photo viewer</span>`));
    expect(li).not.toMatch(/aria-label="[^"]*#/);
  });
  it("is never broken or cut, and its digits have one width", async () => {
    const css = await (await call("/board/board.css")).text();
    expect(css).toMatch(/\n\.itemno \{[^}]*color: var\(--text-dim\)[^}]*tabular-nums[^}]*white-space: nowrap/);
  });
});

describe("a list row on a phone", () => {
  it("has the short info line: status, a specific handheld, the comments' count", async () => {
    const a = await request({ status: "progress", kind: "bug", handheld: "R36S", title: "Wi-Fi drops after sleep" });
    const c = await person("commenter");
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'x', 0)").bind(a, c).run();
    const t = await (await call("/board")).text();
    expect(t).toMatch(/<span class="ti"><span class="kd">[\s\S]*?<\/span><span class="itemno">#\d+<\/span> Wi-Fi drops after sleep<\/span>/);
    expect(t).toMatch(/<span class="pmeta"><span class="tags"><span class="chip progress">In progress<\/span><\/span><span class="hh">R36S<\/span><span class="cm" aria-label="1 comment">[\s\S]*?1<\/span><\/span>/);
  });
  it("leaves out Every handheld and a zero comment count", async () => {
    await request({ status: "accepted", title: "A photo viewer" });
    const t = await (await call("/board")).text();
    const pm = t.match(/<span class="pmeta">([\s\S]*?)<\/span><\/a>/)[1];
    expect(pm).not.toContain("Every handheld");
    expect(pm).not.toContain('class="cm"');
  });
});
