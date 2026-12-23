// The "For you" lane at the top of the Control Room (src/for-you.js has its
// rows and their order): a row says who waits and since when, the question,
// where it is from and who asks; a press opens it to its facts and buttons.
// A row is a <details>, so it opens with no script, and one is open at a
// time (they share a name). ?row=<id> opens one from a link.
//
// What the Board itself decides is answered here, with the forms that do it on
// their own pages, and so is a decision that a session posted
// (src/decisions.js). The rest leads to its place: a session's other question
// to its session, a pull request to GitHub.
import { html, raw } from "../http.js";
import { tr, tk } from "../i18n.js";
import { RANKS } from "../for-you.js";
import { draftBox, draftAct, draftWords, toolName } from "../mcp/drafts.js";
import { closeWords } from "../takedown.js";
import { FACTS, SENDS, visible } from "../decisions.js";
import { span, GH, OFF, WAITS, ALARM, alarmSays } from "./control-room.js";

const TAG = { contributor: tk("Contributor"), line: tk("Holds the line") };
// What the page answers itself is level 1, what only its session may hear is
// level 3. A step on GitHub or on an alarm is no answer of this page
const KIND = { pull: { level: null, answer: "github" }, session: { level: 3, answer: "session" }, draft: { level: 1, answer: "page" },
  posts: { level: 1, answer: "review" }, close: { level: 1, answer: "page" }, alarm: { level: null, answer: "alarm" } };
const kindOf = r => (r.kind !== "decision" ? KIND[r.kind] : { level: r.decision.level, answer: r.decision.shown === 3 ? "session" : "page" });
const ASKED = { reply: tk("Reply"), approve: tk("Approval"), choice: tk("Choice"), session: tk("In a session") };
const FACT = { changes: tk("What changes"), breaks: tk("What can break"), touches: tk("Who it touches"), undo: tk("How to undo it") };
const STATE = { answered: tk("Sent to its session"), work: tk("In work"), done: tk("Done"), expired: tk("Expired"), withdrawn: tk("Withdrawn") };
// A decision that closed longer ago than this is one line under the rows
const IN_PLACE = 3600000;
// A reply's own two answers are the Board's words; any other is its session's
const labelOf = (d, key) => { const a = d.answers.find(x => x.key === key), own = a && SENDS.find(x => x.key === key && x.label === a.label); return own ? tr(own.label) : a ? a.label : key; };
const asker = (d, room) => (d.session && room.names.get(d.session)) || toolName(d.client);
const place = url => { const h = new URL(url).hostname; return h === "github.com" ? tr("Open on GitHub") : /(^|\.)discord\.com$/.test(h) ? tr("Open on Discord") : h; };
// GitHub's name and the Board's are the same in every language
const from = kind => (kind === "pull" ? "GitHub" : kind === "session" ? tr("In a session") : kind === "alarm" ? tr("Alarm") : "Board");
// A session that waits with no question of its own: what the app shows there
const ASKS = { permission: tk("It asks for a permission."), form: tk("It waits for a form."), answer: tk("It waits for your answer.") };
const upper = s => s[0].toUpperCase() + s.slice(1);
const sessionName = s => s.title || s.folder || tr("No name");

