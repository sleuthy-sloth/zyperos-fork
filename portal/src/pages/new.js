// Post a bug or an idea: the kind first, then its form.
import { findSimilar } from "../meaning.js";
import { translateRequest } from "../translate.js";
import { setStatus, addEvent } from "../db.js";
import { html, redirect } from "../http.js";
import { tr, tk, en } from "../i18n.js";
import { currentPerson } from "../auth/session.js";
import { postRequest, versions, handhelds, TITLE_MAX, BODY_MAX, BOARD_HANDHELDS, BOARD_GROUPS, INSTALLS, TEST_VERSION, cleanRestart } from "../requests.js";
import { HANDHELD_IDS } from "../gen/devices.js";
import { TICKET } from "../tickets.js";
import { BOARD_IDS, BOARD_BY_CLONE, BOARD_BY_PANEL } from "../gen/boards.js";

// What a handheld's "Report a bug" QR code carries: which it is (hh), its
// version (v), its board as the Installer wrote it on the card (b: the board's
// id; c: a clone's; p: a panel's, which several boards share) and its Last
// Restart code (rs). Each is checked; anything else is left out.
const HH_KEYS = ["from", "hh", "v", "b", "c", "p", "rs", "t"];
// /board/r?h=r36s&v=1.1.2-rc.3&b=v21&r=K1W: the form's link with one-letter keys
const SHORT = { h: "hh", v: "v", b: "b", c: "c", p: "p", r: "rs", t: "t" };
export function shortReport(url) {
  // k=i: Suggest an Idea (the handheld and its version only; no logs, no restart code)
  const idea = url.searchParams.get("k") === "i";
  const out = new URLSearchParams({ kind: idea ? "idea" : "bug", from: "hh" });
  for (const [k, to] of Object.entries(SHORT)) {
    if (idea && !["h", "v", "b", "c", "p"].includes(k)) continue;
    const v = url.searchParams.get(k); if (v && /^[\w.-]{1,32}$/.test(v)) out.set(to, v);
  }
  return new Response(null, { status: 302, headers: { location: "/board/new?" + out.toString() } });
}
function fromHandheld(url) {
  const q = url.searchParams;
  if (q.get("from") !== "hh") return null;
  const hh = HANDHELD_IDS[q.get("hh")] || "";
  const v = String(q.get("v") || "");
  const panel = String(q.get("p") || "");
  const exact = BOARD_IDS[q.get("b")] || BOARD_BY_CLONE[q.get("c")] || (BOARD_BY_PANEL[panel] && BOARD_BY_PANEL[panel].length === 1 ? BOARD_BY_PANEL[panel][0] : "");
  const fits = !exact && BOARD_BY_PANEL[panel] ? { label: tr("Boards with panel {panel}", { panel }), names: BOARD_BY_PANEL[panel] } : null;
  // The link itself, its checked keys only, to come back to after signing in
  const keep = new URLSearchParams(); for (const k of HH_KEYS) if (q.get(k)) keep.set(k, String(q.get(k)).slice(0, 40));
  return { handheld: hh, found_on: TEST_VERSION.test(v) ? v : "", board: BOARD_HANDHELDS.includes(hh) ? exact : "", fits: BOARD_HANDHELDS.includes(hh) ? fits : null,
    restart: cleanRestart(q.get("rs")) || "", t: TICKET.test(String(q.get("t") || "")) ? String(q.get("t")) : "", hhq: keep.toString() };
}
import { page } from "./layout.js";
import { STATUS, hhName } from "./parts.js";
import { px } from "./pixel.js";
import { zyper } from "./zyper.js";

const COPY = {
  bug: { title: tk("What does not work?"), body: tk("What happened? What did you do just before? What did you expect?") },
  idea: { title: tk("What do you want ZyperOS to do?"), body: tk("Say more: when would you use it?") },
};
// An option keeps its English value when its label is in another language
const val = (v, label) => label !== v ? html` value="${v}"` : "";
// How an install is stored (English, requests.js INSTALLS), and its words where shown
const INSTALL_WORDS = { "Installer: Erase and install": tk("Installer: Erase and install"), "Installer: Update card": tk("Installer: Update card"),
  "Installer: Update over Flash Drive": tk("Installer: Update over Flash Drive"), "System Update on the handheld": tk("System Update on the handheld") };

