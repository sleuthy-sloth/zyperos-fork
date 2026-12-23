// Your profile: your name, how you sign in, messages, sign out.
import { connectedTools } from "../oauth/consent.js";
import { packBlock } from "../pack.js";
import { html, redirect, done } from "../http.js";
import { identitiesOf, reservedName } from "../db.js";
import { currentPerson } from "../auth/session.js";
import { page } from "./layout.js";
import { chip, itemNo } from "./parts.js";
import { heardBy } from "../notify.js";
import { zyper } from "./zyper.js";
import { ready } from "../auth/oauth.js";
import { px } from "./pixel.js";
import { tr, tk, lang, locale } from "../i18n.js";
import { DISCORD, GITHUB, GOOGLE, APPLE } from "./brands.js";

const minis = rows => html`<ul class="minis">${rows.map(r => html`<li><a class="mini" href="${`/board/${r.id}`}"><span class="ti">${r.title}</span><span class="minimeta">${itemNo(r.id)} ${chip(r)}</span></a></li>`)}</ul>`;

const NAMES = { discord: "Discord", github: "GitHub", google: "Google", apple: "Apple", email: tk("Email link") };
const LOGO = { discord: DISCORD, github: GITHUB, google: GOOGLE, apple: APPLE, email: px("mail") };

