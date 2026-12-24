// The consent page: a signed-in person allows a coding tool to use the Board
// as them (OAuth, src/index.js). It shows the tool's name, where it sends
// the person back, and what it may do; the form is bound to this browser
// and works once (the library's consent transaction). The person's page
// lists every tool they allowed, each with Cancel.
import { toolName } from "../mcp/drafts.js";
import { html, redirect, done } from "../http.js";
import { currentPerson } from "../auth/session.js";
import { dbRefused } from "../db.js";
import { page, notFound } from "../pages/layout.js";
import { zyper } from "../pages/zyper.js";
import { px } from "../pages/pixel.js";
import { tr, tk, lang, locale } from "../i18n.js";

export const SCOPE_WORDS = {
  "board:read": tk("Read the Board as you"),
  "board:write": tk("Change things as you: claim, comment, post, tick Done means"),
  "board:approve": tk("Open your drafts for you to approve in your browser"),
  "board:approve_now": tk("Approve its own drafts, with no page to read first (maintainers)"),
};
const SHORT = { "board:read": tk("Read"), "board:write": tk("change"), "board:approve": tk("approve"), "board:approve_now": tk("approve by itself") };
const refused = msg => page({ title: tr("Not allowed"), status: 403, body: html`<div class="lone">${zyper("tilt")}<h1>${msg}</h1><p><a href="/board">${tr("Back to the Board")}</a></p></div>` });

export async function consentPage(req, env, url) {
  let ask;
  try { ask = await env.OAUTH_PROVIDER.parseAuthRequest(req); } catch { return page({ title: tr("Not a valid request"), status: 400, body: html`<h1>${tr("This sign-in request is not valid")}</h1><p class="sub">${tr("Start again from your tool.")}</p>` }); }
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(url.pathname + url.search));
  if (p.blocked) return refused(tr("This account cannot connect tools"));
  const d = await env.OAUTH_PROVIDER.describeConsent(ask);
  const tx = await env.OAUTH_PROVIDER.beginConsent(ask);
  const r = page({ title: tr("Allow a tool"), person: p, crumb: tr("Allow a tool"), body: consentBody({ ...d, redirectHost: hostOf(ask.redirectUri) || d.redirectHost }, p, p.roles.has("maint"), tx.handle) });
  // The library's headers bind the form to this browser and forbid framing
  for (const [k, v] of tx.headers) r.headers.append(k, v);
  r.headers.set("cache-control", "no-store");
  return r;
}

// The address with its port: two programs on one computer differ by the port
const hostOf = u => { try { return new URL(u).host; } catch { return ""; } };

// The page: the tool in a card (its name, the address it sends you back to,
// who you are signed in as), what it may do, approving as its own switch
// (off), the maintainer notice, then Allow. No script: the switch is a checkbox.
export function consentBody(d, p, maint, handle) {
  const name = d.clientName ? toolName(d.clientName) : tr("This tool");
  return html`<form method="post" action="/board/oauth/authorize" class="cs2"><input type="hidden" name="handle" value="${handle}">
<section class="idcard"><div class="idtop"><span class="tooltile">${px("term")}</span><div><h1>${name}</h1><p>${tr("wants to use the Board as you")}</p></div></div>
<p class="hostline"><span class="hostb">${d.redirectHost}</span><span>${d.redirectIsLoopback ? tr("A program on this computer. After Allow, you go back there.") : tr("A website. After Allow, you go back there.")}</span></p>
<p class="asme"><i class="av" aria-hidden="true">${String(p.name || "?").slice(0, 1).toUpperCase()}</i><span>${tr("Signed in as {name}", { name: html`<b>${p.name}</b>` })}</span></p></section>
<section class="can"><h2>${tr("It may")}</h2><ul class="checks"><li>${px("check")}<span>${tr(SCOPE_WORDS["board:read"])}</span></li><li>${px("check")}<span>${tr("Claim, comment, post and tick Done means, as you")}</span></li></ul></section>
<label class="togrow"><span><b>${tr("Approve in your browser")}</b><small>${tr("It can open its drafts here for you to approve. It never approves by itself.")}</small></span><input type="checkbox" role="switch" name="approve" value="1"><span class="sw" aria-hidden="true"></span></label>
${maint ? html`<label class="togrow"><span><b>${tr("Approve without the browser")}</b><small>${tr("Maintainers only. It can run its own drafts at once, with no page for you to read first. Turn it on only for a tool you watch.")}</small></span><input type="checkbox" role="switch" name="approve_now" value="1"><span class="sw" aria-hidden="true"></span></label>` : ""}
${maint ? html`<div class="notice" role="note">${px("warn")}<div><b>${tr("You are a maintainer")}</b>${tr("It acts with your role. Its public changes wait as drafts until you approve them here.")}</div></div>` : ""}
<div class="go2"><button class="btn pri big full" name="action" value="allow">${tr("Allow {name}", { name })}</button><button class="btn textonly" name="action" value="deny">${tr("Cancel")}</button></div>
<p class="small center">${tr("Only allow a tool you started yourself. You can cancel it any time on your page.")}</p></form>`;
}

