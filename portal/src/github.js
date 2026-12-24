// GitHub's webhook: PRs link to requests ("Fixes zyperos.com/board/12" or
// "Part of ..."), a merge moves them, and a release that has the merge marks
// them Ready to test (an rc) or Released (a final). Nobody types a status.
import { onPrMerged, onShipped, endSeason } from "./bones.js";
import { createRun } from "./runs.js";
import { json } from "./http.js";
import { now, addEvent, putSetting, getSetting } from "./db.js";
import { touch } from "./claims.js";
import { notify } from "./notify.js";
import { en } from "./i18n.js";
import { RELEASE_IMAGES } from "./gen/devices.js";

const LINK = /^\s*(fixes|part of)\s+(?:https?:\/\/)?zyperos\.com\/board\/(\d+)\b/gim;
export function parseLinks(body) {
  const out = [];
  for (const m of String(body || "").matchAll(LINK)) out.push({ n: Number(m[2]), rel: m[1].toLowerCase() === "fixes" ? "fixes" : "part" });
  return out;
}

// Only v1.2.3 and v1.2.3-rc.4 count; test/, cores-, kit and backup tags do not
const COUNTS = /^v(\d+)\.(\d+)\.(\d+)(?:-rc\.(\d+))?$/;
const key = tag => { const m = tag.match(COUNTS); return [+m[1], +m[2], +m[3], m[4] == null ? Infinity : +m[4]]; };
const cmp = (a, b) => { const x = key(a), y = key(b); for (let i = 0; i < 4; i++) if (x[i] !== y[i]) return x[i] < y[i] ? -1 : 1; return 0; };
const label = tag => tag.slice(1);

async function verify(req, env, body) {
  if (!env.GITHUB_WEBHOOK_SECRET) return false;
  const sig = req.headers.get("X-Hub-Signature-256") || "";
  const k = await crypto.subtle.importKey("raw", new TextEncoder().encode(env.GITHUB_WEBHOOK_SECRET || ""), { name: "HMAC", hash: "SHA-256" }, false, ["sign"]);
  const want = "sha256=" + [...new Uint8Array(await crypto.subtle.sign("HMAC", k, new TextEncoder().encode(body)))].map(b => b.toString(16).padStart(2, "0")).join("");
  if (sig.length !== want.length) return false;
  let d = 0;
  for (let i = 0; i < want.length; i++) d |= want.charCodeAt(i) ^ sig.charCodeAt(i);
  return d === 0;
}

const gh = (env, path, init = {}) => fetch(`https://api.github.com/repos/${env.REPO || "tarikbc/ZyperOS"}${path}`,
  { headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, Accept: "application/vnd.github+json", "User-Agent": "zyper-board" }, ...init });

// A GET for the timer's numbers: its JSON, or null for no answer. A slow
// GitHub must not hold the timer
async function timedGet(env, path) {
  try {
    const r = await gh(env, path, { signal: AbortSignal.timeout(Number(env.GITHUB_TIMEOUT_MS) || 5000) });
    return r.status === 204 ? [] : r.ok ? await r.json() : null;
  } catch { return null; }
}

// The repository's stars and contributors (people, not bots), for the
// README's numbers (src/readme.js); null for what GitHub did not answer
export async function repoCounts(env) {
  if (!env.GITHUB_TOKEN) return { stars: null, contributors: null };
  const get = path => timedGet(env, path);
  const repo = await get("");
  const stars = repo && Number.isInteger(repo.stargazers_count) ? repo.stargazers_count : null;
  let contributors = 0;
  // 100 a page, 1,000 at most
  for (let page = 1; page <= 10; page++) {
    const list = await get(`/contributors?per_page=100&page=${page}`);
    if (!Array.isArray(list)) { contributors = null; break; }
    contributors += list.filter(u => u && u.type === "User").length;
    if (list.length < 100) break;
  }
  return { stars, contributors };
}