// A row in words: who, question and its second line, who asks, facts as
// [label, value], a line above the buttons, and its links as [words, address]
function say(r, t, room) {
  switch (r.kind) {
    case "decision": { const d = r.decision, title = asker(d, room);
      return { who: d.who, q: d.question, sub: d.reply ? tr("To {name}", { name: d.reply.to }) : "", by: title,
        facts: [...FACTS.filter(k => d.facts[k]).map(k => [tr(FACT[k]), d.facts[k]]), ...(d.facts.more || []).map(m => [m.label, m.value]), ...(d.shown === 3 && d.answers.length ? [[tr("Answers it offers"), d.answers.map(a => a.label).join(" · ")]] : [])],
        note: d.shown !== 3 ? "" : [d.level === 2 ? tr("It changes production, or it cannot be undone.") : "", tr("Answer it in its session: {title}.", { title })].filter(Boolean).join(" "),
        links: d.url ? [[place(d.url), d.url]] : [] }; }
    case "pull": return { who: r.author, q: tr("Pull request #{n} waits for: {list}", { n: r.pr, list: r.waits.map(w => tr(WAITS[w.what])).join(", ") }), sub: r.title,
      facts: r.waits.map(w => [tr(WAITS[w.what]), tr("waits {age}", { age: span(t - w.since) })]), links: [[tr("Open on GitHub"), `${GH}pull/${r.pr}`]] };
    case "session": { const s = r.session, title = sessionName(s);
      return { who: title, q: s.ask || (s.state !== "waits" ? upper(s.refused_what ? tr("a step was refused: {what}", { what: s.refused_what }) : tr("a step was refused")) : tr(ASKS[s.why] || ASKS.answer)), by: s.app,
        facts: [...(s.recap ? [[tr("Its last words"), s.recap]] : []), ...(s.answers.length ? [[tr("Answers it offers"), s.answers.join(" · ")]] : []),
          [tr("Can it wait?"), s.blocked ? tr("No, its work stops until you answer.") : tr("Yes, the session says so.")],
          ...(r.rank === 0 ? [[tr("Why it is high"), tr("Its branch is a contributor's pull request.")]] : r.rank === 1 ? [[tr("Why it is high"), tr("A merge train waits behind its job in the build queue.")]] : []),
          ...(s.branch ? [[tr("Branch"), s.branch]] : [])],
        note: s.app ? tr("Answer it in its session: {title}, in {app}.", { title, app: s.app }) : tr("Answer it in its session: {title}.", { title }),
        links: s.pr ? [[tr("Pull request #{n}", { n: s.pr }), `${GH}pull/${s.pr}`]] : [] }; }
    case "draft": { const b = r.box, d = b.drafts[0];
      return { who: b.id ? tr("Item #{n}", { n: b.id }) : tr("A new post"), q: b.drafts.map(draftAct).join(" · "), sub: b.id ? d.item_title || "" : "", by: [...new Set(b.drafts.map(x => toolName(x.client)))].join(", "),
        facts: b.drafts.flatMap(x => [[draftAct(x), draftWords(x)], ...(x.why ? [[tr("Why"), x.why]] : []), ...(x.result ? [[tr("Last try"), x.result]] : [])]), links: b.id ? [[tr("Open the item"), `/board/${b.id}`]] : [] }; }
    case "posts": return { who: tr("{n} new posts", { n: r.n }), q: tr("Review the posts that ZyperBot could not decide"), by: "ZyperBot", facts: [], note: tr("In To review, each post has its own buttons."), links: [[tr("Open To review"), "/board/inbox"]] };
    case "close": { const c = r.ask;
      return { who: c.name || tr("The reporter"), q: tr("Asks to close #{id}", { id: c.id }), sub: c.title, facts: [[tr("Why"), tr(closeWords(c, c.close_ask))], ...(c.close_ask_note ? [[tr("Note"), c.close_ask_note]] : [])],
        note: tr("Others share it, so a maintainer decides."), links: [[tr("Open the item"), `/board/${c.id}`]] }; }
    case "alarm": return { who: tr(ALARM[r.alarm.key]), q: upper(r.says), by: r.by, facts: [[tr("The alarm now"), alarmSays(r.alarm, t) || tr("It is on.")]], links: [[tr("Open the alarm"), `#al-${r.alarm.key}`]] };
  }
}