// One item the post may be: a card with how close it is, its status, votes
// and handheld, and This is mine too (the form) with what joining adds
const meter = m => html`<span class="meter" title="${tr("How close it is to your post")}"><i aria-hidden="true">${[1, 2, 3, 4, 5].map(n => html`<b class="${Math.round(m / 20) >= n ? "on" : ""}"></b>`)}</i>${tr("{percent}% like yours", { percent: m })}</span>`;
export const simCard = (x, form, logs) => html`<li><div class="hd"><a class="t" href="${`/board/${x.id}`}" target="_blank" rel="noopener" title="${tr("Opens in a new tab")}">${x.title}</a>${x.match ? meter(x.match) : ""}</div>
<p class="m2"><span class="${`chip ${x.status}`}">${STATUS[x.status]}</span><span>#${x.id}</span><span>${tr("{n} votes", { n: x.votes })}</span>${x.handheld ? html`<span>${hhName(x.handheld)}</span>` : ""}</p>
${form}<p class="what">${logs ? tr("Adds your vote, your details and your logs") : tr("Adds your vote and your details")}</p></li>`;

export async function newPage(req, env, url, draft = {}, error = "") {
  const kind = draft.kind || url.searchParams.get("kind");
  const hhd = (kind === "bug" || kind === "idea") && !draft.kind ? fromHandheld(url) : null;
  if (hhd) draft = { ...hhd, ...Object.fromEntries(Object.entries(draft).filter(([, v]) => v)) };
  const p = await currentPerson(req, env);
  if (kind !== "bug" && kind !== "idea") {
    return page({ title: tr("Post a bug or idea"), person: p || null, body: html`<h1>${tr("Post a bug or idea")}</h1>
<p class="sub">${tr("What is it?")}</p>
<div class="tiles"><a class="tile" href="/board/new?kind=bug">${px("bug", "big")}<b>${tr("A bug")}</b><span>${tr("Something does not work as it should.")}</span></a>
<a class="tile" href="/board/new?kind=idea">${px("idea", "big")}<b>${tr("An idea")}</b><span>${tr("Something you want ZyperOS to do.")}</span></a></div>` });
  }
  const vs = await versions(env);
  const c = COPY[kind];
  const other = kind === "bug" ? "idea" : "bug";
  const sel = (id, name, prompt, opts, value, required) => html`<select id="${id}" name="${name}"${required ? " required" : ""}>
<option value=""${value ? "" : " selected"} disabled>${prompt}</option>${opts.map(o => html`<option${val(o, o === "I don't know" ? tr("I don't know") : o)}${o === value ? " selected" : ""}>${o === "I don't know" ? tr("I don't know") : o}</option>`)}</select>`;
  return page({ title: kind === "bug" ? tr("Post a bug") : tr("Post an idea"), person: p || null, status: error ? 400 : 200, crumb: kind === "bug" ? tr("New bug") : tr("New idea"), body: html`<div class="formhead">${px(kind, "mid")}<div><h1>${kind === "bug" ? tr("Post a bug") : tr("Post an idea")}</h1>
<p class="small">${kind === "bug" ? tr("Not a bug?") : tr("Not an idea?")} <a href="${`/board/new?kind=${other}`}">${kind === "bug" ? tr("Post an idea") : tr("Post a bug")}</a></p>
<p class="small">${tr("Write in any language: the Board shows it in English for everyone, with your words below.")}</p></div></div>
<div class="formgrid">
<form method="post" action="/board/new" class="form" data-draft>
<input type="hidden" name="kind" value="${kind}">
${draft.restart ? html`<input type="hidden" name="restart" value="${draft.restart}">` : ""}${draft.t ? html`<input type="hidden" name="t" value="${draft.t}">` : ""}${draft.hhq ? html`<input type="hidden" name="hhq" value="${draft.hhq}">` : ""}
${draft.hhq ? html`<div class="fromhh">${zyper("hop", "small")}<p><b>${tr("Filled in from your handheld.")}</b> <span>${[draft.handheld ? hhName(draft.handheld) : "", draft.board, draft.found_on === "I don't know" ? tr("I don't know") : draft.found_on, draft.restart ? tr("Last Restart {code}", { code: draft.restart }) : ""].filter(Boolean).join(" · ")}</span><br><span class="small">${draft.t ? tr("Your logs come with it.") + " " : kind === "bug" ? html`${tr("If the handheld saved its logs on its card, add {file} once you have sent this.", { file: html`<code>zyperos-logs.tar.gz</code>` })} ` : ""}${tr("Check it, then say what happened.")}</span></p></div>` : ""}
<div class="field"><label for="title"><span>${tr(c.title)}</span><span class="count" data-count aria-hidden="true">${(draft.title || "").length}/${TITLE_MAX}</span></label>
<input id="title" name="title" maxlength="${TITLE_MAX}" required value="${draft.title || ""}" autocomplete="off" placeholder="${kind === "bug" ? tr("The screen stays black after sleep") : tr("Hide games I finished")}">
<div class="similar" data-similar aria-live="polite"></div></div>
<div class="field"><label for="body"><span>${kind === "bug" ? tr("What happened") : tr("Say more")}</span><span class="opt">${tr("optional")}</span></label>
<textarea id="body" name="body" maxlength="${BODY_MAX}" placeholder="${tr(c.body)}">${draft.body || ""}</textarea></div>
<div class="pair"><div class="field cell-hh"><label for="handheld"><span>${tr("Handheld")}</span>${kind === "bug" ? "" : html`<span class="opt">${tr("optional")}</span>`}</label>
<select id="handheld" name="handheld"${kind === "bug" ? " required" : ""}>
<option value=""${draft.handheld ? "" : " selected"} disabled>${tr("Pick your handheld")}</option>${handhelds().map(h => html`<option${val(h, hhName(h))}${BOARD_HANDHELDS.includes(h) ? " data-boards" : ""}${h === "Another handheld" ? " data-other" : ""}${h === draft.handheld ? " selected" : ""}>${hhName(h)}</option>`)}</select></div>
${kind === "bug" ? html`<div class="field cell-ver"><label for="found_on"><span>${tr("ZyperOS version")}</span></label>
${sel("found_on", "found_on", tr("Pick the version"), [...(draft.found_on && !vs.includes(draft.found_on) && draft.found_on !== "I don't know" ? [draft.found_on] : []), ...vs, "I don't know"], draft.found_on, true)}<p class="hint">${tr("MENU > About ZyperOS shows it.")}</p></div>` : ""}
<div class="field cell-other"><label for="handheld_other"><span>${tr("Which handheld?")}</span></label><input id="handheld_other" name="handheld_other" maxlength="40" value="${draft.handheld_other || ""}" placeholder="Anbernic RG35XX SP" autocomplete="off"></div>
${kind === "bug" ? html`<div class="field cell-board"><label for="board"><span>${tr("Board")}</span><span class="opt">${tr("optional")}</span></label>
<select id="board" name="board"><option value=""${draft.board ? "" : " selected"}>${tr("Not sure")}</option>${draft.fits ? html`<optgroup label="${draft.fits.label}">${draft.fits.names.map(n => html`<option>${n}</option>`)}</optgroup>` : ""}${BOARD_GROUPS.map(g => html`<optgroup label="${g.label}">${g.names.map(n => html`<option${n === draft.board ? " selected" : ""}>${n}</option>`)}</optgroup>`)}</select>
<p class="hint">${tr("Printed on the board under the back cover, as ZyperOS Installer's Board step lists it. Not sure? Add a picture of it after you send.")}</p></div>
<div class="field cell-inst"><label for="installed"><span>${tr("How you installed it")}</span><span class="opt">${tr("optional")}</span></label>
<select id="installed" name="installed"><option value=""${draft.installed ? "" : " selected"}>${tr("Not sure")}</option>${INSTALLS.map(o => html`<option${val(o, tr(INSTALL_WORDS[o] || o))}${o === draft.installed ? " selected" : ""}>${tr(INSTALL_WORDS[o] || o)}</option>`)}</select></div>` : ""}
</div><!-- /pair -->
${error ? html`<p class="err" role="alert">${error}</p>` : ""}
<div class="formfoot"><div><p class="filesnote">${kind === "bug" ? tr("You add pictures, videos and logs on the next page, after you send.") : tr("You add pictures, videos and files on the next page, after you send.")}</p><p class="small">${p ? tr("Posting as {name}", { name: html`<b>${p.name}</b>` }) : tr("You sign in when you send. No password.")}</p></div><button class="btn pri" type="submit">${tr("Send")}</button></div>
</form>
<aside class="box helps">${zyper("", "small")}<h3>${tr("What helps")}</h3><ul class="checks">${(kind === "bug"
  ? [tk("One problem per post"), tk("The steps, one by one"), tk("What you expected instead"), tk("Your handheld and version"), tk("Your logs and pictures, after you send: the page says how")]
  : [tk("One idea per post"), tk("When you would use it"), tk("Which handheld, if only one"), tk("Pictures, videos and files, after you send")]).map(t => html`<li>${px("check")}<span>${tr(t)}</span></li>`)}</ul>
${kind === "bug" ? html`<h3>${tr("If it is about")}</h3><dl class="topics">${[[tk("A game or port"), tk("Its system, and its file name with the type: .gba, .zip.")],
  [tk("A restart or freeze"), tk("The Last Restart code: MENU > About ZyperOS.")], [tk("The card or the Installer"), tk("The card's brand and size.")],
  [tk("Wi-Fi"), tk("Built in, or a USB adapter: its name.")]].map(([t, d]) => html`<dt>${tr(t)}</dt><dd>${tr(d)}</dd>`)}</dl>` : ""}</aside>
</div>` });
}

