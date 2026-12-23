// One request: where it is, what happened so far, votes and follows.
import { html, redirect } from "../http.js";
import { timeTag } from "../when.js";
import { langName } from "../translate.js";
import { requestById } from "../db.js";
import { stream, viaLabel, wordDiff } from "../history.js";
import { currentPerson } from "../auth/session.js";
import { canSee, readyBlock } from "../requests.js";
import { commentCard, commentForm, topComment } from "../comments.js";
import { doneBlock, manageItems } from "../maint.js";
import { workParts } from "../claims.js";
import { mediaBlock, logsBlock, joinedTo } from "../media.js";
import { askBlock, askForm } from "../asks.js";
import { takeBlock } from "../takedown.js";
import { originLine } from "../imports.js";
import { planChip, planChoices } from "../plans.js";
import { heardBy } from "../notify.js";
import { zyper } from "./zyper.js";
import { page, notFound } from "./layout.js";
import { chip, voteButton, itemNo, KIND, STATUS, STEPS, versionOf } from "./parts.js";
import { PUBLIC, cardUrl } from "../card.js";
import { hhName } from "./parts.js";
import { tr, trStored } from "../i18n.js";


// Where a request is, in words: the step, what it means, what comes next,
// and five segments filled up to it (the current one in the accent)
function says(r) {
  switch (r.status) {
    case "new": return tr("Waiting for a maintainer to accept it.");
    case "accepted": return r.needs_design ? tr("On the board. Its design needs agreeing before work starts.") : tr("On the board. Waiting for someone to work on it.");
    case "progress": return r.merged ? tr("The fix is merged. It comes in the next test build.") : tr("Someone is working on it.");
    case "ready": return tr("Try it in {v}, then say if it works.", { v: r.ready_in });
    case "released": return r.released_in ? tr("Released in {v}. Get it with System Update.", { v: r.released_in }) : tr("Released: it is live now.");
    default: return "";
  }
}
// A closed item's line: a reporter's take-down says so itself; any other
// close is "Closed: why"
function closedLine(r) {
  return html`<p class="closed">${r.close_reason && r.close_reason.startsWith("The reporter took it down") ? trStored(r.close_reason) : r.close_reason ? tr("{status}: {reason}", { status: tr(STATUS[r.status]), reason: trStored(r.close_reason) }) : tr(STATUS[r.status])}</p>`;
}

// What was merged here, except posts later hidden or by someone blocked
async function mergedHere(env, r) {
  const ids = (await joinedTo(env, r)).filter(x => x.status === "merged").map(x => x.id);
  return !ids.length ? [] : (await env.DB.prepare(`SELECT r.id, r.title, r.body, r.handheld, r.found_on FROM requests r LEFT JOIN people pe ON pe.id = r.person_id
    WHERE r.id IN (${ids.join(",")}) AND COALESCE(pe.blocked, 0) = 0 ORDER BY r.id`).all()).results;
}
export async function requestPage(req, env, id, extra = {}, url = null) {
  const p = await currentPerson(req, env);
  const r = await requestById(env.DB, id, p ? p.id : 0);
  if (r && r.status === "merged" && r.merged_into) return redirect(`/board/${r.merged_into}?merged=${r.id}`);
  if (!canSee(r, p)) return notFound();
  const show = url && url.searchParams.get("show") === "comments" ? "comments" : "all";
  // The page's parts read the database at once, not one after another
  const [entries, work, ready, pics, logs, asked, ask, take, takeEnd, also, choices] = await Promise.all([
    stream(env, r, p, { show }), doneBlock(env, r, p).then(done => workParts(env, r, p, done)), readyBlock(env, r, p), mediaBlock(env, r, p),
    logsBlock(env, r, p), askBlock(env, r, p), askForm(env, r, p), takeBlock(env, r, p, "top"), takeBlock(env, r, p, "end"), mergedHere(env, r),
    p && p.roles.has("maint") ? planChoices(env) : []]);
  const follows = r.followed || (p && r.person_id === p.id);
  let sent = "";
  const joined = url && Number(url.searchParams.get("joined"));
  const from = url && Number(url.searchParams.get("merged"));
  if (from) sent = html`<p class="sentnote" role="status"><b>${tr("#{id} joined this request.", { id: from })}</b> ${tr("Its votes and followers are here now.")}</p>`;
  if (joined) sent = html`<p class="sentnote" role="status"><b>${tr("Added.")}</b> ${tr("You vote for it and follow it. Your logs reach its developers now; your words show here once a maintainer looks at them.")}</p>`;
  if (url && url.searchParams.get("sent") === "1" && p && r.person_id === p.id) {
    const way = await heardBy(env.DB, p.id);
    sent = html`<div class="sentnote" role="status">${zyper("hop", "small")}<p><b>${tr("Sent.")}</b> ${r.status !== "new" ? tr("Accepted. Your request is on the board now.") : way ? tr("It shows as New until a maintainer accepts it. You hear at each step by {way}, and on the board's Updates.", { way: tr(way) }) : tr("It shows as New until a maintainer accepts it. You hear at each step, and on the board's Updates.")}</p></div>`;
  }
  // A public item's link picture is its own card (src/card.js)
  const card = PUBLIC.includes(r.status) ? { image: cardUrl(env, r), imageAlt: r.kind === "bug" ? tr("Bug #{id} on the ZyperOS Board: {title}", { id: r.id, title: r.title }) : tr("Idea #{id} on the ZyperOS Board: {title}", { id: r.id, title: r.title }) } : {};
  const menu = html`${ask}${manageItems(r, p, choices)}`;
  const comments = entries.filter(e => e.kind === "comment").map(e => e.comment);
  const top = topComment(comments), last = comments.length ? comments[comments.length - 1].id : 0;
  return page({ title: r.title, person: p || null, description: r.body || undefined, crumb: `#${r.id}`, ...card, body: html`${sent}
<article class="rq1">
${take}
${asked}
<p class="meta">${tr(KIND[r.kind])} · ${hhName(r.handheld)}${r.board ? html` · ${r.board}` : ""}${r.found_on ? html` · ${tr("found on {v}", { v: trStored(r.found_on) })}` : ""}${r.installed ? html` · ${trStored(r.installed)}` : ""}${r.restart ? html` · ${tr("Last Restart {code}", { code: r.restart })}` : ""}</p>
<h1 class="title">${itemNo(r.id)} ${r.title}</h1>
${originLine(r)}
<div class="head">${statusPill(r)}<div class="acts">${voteButton(r)}<form method="post" action="${`/board/${r.id}/follow`}"><button class="btn${follows ? " pri" : ""}" type="submit">${follows ? tr("Following") : tr("Follow")}</button></form>${work.interest}${String(menu).trim() ? html`<details class="manage"><summary class="btn">${tr("Manage")}</summary><div class="pop">${menu}</div></details>` : ""}</div></div>
${STEPS.includes(r.status) ? html`<p class="stepsay">${says(r)}</p>` : ""}
${planChip(r)}${r.status === "progress" && r.merged ? html`<p>${chip(r)}</p>` : ""}${r.needs_design && r.status !== "released" ? html`<p><span class="chip design">${tr("Needs design")}</span></p>` : ""}
${r.status === "new" ? html`<p class="small">${tr("Only you and signed-in people see it until a maintainer accepts it.")}</p>` : ""}
${work.note || ""}${work.card ? html`<section class="work work-full">${work.card}</section><details class="work work-fold"><summary>${work.summary}</summary>${work.card}</details>` : ""}
${ready}
${extra.top || ""}
${r.body ? html`<p class="body">${r.body}</p>` : ""}
${r.orig_title ? html`<details class="orig"><summary>${tr("Translated from {language}", { language: langName(r.lang) })}</summary><p class="body"><b>${r.orig_title}</b>
${r.orig_body || ""}</p></details>` : ""}
${pics}
${extra.main || ""}
${logs}
${also.length ? html`<section class="also"><h2>${tr("Also reported")}</h2>${also.map(a => html`<div class="box"><p class="meta">#${a.id} · ${hhName(a.handheld)}${a.found_on ? html` · ${a.found_on}` : ""}</p><h3>${a.title}</h3>${a.body ? html`<p class="body">${a.body}</p>` : ""}</div>`)}</section>` : ""}
${extra.side || ""}
<section class="activity" aria-label="${tr("Activity")}"><div class="acthead"><h2>${tr("Activity")}</h2><nav class="showsw" aria-label="${tr("Show")}"><a href="?show=all"${show === "all" ? html` aria-current="page"` : ""}>${tr("Everything")}</a><a href="?show=comments"${show === "comments" ? html` aria-current="page"` : ""}>${tr("Comments")} · ${comments.length}</a></nav></div>
<ol class="stream">${entries.map(e => entry(e, r, p, { top, last }))}</ol>
${commentForm(r, p)}</section>
${takeEnd}
</article>` });
}

