// Comments: one thread per request. Developers' comments carry a tag. A bare
// "+1" becomes the offer to vote, which counts and follows.
import { html, redirect, done } from "./http.js";
import { timeTag } from "./when.js";
import { translateComment, langName } from "./translate.js";
import { px } from "./pages/pixel.js";
import { now, requestById, countSince, freesAt, dbRefused } from "./db.js";
import { waitWords, unlimited } from "./limits.js";
import { currentPerson } from "./auth/session.js";
import { canSee } from "./requests.js";
import { touch } from "./claims.js";
import { answered } from "./asks.js";
import { notify } from "./notify.js";
import { page, notFound } from "./pages/layout.js";
import { checkPicture, checkVideo, storeCommentPictures, videoTag, fileKind, checkLogs, keepLogs, LOG_ACCEPT } from "./media.js";
import { unsaved } from "./pages/parts.js";
import { COUNTS_NOW } from "./trust.js";
import { tr, en } from "./i18n.js";

const PICS = 3;

export const COMMENT_MAX = 2000;
const PLUS_ONE = /^\s*(\+\s*1|me\s*too|same(\s+here)?|this)\s*[!.]*\s*$/i;
const CLOSED = ["closed", "merged", "hidden"];

export async function postComment(req, env, id, ctx = { waitUntil() {} }) {
  const p = await currentPerson(req, env);
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${id}`));
  const r = await requestById(env.DB, id, p.id);
  if (!canSee(r, p)) return redirect("/board");
  const f = await req.formData();
  // How far it came, for the page that says so when the database refuses (src/soft.js)
  const said = { text: wordsOf(f), files: 0, saved: false };
  try { return await keepComment(env, ctx, p, r, f, said); } catch (e) {
    if (!dbRefused(e)) throw e;
    throw Object.assign(new Error(e.message, { cause: e }), { comment: said });
  }
}
export const wordsOf = f => String(f.get("body") || "").trim().slice(0, COMMENT_MAX);

// Everything is checked before the comment is kept, so one is whole or not
// there: a refusal keeps nothing and gives the words back
async function keepComment(env, ctx, p, r, f, said) {
  const id = r.id, body = said.text;
  const no = (status, msg) => page({ title: tr("Comment"), status, body: html`<h1>${msg}</h1>${unsaved(body)}<p><a href="${`/board/${id}`}">${tr("Back to the request")}</a></p>` });
  if (CLOSED.includes(r.status)) return no(400, tr("This request takes no more comments."));
  if (p.blocked) return no(403, tr("You cannot comment here."));
  const files = f.getAll("pics").filter(x => typeof x !== "string" && x.size);
  if (!body) return files.length ? no(400, tr("Write a few words too: a comment needs text.")) : redirect(`/board/${id}`);
  const kinds = await Promise.all(files.map(fileKind)), logs = files.filter((x, i) => kinds[i] === "log");
  // "Same here" with a log is more than a vote
  if (PLUS_ONE.test(body) && !logs.length) {
    return page({ title: tr("Vote instead"), body: html`<h1>${tr("Vote instead: it counts, and you follow it")}</h1>
<p class="sub">${tr("A vote moves \"{title}\" up the board, and you hear when it is ready to test.", { title: r.title })}</p>
<form method="post" action="${`/board/${id}/vote`}"><input type="hidden" name="same" value="1"><button class="btn pri" type="submit">${tr("Vote")}</button></form>` });
  }
  if (!unlimited(p) && await countSince(env.DB, "comments", p.id, now() - 86400000) >= 30) return no(429, tr("You wrote 30 comments in the last 24 hours. Try again {when}.", { when: waitWords(await freesAt(env.DB, "comments", p.id, 30, 86400000) - now()) }));
  // Up to 3 pictures and 1 video, and logs, with the checks of the Logs block
  const pics = [];
  let shots = 0, videos = 0;
  for (const [i, file] of files.entries()) {
    if (kinds[i] === "log") continue;
    if (!kinds[i]) return no(400, tr("Files here can be pictures (JPEG, PNG, WebP), a video (MP4, MOV) or logs (.zip, .tar.gz, .txt, .log, .dtb, .dtbo)."));
    const video = kinds[i] === "video";
    if (video && ++videos > 1) return no(400, tr("A comment can have 1 video."));
    if (!video && ++shots > PICS) continue;
    const ok = video ? await checkVideo(file) : await checkPicture(file);
    if (ok.error) return no(400, ok.error);
    pics.push(ok);
  }
  const ready = logs.length ? await checkLogs(env, p, id, logs, { count: pics.length, size: pics.reduce((n, x) => n + x.bytes.length, 0) }) : null;
  if (ready && ready.stop) return no(...ready.stop);
  const isDev = p.roles.has("dev") || p.roles.has("maint") ? 1 : 0;
  const cid = (await env.DB.prepare("INSERT INTO comments (request_id, person_id, body, is_dev, created_at) VALUES (?, ?, ?, ?, ?) RETURNING id").bind(id, p.id, body, isDev, now()).first()).id;
  said.saved = true; said.files = pics.length + logs.length;
  ctx.waitUntil(translateComment(env, cid).catch(() => {}));
  if (isDev) await touch(env.DB, id, p.id);
  // The comment is kept, so it answers, even when its files did not save
  const asker = await answered(env, ctx, r, p);
  const kept = ready ? await keepLogs(env, ctx, p, r, ready, cid) : { kept: 0, stop: null }, logsKept = !kept.stop;
  await tell(env, ctx, r, p, { isDev, asker, logs: kept.kept });
  if (pics.length && !(await storeCommentPictures(env, p, id, cid, pics))) return done(`/board/${id}#c-last`, "commented-no-pics");
  return done(`/board/${id}#c-last`, logsKept ? "commented" : "commented-no-logs");
}