// The cards written, for the README's and the site's numbers: the downloads
// of every release's card images, ZyperOS-v<version>-<id>.img.xz for each
// device a release carries (config/devices), a test card's release
// (tools/test-card.sh, tagged test/v<version>) left out, since its few
// testers download each card of a series again. GitHub's own total counts
// every file (each handheld's System Update check, the installers, packs,
// sources and sums), so it says far more. ZyperOS Installer downloads these
// same images, so this counts every card written either way. null when
// GitHub did not answer every page: a part of the count is no count.
export async function cardImageDownloads(env, ids = RELEASE_IMAGES) {
  if (!env.GITHUB_TOKEN || !ids.length) return null;
  const image = new RegExp(`^ZyperOS-v.*-(?:${ids.join("|")})\\.img\\.xz$`);
  let n = 0;
  // 100 a page, 2,000 releases at most
  for (let page = 1; page <= 20; page++) {
    const list = await timedGet(env, `/releases?per_page=100&page=${page}`);
    if (!Array.isArray(list)) return null;
    for (const release of list) {
      if (String(release.tag_name).startsWith("test/")) continue;
      for (const a of release.assets || []) if (image.test(a.name) && Number.isInteger(a.download_count)) n += a.download_count;
    }
    if (list.length < 100) return n;
  }
  return null;
}

async function countedReleases(env) {
  const r = await gh(env, "/releases?per_page=50");
  if (!r.ok) throw new Error("GitHub releases: " + r.status);
  return (await r.json()).filter(x => !x.draft && COUNTS.test(x.tag_name))
    .map(x => ({ tag: x.tag_name, pre: !!x.prerelease, at: Date.parse(x.published_at || 0) || 0 })).sort((a, b) => cmp(a.tag, b.tag));
}

async function contains(env, sha, tag, cache) {
  const k = sha + "@" + tag;
  if (!(k in cache)) {
    const r = await gh(env, `/compare/${sha}...${encodeURIComponent(tag)}`);
    if (!r.ok && r.status !== 404) throw new Error("GitHub compare: " + r.status);
    cache[k] = r.ok && ["ahead", "identical"].includes((await r.json()).status);
  }
  return cache[k];
}

// The merged "Fixes" PRs of a request and when the last one merged, or null
// while any is not merged
async function fixes(db, id) {
  const rows = (await db.prepare("SELECT state, merge_sha, merged_at FROM prs WHERE request_id = ? AND rel = 'fixes'").bind(id).all()).results;
  if (!rows.length || rows.some(x => x.state !== "merged" || !x.merge_sha)) return null;
  return { shas: rows.map(x => x.merge_sha), mergedAt: Math.max(...rows.map(x => x.merged_at || 0)) };
}

// Move a request only from where it is expected to be, in one statement, so
// two deliveries at once cannot both move it (and tell people twice)
async function moveIf(db, id, status, from, eventText, extra = {}) {
  const keys = Object.keys(extra);
  const r = await db.prepare(`UPDATE requests SET status = ?, updated_at = ?${keys.map(k => `, ${k} = ?`).join("")}
    WHERE id = ? AND status IN (${from.map(() => "?").join(",")}) RETURNING id`).bind(status, now(), ...keys.map(k => extra[k]), id, ...from).first();
  if (r) await addEvent(db, id, eventText);
  return !!r;
}