export async function consentAnswer(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  if (p.blocked) return refused(tr("This account cannot connect tools"));
  const f = await req.formData();
  const handle = String(f.get("handle") || "");
  try {
    if (f.get("action") !== "allow") {
      const no = await env.OAUTH_PROVIDER.denyConsent(req, handle);
      return new Response(null, { status: 302, headers: no.headers });
    }
    // Approving by itself is a maintainer's, and it opens the drafts too
    const now = f.get("approve_now") === "1" && p.roles.has("maint");
    const scope = ["board:read", "board:write", ...(f.get("approve") === "1" || now ? ["board:approve"] : []), ...(now ? ["board:approve_now"] : [])];
    const ok = await env.OAUTH_PROVIDER.approveConsent(req, handle, { scope });
    const client = await env.OAUTH_PROVIDER.lookupClient(ok.request.clientId);
    const name = toolName(client && client.clientName);
    const { redirectTo } = await env.OAUTH_PROVIDER.completeAuthorization({ request: ok.request, userId: String(p.id), scope,
      metadata: { client: name }, props: { personId: p.id, client: name } });
    // The grant's id is in the code sent back (userId:grantId:secret): kept
    // here, so the person's page lists the tool at once
    const grant = String(new URL(redirectTo).searchParams.get("code") || "").split(":");
    if (grant.length === 3 && grant[0] === String(p.id) && grant[1])
      await env.DB.prepare("INSERT OR IGNORE INTO mcp_grants (id, person_id, client, scope, created_at) VALUES (?, ?, ?, ?, ?)").bind(grant[1], p.id, name, scope.join(" "), Date.now()).run();
    const h = new Headers(ok.headers);
    h.set("location", redirectTo);
    return new Response(null, { status: 302, headers: h });
  } catch (e) {
    if (dbRefused(e)) throw e;
    return refused(tr("This form ran out or was not opened here. Start again from your tool."));
  }
}

// Every tool of a person, cancelled (a block, a deleted account)
export async function revokeAllGrants(env, personId) {
  const api = env.OAUTH_PROVIDER;
  const kept = (await env.DB.prepare("DELETE FROM mcp_grants WHERE person_id = ? RETURNING id").bind(personId).all()).results;
  if (!api) return;
  for (const g of kept) await api.revokeGrant(g.id, String(personId));
  let cursor;
  do {
    const res = await api.listUserGrants(String(personId), cursor ? { cursor } : {});
    for (const g of res.items) await api.revokeGrant(g.id, String(personId));
    cursor = res.cursor;
  } while (cursor);
}

const day = t => new Date(t * (t < 1e12 ? 1000 : 1)).toLocaleDateString(locale(lang()), { day: "numeric", month: "short", year: "numeric", timeZone: "UTC" });
export async function connectedTools(env, personId) {
  const api = env.OAUTH_PROVIDER;
  if (!api) return "";
  // The Board's own list (at once), and the store's for grants made before it
  const kept = (await env.DB.prepare("SELECT id, client, scope, created_at FROM mcp_grants WHERE person_id = ? ORDER BY created_at").bind(personId).all()).results
    .map(g => ({ id: g.id, metadata: { client: g.client }, scope: g.scope.split(" "), createdAt: g.created_at }));
  let listed = [];
  try { ({ items: listed } = await api.listUserGrants(String(personId))); } catch { if (!kept.length) return html`<div class="box"><h3>${tr("Connected tools")}</h3><p class="small">${tr("The list is not available now. Try again later.")}</p></div>`; }
  const items = [...kept, ...listed.filter(g => !kept.some(k => k.id === g.id))];
  return html`<div class="box"><h3>${tr("Connected tools")}</h3>${items.length ? html`<ul class="tools">${items.map(g => html`<li><span><b>${(g.metadata && g.metadata.client) || tr("A tool")}</b>
<small>${g.scope.map(s => SHORT[s] ? tr(SHORT[s]) : s).join(", ")} · ${tr("since {date}", { date: day(g.createdAt) })}</small></span>
<form method="post" action="/board/me/tools/cancel"><input type="hidden" name="grant" value="${g.id}"><button class="btn small quiet">${tr("Cancel")}</button></form></li>`)}</ul>`
  : html`<p class="small">${tr("None. A coding tool connects at {url}.", { url: `${env.ORIGIN}/board/mcp` })}</p>`}</div>`;
}
export async function cancelTool(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  const id = String((await req.formData()).get("grant") || "");
  if (id) await env.DB.prepare("DELETE FROM mcp_grants WHERE id = ? AND person_id = ?").bind(id, p.id).run();
  if (id && env.OAUTH_PROVIDER) await env.OAUTH_PROVIDER.revokeGrant(id, String(p.id));
  return done("/board/me", "saved");
}
