// A row of the board's list carries both layouts: the full info line (wide
// screens) and the phone's short one (status, the handheld when it is one,
// the comments' count), with the kind's mark before the title for phones
import { describe, it, expect, beforeEach } from "vitest";
import { env } from "cloudflare:workers";
import { wipe, call, request, person } from "./helpers.js";
beforeEach(wipe);

describe("a list row's number", () => {
  it("ends the small line under the title, once for each layout, and is in neither the title nor a label", async () => {
    const id = await request({ status: "accepted", title: "A photo viewer" }), li = (await (await call("/board")).text()).match(/<li class="row[^]*?<\/li>/)[0];
    // One line shows at a width (board.css), so it is read and heard once
    expect(li.split(`#${id}`)).toHaveLength(3);
    expect(li).toMatch(new RegExp(`<a class="rt" href="/board/${id}"><span class="ti"><span class="kd">[^]*?</span>A photo viewer</span>`));
    expect(li).toContain(` · #${id}</span><span class="pmeta">`);
    expect(li).toContain(`<span class="no">#${id}</span></span></span></a>`);
    expect(li).not.toMatch(/aria-label="[^"]*#/);
  });
  it("is never broken on a phone, where it ends the line with the handheld and the comments", async () => {
    const css = await (await call("/board/board.css")).text();
    expect(css).toMatch(/\.pmeta \.no \{[^}]*margin-left: auto[^}]*white-space: nowrap/);
    expect(css).toMatch(/\.pmeta \.tail \{[^}]*flex: 1 1 auto/);
    expect(css).toContain(".ti .kd, .pmeta { display: none; }");
    expect(css).toContain(".row .rt .meta { display: none; }");
  });
});

describe("a list row on a phone", () => {
  it("has the short info line: status, a specific handheld, the comments' count", async () => {
    const a = await request({ status: "progress", kind: "bug", handheld: "R36S", title: "Wi-Fi drops after sleep" });
    const c = await person("commenter");
    await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, created_at) VALUES (?, ?, 'x', 0)").bind(a, c).run();
    const t = await (await call("/board")).text();
    expect(t).toMatch(/<span class="ti"><span class="kd">[\s\S]*?<\/span>Wi-Fi drops after sleep<\/span>/);
    expect(t).toMatch(/<span class="pmeta"><span class="tags"><span class="chip progress">In progress<\/span><\/span><span class="tail"><span class="hh">R36S<\/span><span class="cm" aria-label="1 comment">[\s\S]*?1<\/span><span class="no">#\d+<\/span><\/span><\/span>/);
  });
  it("leaves out Every handheld and a zero comment count", async () => {
    await request({ status: "accepted", title: "A photo viewer" });
    const t = await (await call("/board")).text();
    const pm = t.match(/<span class="pmeta">([\s\S]*?)<\/span><\/a>/)[1];
    expect(pm).not.toContain("Every handheld");
    expect(pm).not.toContain('class="cm"');
  });
});