// Move a firmware request on to the first rc and the first final, among
// `rels`, that have all its fixes. Releases made before the last fix merged
// cannot have it, so GitHub is not asked about them.
async function advance(env, ctx, id, rels, cache) {
  const db = env.DB;
  const r = await db.prepare("SELECT id, status, area, ready_in FROM requests WHERE id = ?").bind(id).first();
  if (!r || r.area !== "firmware" || !["accepted", "progress", "ready"].includes(r.status)) return;
  const f = await fixes(db, id);
  if (!f) return;
  let rc = null, fin = null;
  for (const x of rels) {
    if ((x.pre ? rc : fin) || (f.mergedAt && x.at && x.at < f.mergedAt)) continue;
    let all = true;
    for (const s of f.shas) if (!(await contains(env, s, x.tag, cache))) { all = false; break; }
    if (all) { if (x.pre) rc = x.tag; else fin = x.tag; }
  }
  if (fin) {
    if (await moveIf(db, id, "released", ["accepted", "progress", "ready"], en("Released in {v}", { v: label(fin) }), { released_in: label(fin), ready_in: r.ready_in || (rc && cmp(rc, fin) < 0 ? label(rc) : null) })) {
      await notify(env, ctx, id, en("Released in {v}.", { v: label(fin) }), { to: "followers", origin: true });
      await onShipped(env, ctx, id, label(fin));
    }
  } else if (rc) {
    if (await moveIf(db, id, "ready", ["accepted", "progress"], en("Ready to test in {v}", { v: label(rc) }), { ready_in: label(rc) }))
      await notify(env, ctx, id, en("Ready to test in {v}. Install it, then tell us if it works.", { v: label(rc) }), { to: "followers", origin: true });
  }
}

// After a Fixes PR merges or closes, or a request's area changes: a site or
// Discord request is live at once; a firmware one waits for the release that
// has it
export async function settle(env, ctx, id, state = { rels: null, cache: {} }) {
  const db = env.DB;
  if (!(await fixes(db, id))) return;
  const r = await db.prepare("SELECT area FROM requests WHERE id = ?").bind(id).first();
  if (r.area !== "firmware") {
    if (await moveIf(db, id, "released", ["accepted", "progress"], en("Released"))) {
      await notify(env, ctx, id, en("Released: it is live now."), { to: "followers", origin: true });
      await onShipped(env, ctx, id, null);
    }
    return;
  }
  state.rels = state.rels || await countedReleases(env);
  await advance(env, ctx, id, state.rels, state.cache);
}

// The versions a bug's form offers: the newest final, and the newest rc when it is newer
async function keepVersions(db, rels) {
  const fin = rels.filter(x => !x.pre).at(-1), rc = rels.filter(x => x.pre).at(-1);
  const v = [fin, rc && (!fin || cmp(rc.tag, fin.tag) > 0) ? rc : null].filter(Boolean).map(x => label(x.tag));
  if (v.length) await putSetting(db, "versions", v.join(","));
}