export async function sendNew(req, env, url, ctx = { waitUntil() {} }) {
  const f = await req.formData();
  const p = await currentPerson(req, env);
  const kind = f.get("kind") === "bug" ? "bug" : "idea";
  // Back to the same form after signing in, with the handheld's link if it came from one
  const hhq = kind === "bug" ? new URLSearchParams(String(f.get("hhq") || "")) : null;
  const back = hhq && hhq.get("from") === "hh" ? `&${new URLSearchParams([...hhq].filter(([k]) => HH_KEYS.includes(k))).toString()}` : "";
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/new?kind=${kind}${back}`));
  const out = await postRequest(env, p, f);
  // In English for everyone, after the answer (src/translate.js)
  if (out.id) ctx.waitUntil(translateRequest(env, out.id).catch(() => {}));
  // "This is mine too": the post joins an open item at once (its details and
  // logs show there under Also reported), with a vote and a follow
  const join = Number(f.get("join")) || 0;
  if (out.id && join && join !== out.id) {
    const t = await env.DB.prepare("SELECT id, kind FROM requests WHERE id = ? AND status IN ('new', 'accepted', 'progress', 'ready')").bind(join).first();
    // Only an item the Board offered for this post: same kind, similar
    const offered = t && t.kind === kind && (await findSimilar(env, `${String(f.get("title") || "")} ${String(f.get("body") || "")}`, String(f.get("handheld") || ""))).some(x => x.id === t.id);
    if (offered) {
      // It waits in New, marked to join, until a maintainer or moderator merges it
      await env.DB.prepare("UPDATE requests SET merged_into = ? WHERE id = ?").bind(t.id, out.id).run();
      await addEvent(env.DB, out.id, en("Wants to join #{id}", { id: t.id }));
      await env.DB.batch([
        env.DB.prepare("INSERT OR IGNORE INTO votes (request_id, person_id) VALUES (?, ?)").bind(t.id, p.id),
        env.DB.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(t.id, p.id),
      ]);
      return redirect(`/board/${t.id}?joined=${out.id}`);
    }
  }
  if (out.id) return redirect(`/board/${out.id}?sent=1`);
  if (out.similar) {
    const d = out.draft;
    return page({ title: tr("Is it one of these?"), body: html`<h1>${tr("Is it one of these?")}</h1>
<p class="sub">${tr("Your vote on one of these counts more than a second post, and you follow it to the release.")}</p>
<p class="yours">${tr("Your post: {title}", { title: html`<b>${d.title}</b>` })}</p>
<ul class="simc">${out.similar.map(x => simCard(x, html`<form method="post" action="/board/new">${Object.entries(d).map(([k, v]) => html`<input type="hidden" name="${k}" value="${v}">`)}<input type="hidden" name="confirm" value="new"><input type="hidden" name="join" value="${x.id}"><button class="btn pri full" type="submit">${tr("This is mine too")}</button></form>`, !!d.t))}</ul>
<div class="orline">${tr("or")}</div>
<form method="post" action="/board/new">${Object.entries(d).map(([k, v]) => html`<input type="hidden" name="${k}" value="${v}">`)}
<input type="hidden" name="confirm" value="new"><button class="btn full" type="submit">${tr("No, mine is new")}</button></form>
<p><a class="back" href="${`/board/new?kind=${d.kind}`}">‹ ${tr("Back to edit")}</a></p>` });
  }
  if (out.status === 400) return newPage(req, env, url, { kind, ...Object.fromEntries(["title", "body", "handheld", "handheld_other", "board", "found_on", "installed", "restart", "hhq", "t"].map(k => [k, String(f.get(k) || "")])) }, out.error);
  return page({ title: tr("Not now"), status: out.status, body: html`<h1>${tr("Not now")}</h1><p class="sub">${out.error}</p><p><a href="/board">${tr("Back to the board")}</a></p>` });
}
