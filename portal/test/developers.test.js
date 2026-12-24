import { describe, it, expect, beforeEach } from "vitest";
import { wipe, call } from "./helpers.js";

beforeEach(wipe);

describe("for developers", () => {
  it("gives the command and the address, each with Copy", async () => {
    const r = await call("/board/developers");
    expect(r.status).toBe(200);
    const t = await r.text();
    expect(t).toContain('data-copy="claude mcp add --transport http zyper-board https://zyperos.com/board/mcp"');
    expect(t).toMatch(/data-copy="https?:\/\/[^"]+\/board\/mcp"/);
    // The limits it states are the server's own (src/mcp/server.js)
    expect(t).toContain("60 calls a minute and 30 changes an hour");
  });
  it("sends who wants the system itself to the developer docs", async () => {
    const t = await (await call("/board/developers")).text();
    expect(t).toContain('<a href="https://zyperos.com/docs/">The developer docs</a> say how to run ZyperOS on your computer');
    // Under the first paragraph, in the head's own block
    expect(t).toMatch(/can connect\.<\/p>\s*<p class="sub"><a href="https:\/\/zyperos\.com\/docs\/">/);
    const pt = await (await call("/board/developers", { cookie: "zy_lang=pt-BR" })).text();
    expect(pt).toContain('<a href="https://zyperos.com/docs/">A documentação para desenvolvedores</a> explica');
  });
  it("every Board page links to it from the footer", async () => {
    expect(await (await call("/board")).text()).toContain('href="/board/developers"');
  });
});