async function onPull(env, ctx, p, action) {
  const db = env.DB, n = p.number, state = { rels: null, cache: {} };
  // A merged PR's links are what they were at the merge: a later edit moves nothing
  if (p.merged && action !== "closed") return;
  // Closed without a merge: it no longer links anything, and stops holding its requests back
  if (p.state === "closed" && !p.merged) {
    const had = (await db.prepare("SELECT request_id FROM prs WHERE number = ?").bind(n).all()).results;
    await db.batch([db.prepare("DELETE FROM prs WHERE number = ?").bind(n), db.prepare("DELETE FROM unlinked_prs WHERE number = ?").bind(n)]);
    for (const h of had) await addEvent(db, h.request_id, en("Pull request #{n} was closed", { n }));
    for (const h of had) await settle(env, ctx, h.request_id, state);
    return;
  }
  const links = parseLinks(p.body);
  const pstate = p.merged ? "merged" : p.draft ? "draft" : "open";
  const known = (await db.prepare(`SELECT id FROM requests WHERE id IN (${links.map(() => "?").join(",") || "NULL"}) AND status NOT IN ('hidden', 'draft')`).bind(...links.map(l => l.n)).all()).results.map(x => x.id);
  const said = links.filter(l => known.includes(l.n));
  // The links a maintainer made in the review queue hold whatever the description says
  const kept = (await db.prepare("SELECT request_id AS n, rel FROM prs WHERE number = ? AND manual = 1").bind(n).all()).results;
  const mine = [...said, ...kept.filter(k => !said.some(l => l.n === k.n))];
  const before = (await db.prepare("SELECT request_id FROM prs WHERE number = ?").bind(n).all()).results.map(x => x.request_id);
  const mergedAt = p.merged ? (Date.parse(p.merged_at || "") || now()) : null;
  const sha = p.merged ? p.merge_commit_sha : null;
  // GitHub tells of each push, label and word: a row that says the same already
  // is not written, since a write makes every kept page and the line old
  await db.batch([
    db.prepare(`DELETE FROM prs WHERE number = ? AND manual = 0${said.length ? ` AND request_id NOT IN (${said.map(() => "?").join(",")})` : ""}`).bind(n, ...said.map(l => l.n)),
    ...said.map(l => db.prepare(`INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at) VALUES (?, ?, ?, ?, ?, ?)
      ON CONFLICT(number, request_id) DO UPDATE SET rel = excluded.rel, state = excluded.state, merge_sha = excluded.merge_sha, merged_at = excluded.merged_at
      WHERE rel IS NOT excluded.rel OR state IS NOT excluded.state OR merge_sha IS NOT excluded.merge_sha OR merged_at IS NOT excluded.merged_at`)
      .bind(n, l.n, l.rel, pstate, sha, mergedAt)),
    db.prepare("UPDATE prs SET state = ?, merge_sha = ?, merged_at = ? WHERE number = ? AND manual = 1 AND (state IS NOT ? OR merge_sha IS NOT ? OR merged_at IS NOT ?)").bind(pstate, sha, mergedAt, n, pstate, sha, mergedAt),
  ]);
  // A new link is a line in the item's history
  for (const l of said) if (!before.includes(l.n)) await addEvent(db, l.n, l.rel === "fixes" ? en("Pull request #{n} fixes it", { n }) : en("Pull request #{n} is part of it", { n }));
  await keepUnlinked(env, p, mine.length > 0, pstate, sha, mergedAt);
  // A PR is activity on a claim only when its author is on that claim
  const author = p.user && await db.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(String(p.user.id)).first();
  if (author) for (const l of mine) await touch(db, l.n, author.person_id);
  if (!p.merged) return;
  if (author && mine.some(l => l.rel === "fixes")) await onPrMerged(env, ctx, author.person_id, n);
  for (const l of mine) {
    await addEvent(db, l.n, en("#{n} merged", { n }));
    if (l.rel === "fixes") await settle(env, ctx, l.n, state);
  }
}

// A PR from outside (not the repo's owner, members or collaborators, not a
// bot) with no Board item waits in the review queue; once linked it leaves
const INSIDE = ["OWNER", "MEMBER", "COLLABORATOR"];
const isOutside = (bot, association) => !bot && !INSIDE.includes(association);
async function keepUnlinked(env, p, linked, state, sha, mergedAt) {
  const db = env.DB;
  const outside = p.user && isOutside(p.user.type === "Bot", p.author_association);
  if (linked || !outside) return db.prepare("DELETE FROM unlinked_prs WHERE number = ?").bind(p.number).run();
  await db.prepare(`INSERT INTO unlinked_prs (number, title, url, author_id, author_login, state, merge_sha, merged_at, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)
    ON CONFLICT(number) DO UPDATE SET title = excluded.title, state = excluded.state, merge_sha = excluded.merge_sha, merged_at = excluded.merged_at`)
    .bind(p.number, String(p.title || "").slice(0, 200), String(p.html_url || ""), String(p.user.id), String(p.user.login || "").slice(0, 60), state, sha, mergedAt, now()).run();
}

