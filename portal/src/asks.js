// What the Discord threads showed developers ask again and again. A developer
// working on a request (or a maintainer) ticks what is missing; the reporter
// and those who voted hear it, the request shows "Waiting for an answer", and
// the reporter's next comment or log file answers it. One reminder after 7 days.
import { html, redirect, done } from "./http.js";
import { now, requestById, addEvent } from "./db.js";
import { currentPerson } from "./auth/session.js";
import { notify } from "./notify.js";
import { readsLogs } from "./media.js";
import { unlimited } from "./limits.js";
import { notFound } from "./pages/layout.js";
import { tr, en, tk } from "./i18n.js";

export const NEEDS = {
  logs: { ask: tk("your logs"), label: tk("Your logs"), how: tk("The Logs part of this page says how to get them.") },
  board: { ask: tk("your board"), label: tk("Your board"), how: tk("Printed on the board under the back cover, as ZyperOS Installer's Board step lists it. A picture of it helps too.") },
  version: { ask: tk("your ZyperOS version"), label: tk("Your ZyperOS version"), how: tk("MENU > About ZyperOS shows it.") },
  install: { ask: tk("how you installed it"), label: tk("How you installed it"), how: tk("ZyperOS Installer's Erase and install, its Update card, its Update over Flash Drive, or System Update on the handheld.") },
  restart: { ask: tk("the Last Restart code"), label: tk("The Last Restart code"), how: tk("MENU > About ZyperOS > Last Restart, for example K1W · 0.6 s.") },
  game: { ask: tk("the game or port"), label: tk("The game or port"), how: tk("Its system, and its file name with the file type, for example .gba or .zip.") },
  card: { ask: tk("your card"), label: tk("Your card"), how: tk("Its brand and size, and if other cards do the same.") },
  retry: { ask: tk("a try on the newest version"), label: tk("A try on the newest version"), how: tk("Try it again on the newest version and say if it still happens.") },
  picture: { ask: tk("a picture or video"), label: tk("A picture or video"), how: tk("Of the screen when it happens. Add a picture under Pictures, or a link to a video in a comment.") },
};
const OPEN = r => r && !["closed", "merged", "hidden", "draft", "released"].includes(r.status);
const keys = s => String(s || "").split(",").filter(k => NEEDS[k]);
// What a request still waits for, for its email (src/notify.js)
export const waitingFor = r => (OPEN(r) ? keys(r.asked) : []);
// Whether an update ({ request_id, text, asker }) is an ask, or the reminder of
// one: the whole sentence ask() or remind() writes, with who asked (asked_by
// stays after the answer), this request and nothing but the things above, so a
// name, a title or a comment that holds the same words is never taken for one
const whole = (text, said) => {
  const [a, b] = said.split("\0"), t = String(text || "");
  return t.length > a.length + b.length && t.startsWith(a) && t.endsWith(b)
    && t.slice(a.length, t.length - b.length).split(", ").every(w => Object.values(NEEDS).some(n => n.ask === w));
};
export const isReminder = u => whole(u.text, en("Still waiting for your answer on #{id}: {list}.", { id: u.request_id, list: "\0" }));
export const isAsk = u => isReminder(u) || (!!u.asker && whole(u.text, en("{name} asks you about #{id}: {list}. Open the page to answer.", { name: u.asker, id: u.request_id, list: "\0" })));
const words = ks => ks.map(k => NEEDS[k].ask).join(", ");
export const NOTE_MAX = 300;

export async function ask(req, env, ctx, id) {
  const p = await currentPerson(req, env);
  const r = p && (p.roles.has("mod") || await readsLogs(env, id, p)) && await requestById(env.DB, id);
  if (!OPEN(r)) return notFound();
  const f = await req.formData();
  const ks = [...new Set(f.getAll("need").flatMap(v => String(v).split(",")))].filter(k => NEEDS[k]);
  if (!ks.length || !(await askReporter(env, ctx, p, r, ks, f.get("note"), { origin: p.roles.has("maint") }))) return redirect(`/board/${id}#ask`);
  return done(`/board/${id}#ask`, "asked-reporter");
}