export async function mePage(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=%2Fboard%2Fme");
  const ids = await identitiesOf(env.DB, p.id);
  const have = new Set(ids.map(i => i.provider));
  const role = p.roles.has("maint") ? tr("Maintainer") : p.roles.has("mod") ? tr("Moderator") : p.roles.has("dev") ? tr("Developer") : "";
  const cols = "r.id, r.title, r.status, r.ready_in, r.released_in, r.needs_design, r.asked, r.merged_into";
  const mine = (await env.DB.prepare(`SELECT ${cols} FROM requests r WHERE r.person_id = ? AND r.status NOT IN ('draft') ORDER BY r.id DESC LIMIT 100`).bind(p.id).all()).results;
  const followed = (await env.DB.prepare(`SELECT ${cols} FROM follows f JOIN requests r ON r.id = f.request_id
    WHERE f.person_id = ? AND (r.person_id IS NULL OR r.person_id != ?) AND r.status NOT IN ('draft', 'hidden', 'merged') ORDER BY r.updated_at DESC LIMIT 100`).bind(p.id, p.id).all()).results;
  const way = await heardBy(env.DB, p.id);
  const via = new Intl.ListFormat(locale(lang()), { type: "conjunction" }).format(ids.map(i => i.provider === "email" ? tr(NAMES[i.provider]) : NAMES[i.provider]));
  const empty = (msg, link) => html`<div class="empty">${zyper("", "small")}<span>${msg} ${link || ""}</span></div>`;
  return page({ title: tr("You"), person: p, crumb: tr("You"), body: html`<div class="profile"><i class="av big" aria-hidden="true">${[...p.name][0].toUpperCase()}</i>
<div><h1>${p.name}</h1><p class="small">${role ? html`<span class="chip role">${role}</span> ` : ""}${tr("Signs in with {via}", { via })}</p>
${p.seasoned_at === null || p.seasoned_at > Date.now() ? html`<p class="small">${p.seasoned_at && p.seasoned_at < 9e15 ? tr("Your votes and bones count from {date}.", { date: new Date(p.seasoned_at).toLocaleDateString(locale(lang()), { day: "numeric", month: "short", timeZone: "UTC" }) }) : tr("Your votes and bones count once your account is a little older.")} ${tr("New accounts wait, so nobody can make many to win votes.")}</p>` : ""}</div></div>
${await packBlock(env, p.id, { own: true })}
<div class="megrid"><div>
${mine.some(r => r.asked) ? html`<section class="mesec waitme"><h2>${tr("Waiting for your answer")} <span class="cnt">${mine.filter(r => r.asked).length}</span></h2>${minis(mine.filter(r => r.asked))}</section>` : ""}
<section class="mesec"><h2>${tr("Your requests")} <span class="cnt">${mine.length}</span></h2>${mine.length ? minis(mine) : empty(tr("You have not posted yet."), html`<a href="/board/new">${tr("Post a bug or an idea")}</a>.`)}</section>
<section class="mesec"><h2>${tr("You follow")} <span class="cnt">${followed.length}</span></h2>${followed.length ? minis(followed) : empty(tr("Vote for or follow a request to hear when it moves."))}</section>
</div><aside class="meside">
<div class="box"><h3>${tr("Your name")}</h3><form method="post" action="/board/me/name" class="row2"><label class="sr" for="name">${tr("Your name")}</label><input id="name" name="name" value="${p.name}" maxlength="32" required><button class="btn">${tr("Save")}</button></form></div>
<div class="box"><h3>${tr("Messages")}</h3><form method="post" action="/board/me/notify"><input type="hidden" name="on" value="${p.notify ? "0" : "1"}">
<p class="small">${p.notify ? (way ? tr("When something you follow moves, you hear it as {way}, and in Updates.", { way: tr(way) }) : tr("When something you follow moves, you see it in Updates.")) : tr("Messages are off. Updates on the board still lists every change.")}</p>
<button class="btn" type="submit">${p.notify ? tr("Turn messages off") : tr("Turn messages on")}</button></form></div>
<div class="box"><h3>${tr("Shout-outs")}</h3><form method="post" action="/board/me/shoutouts"><input type="hidden" name="on" value="${p.shoutouts ? "0" : "1"}">
<p class="small">${p.shoutouts ? tr("When you reach something big (an idea shipped, a high rank, a secret toy), Zyper cheers in our Discord's #general and mentions you.") : tr("Zyper does not name you on Discord.")}</p>
<button class="btn" type="submit">${p.shoutouts ? tr("Turn shout-outs off") : tr("Turn shout-outs on")}</button></form></div>
${await connectedTools(env, p.id)}
<div class="box"><h3>${tr("How you sign in")}</h3><ul class="ways">${ids.map(i => html`<li class="way"><span class="${`wayic ${i.provider}`}">${LOGO[i.provider]}</span><span class="wayname"><b>${i.provider === "email" ? tr(NAMES[i.provider]) : NAMES[i.provider]}</b>${i.login ? html`<small>${i.login}</small>` : ""}</span><span class="linked">${px("check")}${tr("Linked")}</span></li>`)}</ul>
${(w => w.length ? html`<h4>${tr("Add another way")}</h4><div class="addways">${w.map(x => html`<a class="${`sso small ${x}`}" href="${`/board/signin/${x}?link=1&return=%2Fboard%2Fme`}">${LOGO[x]}<span>${x === "email" ? tr(NAMES[x]) : NAMES[x]}</span></a>`)}</div>
<p class="small">${tr("Each way signs you in to this same account.")}</p>` : "")(ready(env).filter(x => !have.has(x)))}</div>
<div class="box"><form method="post" action="/board/signout"><button class="btn" type="submit">${tr("Sign out")}</button></form>
<p class="small"><a href="/board/privacy">${tr("What the board keeps")}</a></p>
<p class="danger"><a href="/board/me/delete">${tr("Delete my account")}</a></p></div>
</aside></div>` });
}

export async function setNotify(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const f = await req.formData();
  await env.DB.prepare("UPDATE people SET notify = ? WHERE id = ?").bind(f.get("on") === "1" ? 1 : 0, p.id).run();
  return done("/board/me", f.get("on") === "1" ? "messages-on" : "messages-off");
}

export async function saveName(req, env) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin");
  const name = [...String((await req.formData()).get("name") || "").replace(/\s+/g, " ").trim()].slice(0, 32).join("");
  if (reservedName(name)) return done("/board/me", "not-name");
  if (name) await env.DB.prepare("UPDATE people SET name = ? WHERE id = ?").bind(name, p.id).run();
  return done("/board/me", "name");
}