// The review queue's Link: a maintainer's link from a PR to an item. It
// counts as a link in the description would: the author's claim activity,
// and for a merged PR the event, the author's bones and the item's move
export async function linkPr(env, ctx, u, id, rel) {
  const db = env.DB;
  await db.batch([
    db.prepare(`INSERT INTO prs (number, request_id, rel, state, merge_sha, merged_at, manual) VALUES (?, ?, ?, ?, ?, ?, 1)
      ON CONFLICT(number, request_id) DO UPDATE SET rel = excluded.rel, manual = 1`).bind(u.number, id, rel, u.state, u.merge_sha, u.merged_at),
    db.prepare("DELETE FROM unlinked_prs WHERE number = ?").bind(u.number),
  ]);
  const author = await db.prepare("SELECT person_id FROM identities WHERE provider = 'github' AND provider_id = ?").bind(u.author_id).first();
  if (author) await touch(db, id, author.person_id);
  if (u.state !== "merged") return addEvent(db, id, en("#{n} linked", { n: u.number }));
  if (author && rel === "fixes") await onPrMerged(env, ctx, author.person_id, u.number);
  await addEvent(db, id, en("#{n} merged", { n: u.number }));
  if (rel === "fixes") await settle(env, ctx, id, { rels: null, cache: {} });
}

// GitHub sends "published" and also "prereleased" or "released" for one
// release; only "published" counts. Only the new release is asked about:
// older ones were checked when each fix merged.
async function onRelease(env, ctx, rel) {
  if (!rel || rel.draft || !COUNTS.test(rel.tag_name)) return;
  const all = await countedReleases(env);
  const me = { tag: rel.tag_name, pre: !!rel.prerelease, at: Date.parse(rel.published_at || "") || now() };
  if (!all.some(x => x.tag === me.tag)) all.push(me), all.sort((a, b) => cmp(a.tag, b.tag));
  await keepVersions(env.DB, all);
  const waiting = (await env.DB.prepare(`SELECT DISTINCT r.id FROM requests r JOIN prs p ON p.request_id = r.id
    WHERE r.area = 'firmware' AND r.status IN ('accepted', 'progress', 'ready') AND p.rel = 'fixes'`).all()).results;
  const cache = {};
  for (const w of waiting) await advance(env, ctx, w.id, [me], cache);
  // A final release ends the season (its own bones in it)
  if (!me.pre) await endSeason(env, ctx, label(me.tag));
  // An rc's "Please test" list becomes its test run
  else await createRun(env, label(me.tag), rel.body || "");
}

// What GitHub tells changes the Control Room: null when it does not, "read"
// for what only its read of GitHub shows (a check began or ended, and they
// come by the hundred), and "alarms" for what can light or end an alarm of
// its own: a pull request, a word on one, a release, main, a run to approve
const TALK = ["pull_request", "pull_request_review", "pull_request_review_comment", "release"];
function changes(ev, p) {
  if (TALK.includes(ev) || (ev === "issue_comment" && p.issue && p.issue.pull_request)) return "alarms";
  if (ev === "push") return p.repository && p.ref === `refs/heads/${p.repository.default_branch}` ? "alarms" : null;
  if (ev === "workflow_run") return p.workflow_run && p.workflow_run.conclusion === "action_required" ? "alarms" : "read";
  return ev === "check_suite" || ev === "check_run" ? "read" : null;
}
// When GitHub last told of a change, for the two answers that are kept: its
// own read (below) and the alarms (alarmsForReport in src/control-room.js)
export const CHANGED = "control_room_changed";
const markChanged = (env, alarms, t = now()) => env.DB.prepare(`INSERT INTO settings (key, value) VALUES (?1, json_object('read', ?2, 'alarms', ?3))
  ON CONFLICT(key) DO UPDATE SET value = json_object('read', ?2, 'alarms', MAX(?3, COALESCE(json_extract(value, '$.alarms'), 0)))`).bind(CHANGED, t, alarms ? t : 0).run();