// Who hears of a comment: the one who posted the item and the developers on it,
// and everyone who follows it when a developer wrote it. One person's comments
// in an hour are one line. Left out: the asker, told it is answered, and the
// developers when logs came with it, told of those.
async function tell(env, ctx, r, p, { isDev, asker, logs }) {
  const id = r.id, said = n => n === 1 ? en("{name} commented on #{id}.", { name: p.name, id }) : en("{name} wrote {n} comments on #{id}.", { name: p.name, n, id });
  const to = ["reporter", ...(isDev ? ["followers"] : []), ...(logs ? [] : ["claimers"])];
  await notify(env, ctx, id, said(1), { to, actor: p.id, skip: asker ? [asker] : [], join: { key: `comment:${p.id}`, text: said } });
}

// Helpful: one vote a person, never on your own comment; only votes of
// people who count (src/trust.js) are shown
export async function toggleHelpful(req, env, cid) {
  const p = await currentPerson(req, env);
  const c = await env.DB.prepare("SELECT c.id, c.request_id, c.person_id FROM comments c WHERE c.id = ? AND c.hidden = 0").bind(cid).first();
  if (!c) return notFound();
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(`/board/${c.request_id}`));
  const r = await requestById(env.DB, c.request_id, p.id);
  if (!canSee(r, p) || p.blocked || c.person_id === p.id) return redirect(`/board/${c.request_id}`);
  const had = await env.DB.prepare("DELETE FROM comment_votes WHERE comment_id = ? AND person_id = ?").bind(cid, p.id).run();
  if (!had.meta.changes) await env.DB.prepare("INSERT OR IGNORE INTO comment_votes (comment_id, person_id) VALUES (?, ?)").bind(cid, p.id).run();
  return redirect(`/board/${c.request_id}#c${cid}`);
}