// The ask itself, by a person or by ZyperBot (src/zyperbot.js), whose words
// are the Board's own: a reporter with no Board account (Zyper's forms) hears
// ZyperBot's ask, and a maintainer's, on Discord, as they hear a maintainer's
// steps. A developer's ask waits on the page. False when
// the request was asked already today and `by` is no maintainer.
export async function askReporter(env, ctx, by, r, ks, rawNote, { origin = false } = {}) {
  // Once a day a request, so asking cannot become a flood of messages; a
  // maintainer asks again when they need to, and the newest ask shows
  if (!unlimited(by) && r.asked_at && r.asked_at > now() - 86400000) return false;
  const note = String(rawNote || "").replace(/\s+/g, " ").trim().slice(0, NOTE_MAX) || null;
  await env.DB.prepare("UPDATE requests SET asked = ?, asked_note = ?, asked_by = ?, asked_at = ?, asked_reminded = 0 WHERE id = ?").bind(ks.join(","), note, by.id, now(), r.id).run();
  await addEvent(env.DB, r.id, en("{name} asked for {list}", { name: by.name, list: words(ks) }), by.id);
  await notify(env, ctx, r.id, en("{name} asks you about #{id}: {list}. Open the page to answer.", { name: by.name, id: r.id, list: words(ks) }), { to: ["reporter", ...await voters(env, r.id)], actor: by.id, origin });
  return true;
}

// When the reporter was last asked for logs, or null. requests.asked is the
// newest ask only, and is gone with its answer: the item's history keeps each,
// as askReporter writes it ("{name} asked for {list}"). Only a line whose whole
// end is things from NEEDS is one, so no name can pass for it
export async function lastLogsAsk(env, id) {
  const rows = (await env.DB.prepare("SELECT text, created_at FROM events WHERE request_id = ? AND text LIKE '% asked for %' ORDER BY created_at DESC, id DESC").bind(id).all()).results;
  const all = Object.values(NEEDS).map(n => n.ask), hit = rows.find(e => { const list = e.text.split(" asked for ").at(-1).split(", "); return list.includes(NEEDS.logs.ask) && list.every(w => all.includes(w)); });
  return hit ? hit.created_at : null;
}

const voters = async (env, id) => (await env.DB.prepare("SELECT person_id AS id FROM votes WHERE request_id = ?").bind(id).all()).results.map(x => x.id);

// Who answers an ask: the ask goes to the reporter and to everyone who voted
// for it, so any of them, with a comment, logs, a picture or a video. A post
// with no reporter on the Board (moved from Discord or GitHub): anyone but
// those on the asking side, the asker and the developers working on it.
async function mayAnswer(env, r, p) {
  if (!p || p.id === r.asked_by) return false;
  if (r.person_id) return r.person_id === p.id
    || !!(await env.DB.prepare("SELECT 1 FROM votes WHERE request_id = ? AND person_id = ?").bind(r.id, p.id).first());
  return !(await env.DB.prepare("SELECT 1 FROM claim_people WHERE request_id = ? AND person_id = ?").bind(r.id, p.id).first());
}

// A comment or a file from someone the ask went to answers what was asked.
// Gives the asker's id when they were told so
export async function answered(env, ctx, r, p) {
  if (!r.asked || !(await mayAnswer(env, r, p))) return null;
  await env.DB.prepare("UPDATE requests SET asked = NULL, asked_note = NULL WHERE id = ?").bind(r.id).run();
  await addEvent(env.DB, r.id, en("{name} answered", { name: p.name }), p.id);
  if (r.asked_by) await notify(env, ctx, r.id, en("{name} answered on #{id}.", { name: p.name, id: r.id }), { to: r.asked_by, actor: p.id });
  // ZyperBot's own ask (src/zyperbot.js): the reporter's answer sends the post
  // back to it for one more read. Another's answer goes to the maintainer
  // instead: anyone can vote, so others' words never steer its steps
  if (p.id === r.person_id) await env.DB.prepare(`UPDATE bot_reviews SET requeued_at = ? WHERE request_id = ? AND action = 'ask_reporter' AND round = 1 AND requeued_at IS NULL
    AND ? = (SELECT CAST(value AS INTEGER) FROM settings WHERE key = 'zyperbot_person')`).bind(now(), r.id, r.asked_by || 0).run();
  return r.asked_by || null;
}