// One line of the Activity: a step, an edit, files, Interested, or a comment
function entry(e, r, p, o) {
  if (e.kind === "comment") return commentCard(e.comment, r, p, { top: o.top && o.top.id === e.comment.id, last: o.last === e.comment.id });
  const team = p && p.roles.has("mod");
  const v = viaLabel(e.via);
  const via = v === "MCP" ? html` <span class="via"${team ? html` title="${e.via}"` : ""}>${tr("via MCP")}</span>` : "";
  const when = timeTag(e.at);
  const said = e.kind === "edit" || e.kind === "files" || e.kind === "interest" || e.kind === "urgent" ? html`${e.who ? html`<b>${e.who}</b> ` : ""}${e.text}${e.kind === "urgent" ? html` (${tr("only maintainers see this")})` : ""}` : html`${trStored(e.text)}`;
  const change = e.kind === "edit" && e.old !== undefined
    ? e.edit === "translate" ? html`<details><summary>${tr("Show the original")}</summary><p class="old">${e.old}</p></details>`
    : html`<details><summary>${tr("Show the change")}</summary><p class="old">${wordDiff(e.old, e.neu).map(d => { const sp = d.text.endsWith("\n") ? "" : " "; return d.op === "-" ? html`<del>${d.text}</del>${sp}` : d.op === "+" ? html`<ins>${d.text}</ins>${sp}` : html`${d.text}${sp}`; })}</p></details>` : "";
  return html`<li class="${"ev k-" + e.kind}"${e.title ? html` title="${e.title}"` : ""}><span>${said}${via} · ${when}</span>${change}</li>`;
}

// Where it is: five small marks up to the current step, its name and what
// comes next; a closed item says why
function statusPill(r) {
  const cur = STEPS.indexOf(r.status);
  if (cur < 0) return closedLine(r);
  return html`<p class="statpill" title="${says(r)}"><span class="marks" aria-hidden="true">${STEPS.map((k, i) => html`<i${i <= cur ? html` class="on"` : ""}></i>`)}</span><b>${tr(STATUS[r.status])}${versionOf(r) ? ` ${versionOf(r)}` : ""}</b><span class="small">${tr("step {n} of 5", { n: cur + 1 })}${cur < 4 ? html`<span class="nx"> · ${tr("next: {step}", { step: tr(STATUS[STEPS[cur + 1]]) })}</span>` : ""}</span></p>`;
}