export async function webhook(req, env, ctx) {
  const body = await req.text();
  if (!(await verify(req, env, body))) return json({ error: "bad signature" }, 401);
  const id = req.headers.get("X-GitHub-Delivery") || "";
  const fresh = await env.DB.prepare("INSERT OR IGNORE INTO webhook_deliveries (id, received_at) VALUES (?, ?)").bind(id, now()).run();
  if (!fresh.meta.changes) return json({ ok: true, seen: true });
  try {
    const ev = req.headers.get("X-GitHub-Event"), p = JSON.parse(body || "{}");
    if (ev === "pull_request" && p.pull_request) await onPull(env, ctx, p.pull_request, p.action);
    if (ev === "release" && p.action === "published") await onRelease(env, ctx, p.release);
    const says = changes(ev, p);
    if (says) await markChanged(env, says === "alarms");
  } catch (e) {
    // Not done: free the delivery so GitHub's Redeliver can bring it back.
    // The reason goes to the Worker's log, not into the answer.
    console.error("github webhook", req.headers.get("X-GitHub-Event"), e && e.message || e);
    await env.DB.prepare("DELETE FROM webhook_deliveries WHERE id = ?").bind(id).run();
    return json({ error: "Not done. Redeliver it from GitHub." }, 500);
  }
  return json({ ok: true });
}

// The Control Room's read of GitHub (src/control-room.js): the open pull
// requests with their checks, what each contributor's one waits for, the last
// merges, when each merge of the last days was (the page counts them by its
// reader's days), the releases, and the checks that run now. One read, kept
// for a minute in settings, so a page that reloads each minute for several maintainers asks GitHub once. When GitHub
// does not answer, the kept read stands, marked failed, with its own time;
// with none kept, null.
export const STATE_KEY = "control_room_github", STATE_FORM = 2;
const STATE_MS = 60000;
const CI = { FAILURE: "red", ERROR: "red", SUCCESS: "green", PENDING: "running", EXPECTED: "running" };
const utcDay = t => new Date(t).toISOString().slice(0, 10);
const PR_FIELDS = "number title isDraft mergeable createdAt updatedAt authorAssociation headRefName author { login __typename } commits(last: 1) { nodes { commit { statusCheckRollup { state } } } }";
// What was said on a contributor's pull request (waitsOf). Asked for theirs
// only: for every open one it would add 1.5 seconds to a read that has 5
const SAID_FIELDS = "commits(last: 1) { nodes { commit { committedDate author { user { login } } checkSuites(first: 50) { nodes { createdAt conclusion workflowRun { event } } } } } } "
  + "comments(last: 50) { nodes { createdAt authorAssociation author { login __typename } } } reviews(last: 50) { nodes { submittedAt authorAssociation author { login __typename } } } "
  + "timelineItems(last: 20, itemTypes: [REVIEW_REQUESTED_EVENT, READY_FOR_REVIEW_EVENT]) { nodes { __typename ... on ReviewRequestedEvent { createdAt actor { login } } ... on ReadyForReviewEvent { createdAt actor { login } } } }";

