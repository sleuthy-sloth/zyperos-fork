// The board: what people asked for, as one list. A status tab, then words, a
// handheld, a kind and the sort narrow it, so people find theirs before posting.
import { html } from "../http.js";
import { listRequests } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { handhelds } from "../requests.js";
import { page } from "./layout.js";
import { row } from "./parts.js";
import { px } from "./pixel.js";
import { zyper } from "./zyper.js";
import { plannedVersions, nextVersion } from "../plans.js";
import { latestRun } from "../runs.js";
import { packCard } from "../pack.js";
import { tr, tk } from "../i18n.js";

const TABS = [["open", tk("Open")], ["ready", tk("Ready to test")], ["released", tk("Released")]];

export async function boardPage(req, env, url) {
  const p = await currentPerson(req, env);
  const sp = url.searchParams;
  // The old links: ?f=top and ?f=newest were sorts
  let tab = sp.get("f") || "open", sort = sp.get("sort") || "top";
  if (tab === "newest") { tab = "open"; sort = "newest"; }
  if (tab === "top") tab = "open";
  const dev = p && !p.blocked && (p.roles.has("dev") || p.roles.has("maint"));
  if (!TABS.some(x => x[0] === tab) && !(tab === "new" && p) && !(tab === "picked" && dev)) tab = "open";
  if (sort !== "newest") sort = "top";
  const q = String(sp.get("q") || "").trim().slice(0, 80);
  const hhs = handhelds().filter(h => h !== "Every handheld" && h !== "Another handheld");
  const hh = hhs.includes(sp.get("hh")) ? sp.get("hh") : "";
  const kind = ["bug", "idea"].includes(sp.get("kind")) ? sp.get("kind") : "";
  // Reads that do not wait for each other run at once
  const [[plans, next], run, pc] = await Promise.all([plannedVersions(env.DB).then(async vs => [vs, await nextVersion(env, vs)]), latestRun(env.DB), packCard(env, p)]);
  const v = plans.includes(sp.get("v")) ? sp.get("v") : "";
  const rows = await listRequests(env.DB, { tab, sort, q, hh, kind, planned: v, viewerId: p ? p.id : 0 });
  const tabs = [...TABS, ...(p ? [["new", tk("New")]] : []), ...(dev ? [["picked", tk("Picked")]] : [])];
  // A tab keeps the words, handheld, kind and sort
  const keep = k => { const u = new URLSearchParams(); if (k !== "open") u.set("f", k); if (q) u.set("q", q); if (hh) u.set("hh", hh); if (kind) u.set("kind", kind); if (v) u.set("v", v); if (sort !== "top") u.set("sort", sort); const s = u.toString(); return "/board" + (s ? "?" + s : ""); };
  const narrowed = q || hh || kind || v;
  const clear = "/board" + (() => { const u = new URLSearchParams(); if (tab !== "open") u.set("f", tab); if (sort !== "top") u.set("sort", sort); const x = u.toString(); return x ? "?" + x : ""; })();
  const opt = (v, t, cur) => html`<option value="${v}"${v === cur ? " selected" : ""}>${t}</option>`;
  return page({ title: tr("Bugs and ideas"), person: p || null, body: html`<div class="boardhead"><div><h1>${tr("Bugs and ideas")}</h1>
<p class="sub">${tr("Tell us what broke or what you want. Vote for what should come next, and follow it to the release.")}</p>
${next || run ? html`<p class="boardlinks">${next ? html`<a href="${`/board/v/${next}`}">${tr("Coming in {v}", { v: next })}</a>` : ""}${run ? html`<a href="${`/board/t/${run.version}`}">${tr("Testing {v}? Your tests", { v: run.version })}</a>` : ""}</p>` : ""}</div>
<a class="btn pri" href="/board/new">${tr("Post a bug or idea")}</a></div>
${pc}
<form class="${plans.length ? "finder plans" : "finder"}" method="get" action="/board" role="search">${tab !== "open" ? html`<input type="hidden" name="f" value="${tab}">` : ""}
<label class="searchin"><span class="sr">${tr("Search")}</span>${px("find")}<input type="search" name="q" value="${q}" placeholder="${tr("Search bugs and ideas")}" autocomplete="off"></label>
<label><span class="sr">${tr("Handheld")}</span><select name="hh">${opt("", tr("Every handheld"), hh)}${hhs.map(h => opt(h, h, hh))}</select></label>
<label><span class="sr">${tr("Kind")}</span><select name="kind">${opt("", tr("Bugs and ideas"), kind)}${opt("bug", tr("Bugs"), kind)}${opt("idea", tr("Ideas"), kind)}</select></label>
${plans.length ? html`<label><span class="sr">${tr("Planned for")}</span><select name="v">${opt("", tr("Any version"), v)}${plans.map(x => opt(x, tr("Planned for {v}", { v: x }), v))}</select></label>` : ""}
<label><span class="sr">${tr("Sort")}</span><select name="sort">${opt("top", tr("Most votes"), sort)}${opt("newest", tr("Newest"), sort)}</select></label>
<button class="btn" type="submit">${tr("Find")}</button></form>
<nav class="chips" aria-label="${tr("Show")}">${tabs.map(([k, t]) => html`<a href="${keep(k)}"${k === tab ? html` aria-current="page"` : ""}>${tr(t)}</a>`)}</nav>
${tab === "new" ? html`<p class="small">${tr("New requests wait for a maintainer. Only signed-in people see them.")}</p>` : ""}
${tab === "picked" ? html`<p class="small">${tr("What you saved. Others see you are interested in these; claim one when you start.")}</p>` : ""}
${narrowed ? html`<p class="found small">${q ? tr("{n} requests for \"{q}\"", { n: rows.length, q }) : tr("{n} requests", { n: rows.length })}${v ? html` · <a href="${`/board/v/${v}`}">${tr("All of {v}", { v })}</a>` : ""} · <a href="${clear}">${tr("Clear")}</a></p>` : ""}
<ol class="rows">${rows.length ? rows.map(r => row(r, { dev })) : html`<li class="empty">${zyper("", "small")}<span>${narrowed ? tr("Nothing matches. Is it new? {post}.", { post: html`<a href="/board/new">${tr("Post it")}</a>` }) : tab === "open" ? tr("No requests here yet. Be the first: {post}.", { post: html`<a href="/board/new">${tr("post a bug or an idea")}</a>` }) : tr("Nothing here right now.")}</span></li>`}</ol>` });
}