// The buttons that answer here, then the links. The first link is the row's
// main button when nothing answers here
function answers(r, w) {
  if (r.kind === "decision") return decide(r.decision, w);
  if (r.kind === "draft") return html`${draftBox(r.box, { lane: true })}<div class="fya">${w.links.map(([l, href]) => html`<a class="fyl" href="${href}">${l}</a>`)}</div>`;
  const close = (decide, words, pri) => html`<form method="post" action="${`/board/${r.ask.id}/close-ask`}"><input type="hidden" name="back" value="control-room"><input type="hidden" name="decide" value="${decide}"><button class="${pri ? "btn pri" : "btn"}">${words}</button></form>`;
  const here = r.kind === "close", main = !here && r.kind !== "session";
  return html`<div class="fya">${here ? html`${close("close", tr("Close it"), true)}${close("keep", tr("Keep it open"))}` : ""}${w.links.map(([l, href]) => html`<a class="${main ? "btn pri" : "fyl"}" href="${href}">${l}</a>`)}</div>`;
}
const link = ([l, href]) => html`<a class="fyl" href="${href}">${l}</a>`;
// The messages a reply answers, folded; and its text, which is what goes out
const exchange = (d, t) => (d.reply.exchange.length ? html`<details class="fold" id="${`ex-${d.id}`}"><summary>${tr("The exchange, {n} messages", { n: d.reply.exchange.length })}</summary><ol class="exch">${d.reply.exchange.map(m => html`<li${m.me ? raw(' class="me"') : ""}><b>${visible(m.name)}</b>${m.at ? html` <time datetime="${new Date(m.at).toISOString()}">${tr("{age} ago", { age: span(t - m.at) })}</time>` : ""}<p>${visible(m.text)}</p></li>`)}</ol></details>` : "");
const rowsFor = s => Math.min(16, Math.max(4, s.split("\n").reduce((n, l) => n + 1 + Math.floor(l.length / 90), 0)));
// A decision's own form: the version it shows goes with the answer. One of
// level 2 opens its held button first (public/board/board.js), and without
// that button the Board refuses the answer
function decide(d, w) {
  if (d.shown === 3) return w.links.length ? html`<div class="fya">${w.links.map(link)}</div>` : "";
  const held = d.shown === 2, before = d.answer_version, old = before && before < d.version;
  // Taken back: the words are there as they were sent
  const words = d.reply && (before === d.version && d.answer_text ? d.answer_text : d.reply.text), field = `say-${d.id}-${d.version}`;
  return html`${old ? html`<div class="chg"><p>${tr("It changed since your answer, so that answer does not count. Read it again.")}</p><p class="small">${tr("Your answer was: {answer}", { answer: labelOf(d, d.answer) })}</p>${d.answer_text ? html`<details class="fold" id="${`was-${d.id}`}"><summary>${tr("The text of that answer")}</summary><blockquote class="exact">${d.answer_text}</blockquote></details>` : ""}</div>` : ""}
<form method="post" action="${`/board/control-room/decisions/${d.id}`}" class="dec"><input type="hidden" name="version" value="${d.version}">${d.reply ? html`<label for="${field}">${tr("Your reply, as it will be sent")}</label><textarea id="${field}" name="text" rows="${rowsFor(words)}" maxlength="10000">
${words}</textarea>` : ""}${held ? html`<input type="hidden" name="answer" value=""><input type="hidden" name="held" value="">` : ""}
<div class="fya ans">${d.answers.map((a, i) => (held ? html`<button type="button" class="${i ? "btn" : "btn pri"}" data-gate="${a.key}">${a.label}</button>` : html`<button class="${i ? "btn" : "btn pri"}" name="answer" value="${a.key}">${labelOf(d, a.key)}</button>`))}${w.links.map(link)}</div>
${held ? html`<div class="gate" hidden><p>${tr("Hold the button for one and a half seconds. A short press does nothing.")}</p><div class="fya"><button type="button" class="btn pri hold" data-hold><i></i><span></span></button><button type="button" class="btn quiet" data-back>${tr("Back")}</button></div></div>` : ""}</form>`;
}
// A decision that was answered stays in its place, quiet, with how far it is.
// Undo is there until its session took the answer
function quiet(r, t, asked, room) {
  const d = r.decision, w = say(r, t, room), undo = d.now === "answered", label = d.answer && d.now !== "withdrawn" ? labelOf(d, d.answer) : "";
  const facts = [...(label ? [[tr("Your answer"), label]] : []), ...(d.note ? [[tr("Note"), d.note]] : []), ...w.facts];
  return html`<details class="fy did k-decision" name="for-you" id="${`fy-${r.id}`}"${asked === r.id ? raw(" open") : ""}><summary><span class="who">${w.who}</span><span class="q">${w.q}${w.sub ? html`<small>${w.sub}</small>` : ""}</span>
<span class="fyt">${label ? html`<b class="said">${label}</b>` : ""}<span class="${`res is-${d.now}`}">${tr(STATE[d.now])}</span>${undo ? html`<button class="undo" form="${`undo-${d.id}`}">${tr("Undo")}</button>` : ""}</span></summary>
<div class="fyb">${d.now === "expired" ? html`<p class="lv">${tr("No session took your answer within a day, so it does not count any more.")}</p>` : ""}${facts.length ? html`<dl class="facts">${facts.map(([a, b]) => html`<div><dt>${a}</dt><dd>${b}</dd></div>`)}</dl>` : ""}${d.answer_text && label ? html`<p class="lbl">${tr("The exact text")}</p><blockquote class="exact">${d.answer_text}</blockquote>` : ""}${d.reply ? exchange(d, t) : ""}
${undo ? html`<form method="post" action="${`/board/control-room/decisions/${d.id}/undo`}" id="${`undo-${d.id}`}"></form>` : ""}${w.links.length ? html`<div class="fya">${w.links.map(link)}</div>` : ""}</div></details>`;
}
function row(r, t, asked, room) {
  if (r.quiet) return quiet(r, t, asked, room);
  const w = say(r, t, room), rank = RANKS[r.rank], k = kindOf(r), d = r.decision, changed = d && d.answer_version && d.answer_version < d.version;
  // A draft's own form shows its words, once, in their edit box
  const facts = r.kind === "draft" ? [] : w.facts;
  return html`<details class="${`fy k-${r.kind}`}" name="for-you" id="${`fy-${r.id}`}"${asked === r.id ? raw(" open") : ""}><summary><span class="who">${w.who}<small>${tr("waits {age}", { age: span(t - r.since) })}</small></span><span class="q">${w.q}${w.sub ? html`<small>${w.sub}</small>` : ""}</span>
<span class="fyt">${TAG[rank] ? html`<span class="${`tg ${rank}`}">${tr(TAG[rank])}</span>` : ""}${changed ? html`<span class="tg line">${tr("Changed since your answer")}</span>` : ""}<span class="tg">${d ? (ASKED[d.kind] ? tr(ASKED[d.kind]) : "Board") : from(r.kind)}</span>${w.by ? html`<span class="by">${tr("from {name}", { name: w.by })}</span>` : ""}</span></summary>
<div class="fyb">${facts.length ? html`<dl class="facts">${facts.map(([a, b]) => html`<div><dt>${a}</dt><dd>${b}</dd></div>`)}</dl>` : ""}${w.note ? html`<p class="${k.answer === "session" ? "lv" : "fyn"}">${w.note}</p>` : ""}${d && d.reply ? exchange(d, t) : ""}${answers(r, w)}</div></details>`;
}
// What the lane cannot know now, so that "nothing waits" is never said for a
// source that gave nothing: GitHub, and this maintainer's own silent machines
function gaps(room, me) {
  return [...(room.sources.github ? [] : [tr(OFF.prs)]), ...room.machines.filter(m => m.person_id === me && m.silent).map(m => tr("{name} is silent, so its sessions are not here.", { name: m.name }))];
}
export function lane(room, me, asked) {
  const t = room.now, closed = r => r.quiet && r.decision.closed_at && (t - r.decision.closed_at > IN_PLACE || !r.decision.answer);
  const rows = room.forYou.filter(r => !closed(r)), past = room.forYou.filter(closed).sort((a, b) => b.decision.closed_at - a.decision.closed_at), n = rows.filter(r => !r.quiet).length, missing = gaps(room, me);
  return html`<section class="foryou" id="for-you"><div class="fyh"><h2>${tr("For you")} <span class="${n ? "cnt some" : "cnt"}">${n}</span></h2><p>${n ? tr("Each one waits for your answer. Contributors come first.") : missing.length ? "" : tr("Nothing waits for you.")}${missing.map(x => html` <span class="gap">${x}</span>`)}</p></div>
${rows.map(r => row(r, t, asked, room))}${past.length ? html`<details class="fold past" id="fy-past"${past.some(r => r.id === asked) ? raw(" open") : ""}><summary>${tr("Closed in the last day, {n}", { n: past.length })}</summary><ol class="log">${past.map(({ decision: d }) => html`<li><time datetime="${new Date(d.closed_at).toISOString()}">${span(t - d.closed_at)}</time><span>${d.who}: ${d.question} <b>${d.now === "withdrawn" ? tr(STATE.withdrawn) : labelOf(d, d.answer)}</b>${d.note ? html` · ${d.note}` : ""}</span></li>`)}</ol></details>` : ""}</section>`;
}

// The rows that wait as data, for the MCP's control_room
export const laneWords = room => room.forYou.filter(r => !r.quiet).map(r => {
  const w = say(r, room.now, room), k = kindOf(r), s = r.kind === "session" && r.session, d = r.decision;
  return { id: r.id, kind: r.kind, rank: RANKS[r.rank], since: new Date(r.since).toISOString(), who: w.who, question: w.q, ...(w.sub ? { about: w.sub } : {}), from: w.by || null, level: k.level, answered_in: k.answer,
    facts: w.facts.map(([label, value]) => ({ label, value })), url: `/board/control-room?row=${r.id}`,
    ...(r.pr ? { pr: r.pr } : {}), ...(d ? { decision: d.id, version: d.version, asks: d.kind, answers: d.answers.map(a => a.label), ...(d.session ? { session: d.session } : {}) } : {}), ...(r.box ? { item: r.box.id || null, drafts: r.box.drafts.map(d => d.id) } : {}), ...(r.ask ? { item: r.ask.id } : {}), ...(r.n ? { posts: r.n } : {}), ...(r.alarm ? { alarm: r.alarm.key } : {}),
    ...(s ? { session: s.host || s.session, answers: s.answers, blocked: s.blocked } : {}) };
});