async function graphql(env, query) {
  const r = await fetch("https://api.github.com/graphql", { method: "POST", body: JSON.stringify({ query }), signal: AbortSignal.timeout(Number(env.GITHUB_TIMEOUT_MS) || 5000),
    headers: { Authorization: "Bearer " + env.GITHUB_TOKEN, "User-Agent": "zyper-board", "content-type": "application/json" } });
  if (!r.ok) throw new Error("GitHub GraphQL: " + r.status);
  const out = await r.json();
  if (!out || out.errors || !out.data || !out.data.repository) throw new Error("GitHub GraphQL: no data");
  return out.data;
}
const nodes = x => (x && x.nodes) || [];
const ms = v => Date.parse(v) || 0;
// What a contributor's pull request waits for from us, each with since when,
// and last, the newest of what they did that waits:
// "run", checks that GitHub holds until a maintainer approves them, and
// "review" or "answer", when the last word is the contributor's. Their words
// are the opening, a push, a comment or a review reply, a review request and
// "ready for review"; ours are a comment or a review of an inside account.
// A bot's words are nobody's.
//
// GitHub gives no time for a push. The checks of the last commit start with
// it, so the first of them says when; a commit with no checks (a pull request
// in conflict has none) has only its own date, which can be before its push.
// Only the last push is known, not the ones before it.
function waitsOf(p, who) {
  const last = (nodes(p.commits)[0] || {}).commit || {}, suites = nodes(last.checkSuites), out = [];
  const held = suites.filter(s => s.conclusion === "ACTION_REQUIRED" && s.workflowRun).map(s => ms(s.createdAt));
  if (held.length) out.push({ what: "run", since: Math.min(...held), last: Math.max(...held) });
  if (p.isDraft) return out;
  const said = [...nodes(p.comments).map(c => ({ ...c, at: ms(c.createdAt) })), ...nodes(p.reviews).map(r => ({ ...r, at: ms(r.submittedAt) }))].filter(x => x.at && x.author);
  const asks = nodes(p.timelineItems).filter(e => e.actor && e.actor.login === who).map(e => ({ at: ms(e.createdAt), kind: "review", ready: e.__typename === "ReadyForReviewEvent" }));
  // While it was a draft nobody was asked to look: the wait starts at the opening, or when it last left draft
  const opened = Math.max(ms(p.createdAt), ...asks.filter(a => a.ready).map(a => a.at));
  const ours = Math.max(0, ...said.filter(x => x.author.__typename !== "Bot" && x.author.login !== who && !isOutside(false, x.authorAssociation)).map(x => x.at));
  // A push is theirs unless another account made its commit (a maintainer who brought the branch up to date)
  const by = last.author && last.author.user ? last.author.user.login : who;
  const pushed = by === who ? (suites.length ? Math.min(...suites.map(s => ms(s.createdAt))) : ms(last.committedDate)) : 0;
  const theirs = [{ at: opened, kind: "review" }, { at: pushed, kind: "review" }, ...asks, ...said.filter(x => x.author.login === who).map(x => ({ at: x.at, kind: "answer" }))]
    .filter(x => x.at >= opened && x.at > ours).sort((a, b) => a.at - b.at);
  // One that nobody here ever answered waits for its review, whatever was said last
  if (theirs.length) out.push({ what: ours ? theirs.at(-1).kind : "review", since: theirs[0].at, last: theirs.at(-1).at });
  return out;
}
const openPull = p => {
  const roll = ((p.commits && p.commits.nodes && p.commits.nodes[0] && p.commits.nodes[0].commit.statusCheckRollup) || {}).state;
  const bot = !!p.author && p.author.__typename === "Bot", outside = isOutside(bot, p.authorAssociation);
  return { n: p.number, title: String(p.title || "").slice(0, 200), draft: !!p.isDraft, mergeable: p.mergeable || "UNKNOWN", ci: CI[roll] || null,
    created: Date.parse(p.createdAt) || 0, updated: Date.parse(p.updatedAt) || 0, author: p.author ? String(p.author.login) : "", bot,
    outside, branch: String(p.headRefName || ""), waits: [] };
};
// The merges are asked for from the day of UTC (GitHub's search counts so) that
// the last read, last, may not have had whole: an hour is left for the search to
// learn of one. The days before it are finished, so they are taken from that
// read. With none, or an old one, all eight days are asked for: they hold the
// last seven of any zone
async function readGithub(env, t, last) {
  const repo = env.REPO || "tarikbc/ZyperOS", [owner, name] = repo.split("/"), q = JSON.stringify;
  const first8 = ms(utcDay(t - 7 * 86400000)), from = Math.max(first8, last ? ms(utcDay(last.at - 3600000)) : 0);
  const merges = after => `out: search(query: ${q(`repo:${repo} is:pr is:merged merged:>=${utcDay(from)}`)}, type: ISSUE, first: 100${after ? `, after: ${q(after)}` : ""}) { pageInfo { hasNextPage endCursor } nodes { ... on PullRequest { mergedAt } } }`;
  const pulls = after => `open: pullRequests(states: OPEN, first: 100, orderBy: { field: CREATED_AT, direction: ASC }${after ? `, after: ${q(after)}` : ""}) { pageInfo { hasNextPage endCursor } nodes { ${PR_FIELDS} } }`;
  const first = await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { ${pulls()}
    merged: pullRequests(states: MERGED, first: 100, orderBy: { field: UPDATED_AT, direction: DESC }) { nodes { number title createdAt mergedAt } }
    releases(first: 40, orderBy: { field: CREATED_AT, direction: DESC }) { nodes { tagName isPrerelease isDraft publishedAt } } }
    ${merges()} }`);
  const out = last ? last.out.filter(x => x >= first8 && x < from) : [];
  for (let part = first.out; part;) {
    out.push(...part.nodes.map(p => ms(p.mergedAt)));
    part = part.pageInfo.hasNextPage ? (await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { id } ${merges(part.pageInfo.endCursor)} }`)).out : null;
  }
  const open = [...first.repository.open.nodes];
  // 100 a page, 300 open pull requests at most
  for (let info = first.repository.open.pageInfo, page = 1; info.hasNextPage && page < 3; page++) {
    const more = (await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { ${pulls(info.endCursor)} } }`)).repository.open;
    open.push(...more.nodes); info = more.pageInfo;
  }
  const pullsNow = open.map(openPull), theirs = pullsNow.filter(p => p.outside);
  for (let i = 0; i < theirs.length; i += 100) {
    const part = theirs.slice(i, i + 100);
    const said = (await graphql(env, `query { repository(owner: ${q(owner)}, name: ${q(name)}) { ${part.map(p => `p${p.n}: pullRequest(number: ${p.n}) { isDraft createdAt ${SAID_FIELDS} }`).join(" ")} } }`)).repository;
    for (const p of part) p.waits = waitsOf(said[`p${p.n}`], p.author || null);
  }
  const running = await timedGet(env, "/actions/runs?status=in_progress&per_page=1"), queued = await timedGet(env, "/actions/runs?status=queued&per_page=1");
  const count = x => (x && Number.isInteger(x.total_count) ? x.total_count : null);
  return { form: STATE_FORM, at: t, open: pullsNow, out,
    merged: first.repository.merged.nodes.filter(p => p.mergedAt).map(p => ({ n: p.number, title: String(p.title || "").slice(0, 200), created: Date.parse(p.createdAt) || 0, merged: Date.parse(p.mergedAt) || 0 })).sort((a, b) => b.merged - a.merged),
    releases: first.repository.releases.nodes.filter(x => !x.isDraft && x.publishedAt).map(x => ({ tag: x.tagName, pre: !!x.isPrerelease, at: Date.parse(x.publishedAt) || 0 })),
    runs: count(running) == null || count(queued) == null ? null : { running: count(running), queued: count(queued) } };
}
// The kept read for the page's stamp: its time, and whether a new one would
// say more, because GitHub told of a change since and the minute between two
// reads is over. So a page asks for it when it can get it, not at each event
export async function githubMark(env, t = now()) {
  const r = await env.DB.prepare(`SELECT json_extract(value, '$.at') AS at, (SELECT json_extract(value, '$.read') FROM settings WHERE key = ?) AS changed FROM settings WHERE key = ?`).bind(CHANGED, STATE_KEY).first();
  return r ? `${r.at}${r.changed > r.at && t - r.at >= STATE_MS ? "+" : ""}` : "";
}
// The kept read, with no question to GitHub
export async function keptGithub(env) {
  try { return JSON.parse((await getSetting(env.DB, STATE_KEY)) || "null"); } catch { return null; }
}
// asKept: the kept read whatever its age, for a page that is read again only
// because of an answer on it
export async function githubState(env, t = now(), asKept = false) {
  const last = await keptGithub(env), kept = last && last.form === STATE_FORM ? last : null;
  if (kept && (asKept || t - kept.at < STATE_MS)) return { ...kept, failed: false };
  const read = env.GITHUB_TOKEN ? await readGithub(env, t, kept).catch(e => { console.error("control room: GitHub", e && e.message || e); return null; }) : null;
  if (!read) return kept ? { ...kept, failed: true } : null;
  await putSetting(env.DB, STATE_KEY, JSON.stringify(read));
  return { ...read, failed: false };
}
