// For developers: how to reach the Board from a coding tool (src/mcp/), in
// words a contributor reads once. The tool lists follow src/mcp/tools.js and
// src/mcp/writes.js, and the limits src/mcp/server.js.
import { html } from "../http.js";
import { page } from "./layout.js";
import { tr } from "../i18n.js";

const ADD = "claude mcp add --transport http zyper-board https://zyperos.com/board/mcp";

export function developersPage(env) {
  const url = `${env.ORIGIN || "https://zyperos.com"}/board/mcp`;
  const line = (text) => html`<p class="prline"><code>${text}</code><button type="button" class="btn quiet" data-copy="${text}">${tr("Copy")}</button></p>`;
  return page({ title: tr("For developers"), crumb: tr("For developers"), description: tr("Use the ZyperOS Board from your coding tool: read bugs and ideas with their comments, claim one, and post what you find."), body: html`<div class="devhead"><div><h1>${tr("For developers")}</h1>
<p class="sub">${tr("Working on ZyperOS? Your coding tool can use the Board while you work: read a bug with its comments, pictures and videos, claim it, and tell people how it goes. The Board is an MCP server, so any tool that speaks MCP can connect.")}</p>
<p class="sub">${tr("{docs} say how to run ZyperOS on your computer, how the system works and how to find something to do.", { docs: html`<a href="https://zyperos.com/docs/">${tr("The developer docs")}</a>` })}</p></div><img class="devart" src="/board/dev-art.svg" width="244" height="116" alt=""></div>
<h2>${tr("Connect")}</h2>
<p>${tr("With Claude Code, add the Board once:")}</p>
${line(ADD)}
<p>${tr("Then run {cmd}, pick the Board and sign in. Other tools take the server's address:", { cmd: html`<code>/mcp</code>` })}</p>
${line(url)}
<p>${tr("Your tool opens the Board in your browser. You sign in as you always do and allow the tool there.")}</p>
<h2>${tr("What your tool can do")}</h2>
<ul class="list">
<li><strong>${tr("Read:")}</strong> ${tr("search bugs and ideas, open one with its comments, pictures and videos, see what you work on, what a version plans, and an rc's tests.")}</li>
<li><strong>${tr("Work:")}</strong> ${tr("claim an item, join a claim, let it go, comment, post a bug or an idea, and report Works for me or Still broken.")}</li>
</ul>
<p>${tr("What your tool does, it does as you, the same as on this website, and under the same rules.")}</p>
<h2>${tr("You stay in charge")}</h2>
<ul class="list">
<li>${tr("{page} lists every tool you connected, with Cancel.", { page: html`<a href="/board/me">${tr("Your page")}</a>` })}</li>
<li>${tr("A tool makes up to 60 calls a minute and 30 changes an hour.")}</li>
<li>${tr("Maintainers' public changes wait as drafts. The Board shows every word, and only a maintainer in their signed-in browser can approve one.")}</li>
</ul>` });
}