// One comment in the item's Activity (src/history.js gives c, with its
// pictures in c.pics and how many logs came with it in c.logs, which are under
// Logs for those who may open them). o.top: the most helpful one; o.last: the newest
export function commentCard(c, r, p, o = {}) {
  return html`<li class="${o.top ? "cm top" : "cm"}" id="${o.last ? "c-last" : "c" + c.id}"><i aria-hidden="true">${[...(c.name || "?")][0].toUpperCase()}</i><div><div class="who"><b>${c.name}</b>${c.is_dev ? html`<span class="tag">${tr("Developer")}</span>` : ""}<small>${timeTag(c.created_at)}</small>${o.top ? html`<span class="tag helpful">${tr("Most helpful")}</span>` : ""}${p && p.id !== c.person_id ? html`<form method="post" action="${`/board/comment/${c.id}/helpful`}" class="hpf"><button class="hp" aria-pressed="${c.mine ? "true" : "false"}" aria-label="${tr("Helpful, {n}", { n: c.helpful })}">${px("up")} ${tr("Helpful")} · ${c.helpful}</button></form>` : c.helpful ? html`<span class="hp own" title="${p ? tr("Your comment") : tr("Sign in to vote")}">${px("up")} ${tr("Helpful")} · ${c.helpful}</span>` : ""}${p && p.roles.has("mod") ? html`<form method="post" action="${`/board/comment/${c.id}/hide`}" class="rm"><button class="x" aria-label="${tr("Hide this comment")}" title="${tr("Hide this comment")}">${tr("Hide")}</button></form>` : ""}</div><p>${c.body}</p>${c.orig_body ? html`<details class="orig"><summary>${tr("Translated from {language}", { language: langName(c.lang) })}</summary><p>${c.orig_body}</p></details>` : ""}
${c.pics.length ? html`<div class="cpics">${c.pics.map(m => m.type.startsWith("video/") ? videoTag(m.key, tr("A video from {name}", { name: c.name })) : html`<a href="${"/board/media/" + m.key}" data-view><img src="${"/board/media/" + m.key}" alt="${tr("A picture from {name}", { name: c.name })}" loading="lazy"></a>`)}</div>` : ""}${c.logs ? html`<p class="small clogs"><a href="#logs">${tr("{n} log files added. Only the developers working on it and maintainers can open them.", { n: c.logs })}</a></p>` : ""}
</div></li>`;
}
// The comment form under Activity, or a sign-in link
export function commentForm(r, p) {
  const open = !CLOSED.includes(r.status);
  return html`${!open ? "" : p ? html`<form method="post" action="${`/board/${r.id}/comment`}" class="composer" enctype="multipart/form-data"><label for="cmt">${tr("Add a comment")}</label><textarea id="cmt" name="body" maxlength="${COMMENT_MAX}" placeholder="${tr("What do you think?")}"></textarea>
<div class="thumbs" data-thumbs hidden></div><div class="ctools"><input id="cpics" class="sr" type="file" name="pics" accept="${`image/jpeg,image/png,image/webp,video/mp4,video/quicktime,video/webm,${LOG_ACCEPT}`}" multiple><label class="addf" for="cpics">${px("pic")}${tr("Add files")}</label><span class="pcount" data-pcount>${tr("Up to 3 pictures, 1 video, and logs")}</span><button type="button" class="btn quiet small" data-vcancel hidden>${tr("Cancel")}</button><button class="btn pri" type="submit">${tr("Comment")}</button></div>
<p class="cnote bad" data-fnote role="status" hidden></p><p class="cnote">${tr("Logs are private: only you, the developers working on it and maintainers can open them.")}</p></form>`
  : html`<a class="btn full" href="${"/board/signin?return=" + encodeURIComponent(`/board/${r.id}`)}">${tr("Sign in to comment")}</a>`}`;
}
// The most helpful comment: 3 or more votes, the most of all
export const topComment = cs => cs.reduce((best, c) => c.helpful >= 3 && (!best || c.helpful > best.helpful) ? c : best, null);