// The developer saw the answer somewhere else (a vote's comment, Discord)
export async function markAnswered(req, env, id) {
  const p = await currentPerson(req, env);
  const r = p && (p.roles.has("mod") || await readsLogs(env, id, p)) && await requestById(env.DB, id);
  if (!r) return notFound();
  if (r.asked) {
    await env.DB.prepare("UPDATE requests SET asked = NULL, asked_note = NULL WHERE id = ?").bind(id).run();
    await addEvent(env.DB, id, en("{name} marked the question answered", { name: p.name }), p.id);
  }
  return redirect(`/board/${id}#ask`);
}

// Daily: one reminder 7 days after the ask
export async function remind(env, ctx, t = now()) {
  const due = (await env.DB.prepare(`SELECT id, asked FROM requests WHERE asked IS NOT NULL AND asked_reminded = 0 AND asked_at < ?
    AND status NOT IN ('closed', 'merged', 'hidden', 'draft', 'released')`).bind(t - 7 * 86400000).all()).results;
  for (const r of due) {
    await env.DB.prepare("UPDATE requests SET asked_reminded = 1 WHERE id = ?").bind(r.id).run();
    await notify(env, ctx, r.id, en("Still waiting for your answer on #{id}: {list}.", { id: r.id, list: words(keys(r.asked)) }), { to: "reporter" });
  }
}

export async function askBlock(env, r, p) {
  const can = p && OPEN(r) && await readsLogs(env, r.id, p);
  const ks = keys(r.asked);
  if (!ks.length) return "";
  const asker = ks.length && r.asked_by ? await env.DB.prepare("SELECT name FROM people WHERE id = ?").bind(r.asked_by).first() : null;
  const mine = p && r.person_id === p.id;
  const fresh = r.asked_at && r.asked_at > now() - 86400000;
  return html`<section class="ask${ks.length ? " waiting" : ""}" id="ask" aria-label="${tr("Questions")}">
${ks.length ? html`<p class="askhead"><b>${tr("Waiting for an answer")}</b>${asker ? html`<span>${mine ? tr("{name} asks you", { name: asker.name }) : tr("{name} asks the reporter", { name: asker.name })}</span>` : ""}</p>
<ul class="needs">${ks.map(k => html`<li><b>${tr(NEEDS[k].label)}</b><span>${tr(NEEDS[k].how)}</span></li>`)}</ul>
${r.asked_note ? html`<p class="asknote">${r.asked_note}</p>` : ""}
${mine ? html`<p class="small">${ks.includes("logs") ? tr("Answer in a comment below, and add your logs under Logs. Your answer ends the wait.") : tr("Answer in a comment below. Your answer ends the wait.")}</p>` : ""}
${can ? html`<form method="post" action="${`/board/${r.id}/answered`}"><button class="btn quiet">${tr("Mark as answered")}</button></form>` : ""}` : ""}

</section>`;
}

// The form that asks the reporter for what is missing: in Manage, for
// whoever may ask (maintainers and the developers who may open its logs)
export async function askForm(env, r, p) {
  const can = p && OPEN(r) && await readsLogs(env, r.id, p);
  const fresh = r.asked_at && r.asked_at > now() - 86400000;
  if (!can || (fresh && !unlimited(p))) return "";
  return html`<details class="askform how"><summary>${tr("Ask the reporter")}</summary>
<form method="post" action="${`/board/${r.id}/ask`}"><fieldset><legend class="small">${tr("What is missing?")}</legend><div class="needpick">${Object.entries(NEEDS).map(([k, n]) => html`<label><input type="checkbox" name="need" value="${k}"> ${tr(n.label)}</label>`)}</div></fieldset>
<label for="asknote" class="small">${tr("Anything else (optional)")}</label><textarea id="asknote" name="note" maxlength="${NOTE_MAX}" rows="2"></textarea>
<button class="btn pri">${tr("Ask")}</button><p class="small">${unlimited(p) ? tr("The reporter and those who voted hear it.") : tr("The reporter and those who voted hear it. One ask a day.")}</p></form></details>`;
}

