// rc test runs. A pre-release's "Please test" list becomes the run's tests;
// each tester writes one report for each handheld they test on, answering
// as they go, and sends it with logs from the handheld after testing. Each
// Problem becomes a New bug (or joins one), and the answers earn bones once
// the logs (or a maintainer) confirm the build ran on that handheld.
import { findSimilar } from "./meaning.js";
import { html, redirect, done } from "./http.js";
import { now, createRequest, firstStatus, addEvent, countSince } from "./db.js";
import { currentPerson, randomToken } from "./auth/session.js";
import { page, notFound } from "./pages/layout.js";
import { HANDHELD_IDS } from "./gen/devices.js";
import { BOARD_IDS } from "./gen/boards.js";
import { TICKET, takeHeld, askTicket } from "./tickets.js";
import { handhelds, cutTitle, similar, TEST_VERSION, BOARD_HANDHELDS } from "./requests.js";
import { award, release, giveToy, takeBack } from "./bones.js";
import { zyper } from "./pages/zyper.js";
import { tr, tk, en } from "./i18n.js";
import { unlimited } from "./limits.js";

const HOUR = 3600000;
const NOTE_MAX = 1000;
const ANSWERS = { ok: tk("OK"), bad: tk("Problem"), skip: tk("Did not test") };
// Handhelds a test's title can name, longest first ("Brick Pro" before "Brick")
const NAMED = [["Smart Pro S", "TrimUI Smart Pro S"], ["Brick Pro", "TrimUI Brick Pro"], ["Smart Pro", "TrimUI Smart Pro"], ["Brick", "TrimUI Brick"],
  ["Pixel 2", "GKD Pixel 2"], ["R36S Plus", "R36S Plus"], ["R36H", "R36H"], ["R36XX", "R36XX"], ["G350", "BatleXP G350"], ["RGB20S", "Powkiddy RGB20S"]];
const HHS = () => handhelds().filter(h => h !== "Every handheld" && h !== "Another handheld");

function guessHandhelds(title) {
  let t = ` ${title} `;
  const out = [];
  for (const [w, name] of NAMED) {
    const re = new RegExp(`\\b${w.replace(/ /g, "\\s+")}\\b`, "i");
    const m = t.match(re);
    if (m) { out.push([m.index, name]); t = t.replace(re, " ".repeat(m[0].length)); }
  }
  // In the order the title names them
  return out.length ? out.sort((a, b) => a[0] - b[0]).map(x => x[1]).join(", ") : "all";
}
// The numbered list under a "Please test" heading: "N. **Title.** text"
export function parseTests(body) {
  const lines = String(body || "").split(/\r?\n/);
  const start = lines.findIndex(l => /^#{1,4}\s*please test\b/i.test(l.trim()));
  if (start < 0) return [];
  const out = [];
  for (const l of lines.slice(start + 1)) {
    if (/^#{1,4}\s/.test(l.trim())) break;
    const m = l.trim().match(/^(\d{1,3})\.\s+\*\*(.+?)\*\*\s*(.*)$/);
    if (!m) continue;
    const title = m[2].trim().replace(/[.:]$/, "").trim().slice(0, 120);
    out.push({ n: Number(m[1]), title, body: m[3].replace(/\*\*/g, "").replace(/`/g, "").trim().slice(0, 1500), handhelds: guessHandhelds(title) });
  }
  return out;
}

export async function createRun(env, version, body) {
  const db = env.DB;
  await db.prepare("INSERT OR IGNORE INTO runs (version, created_at) VALUES (?, ?)").bind(version, now()).run();
  if ((await db.prepare("SELECT COUNT(*) AS n FROM tests WHERE version = ?").bind(version).first()).n) return;
  let tests = parseTests(body);
  if (!tests.length) {
    const prev = await db.prepare("SELECT version FROM runs WHERE version != ? AND EXISTS (SELECT 1 FROM tests t WHERE t.version = runs.version) ORDER BY created_at DESC, rowid DESC LIMIT 1").bind(version).first();
    if (prev) tests = (await db.prepare("SELECT n, title, body, handhelds FROM tests WHERE version = ? ORDER BY n").bind(prev.version).all()).results;
  }
  if (tests.length) await db.batch(tests.map(t => db.prepare("INSERT OR IGNORE INTO tests (version, n, title, body, handhelds) VALUES (?, ?, ?, ?, ?)").bind(version, t.n, t.title, t.body, t.handhelds)));
}

// A test fits a handheld when it is for all, names it, or names its board
export function fits(t, hh, board) {
  if (!t.handhelds || t.handhelds === "all") return true;
  return t.handhelds.split(",").map(s => s.trim()).some(x => x === hh || x.startsWith(hh + " ") || (board && board.startsWith(x)));
}
// A board name only when it is one of ours, for a handheld that has boards
const BOARDS = new Set(Object.values(BOARD_IDS));
const validBoard = (hh, b) => BOARD_HANDHELDS.includes(hh) && BOARDS.has(b) ? b : "";
const LOGS_A_DAY = 10;

// Do the logs name this rc? Read through the archive (gzip) for the version,
// as about.txt and the logs write it. A pack from another build does not.
export async function namesVersion(bytes, v, also = []) {
  try {
    const reader = new Blob([bytes]).stream().pipeThrough(new DecompressionStream("gzip")).getReader();
    const dec = new TextDecoder("utf-8");
    // The version, and one of the handheld's names (any case), somewhere in it
    const names = also.filter(Boolean).map(x => x.toLowerCase());
    const keep = Math.max(v.length, ...names.map(x => x.length));
    let tail = "", total = 0, gotV = false, gotH = !names.length;
    for (;;) {
      const { done: end, value } = await reader.read();
      if (end) return false;
      total += value.length;
      if (total > 64 * 1048576) { reader.cancel(); return false; }
      const s = tail + dec.decode(value, { stream: true });
      if (!gotV && s.includes(v)) gotV = true;
      if (!gotH) { const low = s.toLowerCase(); gotH = names.some(x => low.includes(x)); }
      if (gotV && gotH) { reader.cancel(); return true; }
      tail = s.slice(-keep);
    }
  } catch { return false; }
}
const runOf = (db, v) => TEST_VERSION.test(v) ? db.prepare("SELECT version FROM runs WHERE version = ?").bind(v).first() : null;
const testsOf = async (db, v) => (await db.prepare("SELECT id, n, title, body, handhelds FROM tests WHERE version = ? ORDER BY n").bind(v).all()).results;
const reportOf = (db, v, pid, hh) => db.prepare("SELECT * FROM reports WHERE version = ? AND person_id = ? AND handheld = ?").bind(v, pid, hh).first();
async function ensureReport(db, v, pid, hh, board) {
  await db.prepare("INSERT OR IGNORE INTO reports (version, person_id, handheld, board, created_at) VALUES (?, ?, ?, ?, ?)").bind(v, pid, hh, board || null, now()).run();
  if (board) await db.prepare("UPDATE reports SET board = ? WHERE version = ? AND person_id = ? AND handheld = ? AND sent_at IS NULL").bind(board, v, pid, hh).run();
  return reportOf(db, v, pid, hh);
}
const hhLink = (v, hh, board, path = "") => `/board/t/${v}${path}?` + new URLSearchParams(board ? { hh, b: board } : { hh }).toString();

// The logs a handheld sent: claimed once, within the hour, into the report
async function claimForReport(env, ctx, ticket, rep) {
  // At most LOGS_A_DAY reports a day get logs from one person, in the same statement
  const take = () => env.DB.prepare(`UPDATE tickets SET report_id = ? WHERE id = ? AND request_id IS NULL AND report_id IS NULL AND created_at > ?
      AND (SELECT COUNT(*) FROM reports WHERE person_id = ? AND logs_at > ?) < ? RETURNING key, size`)
    .bind(rep.id, ticket, now() - HOUR, rep.person_id, now() - 24 * HOUR, LOGS_A_DAY).first();
  const row = await take() || (await takeHeld(env, ticket) ? await take() : null);
  if (!row) return false;
  const o = await env.MEDIA.get(row.key);
  if (!o) { await env.DB.prepare("UPDATE tickets SET report_id = NULL WHERE id = ?").bind(ticket).run(); return false; }
  const key = `t/${rep.id}/${randomToken(12)}-zyperos-logs.tar.gz`;
  const bytes = await o.arrayBuffer();
  // The handheld as the logs name it: its name, its short id, or its board
  const ids = Object.entries(HANDHELD_IDS).filter(([, n]) => n === rep.handheld).map(([k]) => k);
  const ok = await namesVersion(bytes, rep.version, [rep.handheld, ...ids, rep.board || ""]) ? 1 : 0;
  await env.MEDIA.put(key, bytes, { httpMetadata: { contentType: "application/octet-stream" } });
  await env.MEDIA.delete(row.key);
  if (rep.logs_key) await env.MEDIA.delete(rep.logs_key);
  await env.DB.prepare("UPDATE reports SET logs_key = ?, logs_size = ?, logs_at = ?, logs_ok = ? WHERE id = ?").bind(key, row.size, now(), ok, rep.id).run();
  // Logs of this rc after the report was sent: its held bones count now
  if (rep.sent_at && ok) await release(env, ctx, "answer", `report:${rep.id}:%`);
  return true;
}

// /board/t?h=&v=&b=&t=: the code on the handheld's Test This Build screen
export async function link(req, env, ctx, url) {
  const q = url.searchParams, v = String(q.get("v") || "");
  const hh = HANDHELD_IDS[q.get("h")] || "";
  const board = BOARD_IDS[q.get("b")] || "";
  const t = String(q.get("t") || "");
  if (!hh || !TEST_VERSION.test(v)) return redirect("/board");
  if (t && TICKET.test(t)) {
    await askTicket(env, t);
    const p = await currentPerson(req, env);
    if (!p) return redirect("/board/signin?return=" + encodeURIComponent(url.pathname + url.search));
    if (!p.blocked && await runOf(env.DB, v)) {
      const rep = await ensureReport(env.DB, v, p.id, hh, board);
      await claimForReport(env, ctx, t, rep);
      return redirect(hhLink(v, hh, "", "/review"));
    }
  }
  return redirect(hhLink(v, hh, board));
}

const HOW = () => html`<section class="box howto"><h2>${tr("How it works")}</h2><ol>
<li><b>${tr("Scan.")}</b> ${tr("Test This Build on the handheld shows a code: it opens these tests for that handheld.")}</li>
<li><b>${tr("Test,")}</b> ${tr("and answer each test here as you go. Your answers save by themselves: close the page and come back any time.")}</li>
<li><b>${tr("Done?")}</b> ${tr("On the handheld, choose I'm Done. It sends your logs and shows a new code: scan it, then send.")}</li></ol></section>`;

function testItem(v, t, a, rep, hh, board, canAnswer, twins) {
  const id = `t${t.id}`;
  const form = (val, label, cls) => html`<button class="${cls}" name="answer" value="${val}" aria-pressed="${a && a.answer === val ? "true" : "false"}">${label}</button>`;
  const hidden = html`<input type="hidden" name="hh" value="${hh}"><input type="hidden" name="board" value="${board || ""}"><input type="hidden" name="test" value="${t.id}">`;
  return html`<li class="${"test" + (a ? " done " + a.answer : "")}" id="${id}"><span class="tn">${t.n}</span><div><h3>${t.title}</h3>${t.body ? html`<p>${t.body}</p>` : ""}
${canAnswer ? html`<form method="post" action="${`/board/t/${v}/answer#${id}`}" class="ans">${hidden}${form("ok", tr("OK"), "okb")}${form("bad", tr("Problem"), "badb")}${form("skip", tr("Did not test"), "")}</form>
${a && a.answer === "bad" ? html`<form method="post" action="${`/board/t/${v}/answer#${id}`}" class="prob">${hidden}<input type="hidden" name="answer" value="bad">
<label for="${"n" + t.id}">${tr("What went wrong?")}</label><textarea id="${"n" + t.id}" name="note" maxlength="1000">${a.note}</textarea>
${twins.length ? html`<fieldset><legend>${tr("Is it one of these?")}</legend>${twins.map(s => html`<label class="twin"><input type="radio" name="same" value="${s.id}"${a.request_id === s.id ? " checked" : ""}> #${s.id} ${s.title}</label>`)}
<label class="twin"><input type="radio" name="same" value=""${a.request_id ? "" : " checked"}> ${tr("None: a new bug")}</label></fieldset>` : ""}
<button class="btn small">${tr("Save")}</button></form>` : ""}`
    : a ? html`<p class="small">${tr(ANSWERS[a.answer])}</p>` : ""}</div></li>`;
}

export async function runPage(req, env, v, url) {
  const run = await runOf(env.DB, v);
  if (!run) return notFound();
  const p = await currentPerson(req, env);
  const tests = await testsOf(env.DB, v);
  const mine = p ? (await env.DB.prepare("SELECT handheld, board FROM reports WHERE version = ? AND person_id = ? ORDER BY created_at").bind(v, p.id).all()).results : [];
  let hh = url.searchParams.get("hh") || (mine[0] && mine[0].handheld) || "";
  if (!HHS().includes(hh)) hh = "";
  const rep = p && hh ? await reportOf(env.DB, v, p.id, hh) : null;
  const board = validBoard(hh, String(url.searchParams.get("b") || (rep && rep.board) || ""));
  const head = html`<a class="back" href="/board">‹ ${tr("Bugs and ideas")}</a><h1>${tr("Test {v}", { v })}</h1>`;
  if (!hh) return page({ title: tr("Test {v}", { v }), person: p || null, crumb: tr("Test {v}", { v }), body: html`${head}
<p class="sub">${tr("Pick the handheld you test on. Each handheld gets its own report.")}</p>
<form method="get" action="${`/board/t/${v}`}" class="row2"><label class="sr" for="hh">${tr("Handheld")}</label><select id="hh" name="hh">${HHS().map(h => html`<option>${h}</option>`)}</select><button class="btn pri">${tr("Show its tests")}</button></form>
${HOW()}` });
  const list = tests.filter(t => fits(t, hh, board));
  const answers = rep ? Object.fromEntries((await env.DB.prepare("SELECT test_id, answer, note, request_id FROM answers WHERE report_id = ?").bind(rep.id).all()).results.map(a => [a.test_id, a])) : {};
  const n = list.filter(t => answers[t.id]).length;
  const can = !!p && !p.blocked && !(rep && rep.sent_at);
  const twinsFor = async t => answers[t.id] && answers[t.id].answer === "bad" ? await findSimilar(env, `${t.title} ${answers[t.id].note}`, hh, { includeNew: true }) : [];
  const items = [];
  for (const t of list) items.push(testItem(v, t, answers[t.id], rep, hh, board, can, await twinsFor(t)));
  const others = mine.filter(x => x.handheld !== hh);
  return page({ title: tr("Test {v}", { v }), person: p || null, crumb: tr("Test {v}", { v }), body: html`${head}
${rep && rep.sent_at ? html`<div class="sentok" role="status"><b>${tr("Sent.")}</b> ${tr("Thank you! Each problem is a bug now, and you follow it.")}</div>` : ""}
<div class="fromhh">${zyper("", "small")}<p><b>${tr("Your {hh}", { hh })}</b>${board ? html` <span>(${board})</span>` : ""} · <a href="${`/board/t/${v}`}">${tr("another handheld")}</a></p></div>
${others.length ? html`<nav class="chips hhs" aria-label="${tr("Your handhelds")}">${[hh, ...others.map(o => o.handheld)].map(h => html`<a href="${hhLink(v, h, "")}"${h === hh ? html` aria-current="page"` : ""}>${h}</a>`)}</nav>` : ""}
${rep && rep.sent_at ? "" : HOW()}
<p class="vdone"><span class="bar" role="img" aria-label="${tr("{n} of {total} answered", { n, total: list.length })}"><i style="${`width:${list.length ? Math.round(n * 100 / list.length) : 0}%`}"></i></span><b>${tr("{n} of {total} answered", { n, total: list.length })}</b></p>
${p ? "" : html`<a class="btn pri" href="${"/board/signin?return=" + encodeURIComponent(url.pathname + url.search)}">${tr("Sign in to answer")}</a>`}
<ol class="tests">${items}</ol>
${p && !(rep && rep.sent_at) ? html`<section class="box logsstep${rep && rep.logs_key ? " got" : ""}"><h2>${rep && rep.logs_key ? tr("Logs added") : tr("Last: your logs")}</h2>
<p class="small">${rep && rep.logs_key ? tr("Logs from this handheld came after you started. They show the build ran on it.") : tr("When you finish: on the handheld, open Test This Build and choose I'm Done, then scan the new code.")}</p></section>
${n ? html`<a class="btn pri full" href="${hhLink(v, hh, "", "/review")}">${tr("Review and send")}</a>` : ""}` : ""}` });
}

export async function answer(req, env, v) {
  const p = await currentPerson(req, env);
  if (!p || p.blocked || !(await runOf(env.DB, v))) return notFound();
  const f = await req.formData();
  const hh = String(f.get("hh") || ""), a = String(f.get("answer") || "");
  const board = validBoard(hh, String(f.get("board") || ""));
  const t = await env.DB.prepare("SELECT id, title, handhelds FROM tests WHERE id = ? AND version = ?").bind(Number(f.get("test")), v).first();
  if (!HHS().includes(hh) || !t || !ANSWERS[a] || !fits(t, hh, board)) return page({ title: tr("Not for this handheld"), status: 400, body: html`<h1>${tr("That test is not for this handheld")}</h1><p><a href="${hhLink(v, hh, board)}">${tr("Back to the tests")}</a></p>` });
  const rep = await ensureReport(env.DB, v, p.id, hh, board);
  if (rep.sent_at) return redirect(hhLink(v, hh, ""));
  const note = a === "bad" ? String(f.get("note") || "").trim().slice(0, NOTE_MAX) : "";
  // Only a bug the Board offered as similar can take this problem
  const sameId = Number(f.get("same")) || null;
  const same = sameId && a === "bad" && (await findSimilar(env, `${t.title} ${note}`, hh, { includeNew: true })).some(s => s.id === sameId) ? { id: sameId } : null;
  await env.DB.prepare(`INSERT INTO answers (report_id, test_id, answer, note, request_id, at) VALUES (?, ?, ?, ?, ?, ?)
    ON CONFLICT(report_id, test_id) DO UPDATE SET answer = excluded.answer, note = CASE WHEN excluded.answer = 'bad' AND excluded.note = '' THEN answers.note ELSE excluded.note END,
      request_id = excluded.request_id, at = excluded.at`).bind(rep.id, t.id, a, note, same ? same.id : null, now()).run();
  return redirect(hhLink(v, hh, board) + `#t${t.id}`);
}

export async function reviewPage(req, env, v, url) {
  const p = await currentPerson(req, env);
  const hh = String(url.searchParams.get("hh") || "");
  if (!(await runOf(env.DB, v))) return notFound();
  if (!p) return redirect("/board/signin?return=" + encodeURIComponent(url.pathname + url.search));
  const rep = HHS().includes(hh) && await reportOf(env.DB, v, p.id, hh);
  if (!rep) return redirect(hhLink(v, hh, ""));
  const list = (await testsOf(env.DB, v)).filter(t => fits(t, hh, rep.board));
  const ans = (await env.DB.prepare("SELECT test_id, answer FROM answers WHERE report_id = ?").bind(rep.id).all()).results;
  const got = new Set(ans.map(a => a.test_id)), bad = ans.filter(a => a.answer === "bad").length;
  const left = list.filter(t => !got.has(t.id));
  return page({ title: tr("Ready to send"), person: p, crumb: tr("Test {v}", { v }), body: html`<a class="back" href="${hhLink(v, hh, "")}">‹ ${tr("Your tests")}</a><h1>${tr("Ready to send")}</h1>
<p class="sub">${tr("Your {v} report for the {where}.", { v, where: rep.board || hh })}</p>
<section class="box logsstep${rep.logs_ok ? " got" : ""}"><h2>${rep.logs_key ? tr("Logs added") : tr("No logs")}</h2><p class="small">${rep.logs_ok
  ? tr("Logs from this handheld on this build, sent after you started testing.")
  : rep.logs_key ? tr("These logs do not name {v}, so a maintainer checks the report before its bones count.", { v })
  : tr("Without logs your report goes too, and a maintainer checks it before its bones count. To add them: Test This Build, I'm Done, then scan the new code.")}</p></section>
<div class="counts"><div><b>${ans.filter(a => a.answer !== "skip").length}</b><span>${tr("of {total} tested", { total: list.length })}</span></div><div><b>${bad}</b><span>${tr("problems: each becomes a bug", { n: bad })}</span></div></div>
${left.length ? html`<p class="small">${tr("Not answered: {list}. They go as Did not test.", { list: left.map(t => t.n).join(", ") })} <a href="${hhLink(v, hh, "")}">${tr("Answer them")}</a></p>` : ""}
${rep.sent_at ? html`<p class="sentok"><b>${tr("Sent.")}</b></p>` : html`<form method="post" action="${`/board/t/${v}/send`}"><input type="hidden" name="hh" value="${hh}"><button class="btn pri full">${tr("Send the report")}</button></form>`}` });
}

export async function send(req, env, ctx, v) {
  const p = await currentPerson(req, env);
  if (!p || p.blocked || !(await runOf(env.DB, v))) return notFound();
  const hh = String((await req.formData()).get("hh") || "");
  const rep = HHS().includes(hh) && await reportOf(env.DB, v, p.id, hh);
  if (!rep) return redirect(hhLink(v, hh, ""));
  const db = env.DB;
  const sentAt = now();
  const took = await db.prepare("UPDATE reports SET sent_at = ? WHERE id = ? AND sent_at IS NULL RETURNING id").bind(sentAt, rep.id).first();
  if (!took) return redirect(hhLink(v, hh, ""));
  const where = rep.board || hh;
  // A quest (gap): a report sent earlier on this handheld left the test open,
  // and no report sent before this one answered it since
  const rows = (await db.prepare(`SELECT a.test_id, a.answer, a.note, a.request_id, t.n, t.title,
      (EXISTS (SELECT 1 FROM reports r2 WHERE r2.version = ?1 AND r2.handheld = ?2 AND r2.id != ?3 AND r2.sent_at IS NOT NULL AND r2.sent_at < ?4
          AND NOT EXISTS (SELECT 1 FROM answers a3 WHERE a3.report_id = r2.id AND a3.test_id = a.test_id AND a3.answer IN ('ok', 'bad')))
        AND NOT EXISTS (SELECT 1 FROM answers a2 JOIN reports r2 ON r2.id = a2.report_id WHERE a2.test_id = a.test_id AND r2.handheld = ?2 AND r2.id != ?3
          AND r2.sent_at IS NOT NULL AND r2.sent_at < ?4 AND a2.answer IN ('ok', 'bad'))) AS gap
    FROM answers a JOIN tests t ON t.id = a.test_id WHERE a.report_id = ?3 ORDER BY t.n`).bind(v, hh, rep.id, sentAt).all()).results;
  // New bugs from one person's reports: 20 a day (5 for a young account, no count for a maintainer); the rest join one
  const seasoned = p.seasoned_at !== null && p.seasoned_at <= sentAt;
  let room = unlimited(p) ? Infinity : Math.max(0, (seasoned ? 20 : 5) - await countSince(db, "requests", p.id, sentAt - 86400000));
  const extra = [];
  for (const a of rows) {
    if (a.answer === "skip") continue;
    if (a.answer === "bad") {
      let bug = a.request_id;
      if (bug) await addEvent(db, bug, en("Also found in the {v} tests, on the {where}", { v, where }));
      else if (room <= 0) { extra.push(a); continue; }
      else {
        room--;
        bug = await createRequest(db, { kind: "bug", status: firstStatus(p), title: cutTitle(`Test ${a.n} on the ${where}: ${a.title}`),
          body: `${a.note || "It did not work."}\n\nFound in the ${v} tests, test ${a.n}: ${a.title}.`, handheld: hh, board: rep.board || undefined, found_on: v, person_id: p.id });
        await addEvent(db, bug, en("From {name}'s {v} test report", { name: p.name, v }), p.id);
      }
      await db.batch([
        db.prepare("UPDATE answers SET request_id = ?, gap = ? WHERE report_id = ? AND test_id = ?").bind(bug, a.gap, rep.id, a.test_id),
        db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(bug, p.id),
      ]);
    } else await db.prepare("UPDATE answers SET gap = ? WHERE report_id = ? AND test_id = ?").bind(a.gap, rep.id, a.test_id).run();
    await award(env, p.id, "answer", `report:${rep.id}:${a.test_id}`, a.gap ? 4 : 2, { held: !rep.logs_ok, ctx });
  }
  if (extra.length) {
    const bug = await createRequest(db, { kind: "bug", status: firstStatus(p), title: cutTitle(`More problems from the ${v} tests on the ${where}`),
      body: extra.map(a => `Test ${a.n}, ${a.title}: ${a.note || "it did not work."}`).join("\n\n"), handheld: hh, board: rep.board || undefined, found_on: v, person_id: p.id });
    await db.batch([
      ...extra.map(a => db.prepare("UPDATE answers SET request_id = ?, gap = ? WHERE report_id = ? AND test_id = ?").bind(bug, a.gap, rep.id, a.test_id)),
      db.prepare("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)").bind(bug, p.id),
    ]);
    for (const a of extra) await award(env, p.id, "answer", `report:${rep.id}:${a.test_id}`, a.gap ? 4 : 2, { held: !rep.logs_ok, ctx });
  }
  // Rope: 3 rcs in a row; Stick: 5 handhelds. Only reports with real answers and proof count.
  const REAL = `r.person_id = ? AND r.sent_at IS NOT NULL AND (r.logs_ok = 1 OR r.checked = 1) AND r.checked != 2
    AND EXISTS (SELECT 1 FROM answers x WHERE x.report_id = r.id AND x.answer IN ('ok', 'bad'))`;
  const runs = (await db.prepare("SELECT version FROM runs ORDER BY created_at DESC, rowid DESC LIMIT 3").all()).results.map(r => r.version);
  const sentIn = new Set((await db.prepare(`SELECT DISTINCT r.version FROM reports r WHERE ${REAL}`).bind(p.id).all()).results.map(r => r.version));
  if (runs.length === 3 && runs.every(x => sentIn.has(x))) await giveToy(env, ctx, p.id, "rope", v);
  const hhs = (await db.prepare(`SELECT COUNT(DISTINCT r.handheld) AS n FROM reports r WHERE ${REAL}`).bind(p.id).first()).n;
  if (hhs >= 5) await giveToy(env, ctx, p.id, "stick", v);
  return done(hhLink(v, hh, ""), "sent");
}

// A problem a tester found, accepted as a bug: 15 more for them
export async function problemAccepted(env, ctx, requestId) {
  const r = await env.DB.prepare(`SELECT rp.person_id FROM answers a JOIN reports rp ON rp.id = a.report_id JOIN requests q ON q.id = a.request_id
    WHERE a.request_id = ? AND q.person_id = rp.person_id LIMIT 1`).bind(requestId).first();
  if (r) await award(env, r.person_id, "problem_bug", `req:${requestId}`, 15, { ctx });
}

// The grid: answers by test and handheld. Counts are for everyone.
export async function gridPage(req, env, v) {
  if (!(await runOf(env.DB, v))) return notFound();
  const p = await currentPerson(req, env);
  const tests = await testsOf(env.DB, v);
  const counts = (await env.DB.prepare(`SELECT a.test_id, r.handheld, SUM(a.answer = 'ok') AS ok, SUM(a.answer = 'bad') AS bad FROM answers a JOIN reports r ON r.id = a.report_id
    WHERE r.version = ? AND r.sent_at IS NOT NULL GROUP BY a.test_id, r.handheld`).bind(v).all()).results;
  const at = (t, h) => counts.find(c => c.test_id === t && c.handheld === h);
  const hhs = HHS();
  const cell = (t, h) => {
    if (!fits(t, h, "")) return html`<td class="na" title="${tr("Not for this handheld")}"></td>`;
    const c = at(t.id, h);
    if (c && c.bad) return html`<td class="bad" title="${tr("{bad} problem, {ok} OK", { bad: c.bad, ok: c.ok })}">${c.bad}</td>`;
    if (c && c.ok) return html`<td class="ok" title="${tr("{ok} OK", { ok: c.ok })}">${c.ok}</td>`;
    return html`<td class="gap" title="${tr("Nobody yet")}">?</td>`;
  };
  const sent = (await env.DB.prepare("SELECT COUNT(DISTINCT person_id) AS n FROM reports WHERE version = ? AND sent_at IS NOT NULL").bind(v).first()).n;
  return page({ title: tr("{v}: what was tested", { v }), person: p || null, crumb: tr("Test {v}", { v }), body: html`<a class="back" href="${`/board/t/${v}`}">‹ ${tr("The tests")}</a><h1>${tr("{v}: what was tested", { v })}</h1>
<p class="sub">${tr("{n} testers so far.", { n: sent })} ${tr("Each square counts the answers; a question mark is a test nobody ran on that handheld yet.")}</p>
<div class="gridwrap"><table class="grid"><tr><th></th>${hhs.map(h => html`<th class="hh" scope="col">${h}</th>`)}</tr>
${tests.map(t => html`<tr><th scope="row">${t.n} ${t.title}</th>${hhs.map(h => cell(t, h))}</tr>`)}</table></div>
<p class="key small"><span><i class="k ok"></i>${tr("OK")}</span> <span><i class="k bad"></i>${tr("A problem")}</span> <span><i class="k gap"></i>${tr("Nobody yet")}</span> <span><i class="k na"></i>${tr("Not for it")}</span></p>
${p && p.roles.has("maint") ? html`<p><a class="btn" href="${`/board/t/${v}/edit`}">${tr("Edit the tests")}</a></p>` : ""}` });
}

// Fetch quests: tests nobody ran yet on a handheld someone tested in this run
export async function quests(db, v) {
  if (!v) return [];
  const tests = await testsOf(db, v);
  const hhs = (await db.prepare("SELECT DISTINCT handheld FROM reports WHERE version = ?").bind(v).all()).results.map(r => r.handheld);
  const done_ = new Set((await db.prepare(`SELECT a.test_id || '|' || r.handheld AS k FROM answers a JOIN reports r ON r.id = a.report_id
    WHERE r.version = ? AND r.sent_at IS NOT NULL AND a.answer IN ('ok', 'bad')`).bind(v).all()).results.map(r => r.k));
  const out = [];
  for (const h of hhs) for (const t of tests) if (fits(t, h, "") && !done_.has(`${t.id}|${h}`)) out.push({ n: t.n, title: t.title, handheld: h });
  return out.slice(0, 8);
}
export const latestRun = db => db.prepare("SELECT version FROM runs ORDER BY created_at DESC, rowid DESC LIMIT 1").first();

export async function editPage(req, env, v) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint") || !(await runOf(env.DB, v))) return notFound();
  const tests = await testsOf(env.DB, v);
  const one = t => html`<form method="post" action="${`/board/t/${v}/edit`}" class="box stack"><input type="hidden" name="id" value="${t ? t.id : ""}">
<label for="${"ti" + (t ? t.id : "new")}">${t ? tr("Test {n}", { n: t.n }) : tr("A new test")}</label><input id="${"ti" + (t ? t.id : "new")}" name="title" value="${t ? t.title : ""}" maxlength="120" required>
<label for="${"bo" + (t ? t.id : "new")}">${tr("What to do")}</label><textarea id="${"bo" + (t ? t.id : "new")}" name="body" class="short" maxlength="1500">${t ? t.body : ""}</textarea>
<label for="${"hh" + (t ? t.id : "new")}">${tr("For which handhelds (\"all\", or names with commas)")}</label><input id="${"hh" + (t ? t.id : "new")}" name="handhelds" value="${t ? t.handhelds : "all"}" maxlength="200">
<div class="btns"><button class="btn pri">${t ? tr("Save") : tr("Add it")}</button>${t ? html`<button class="btn quiet" name="action" value="delete">${tr("Delete")}</button>` : ""}</div></form>`;
  return page({ title: tr("Edit {v}'s tests", { v }), person: p, crumb: tr("Test {v}", { v }), body: html`<a class="back" href="${`/board/t/${v}/grid`}">‹ ${tr("The grid")}</a><h1>${tr("{v}'s tests", { v })}</h1>
<p class="sub">${tr("Names in \"For which handhelds\" match a handheld or the start of a board's name (R36S Plus matches R36S Plus-V20).")}</p><div class="stack">${tests.map(one)}${one(null)}</div>` });
}
export async function saveEdit(req, env, v) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("maint") || !(await runOf(env.DB, v))) return notFound();
  const f = await req.formData(), id = Number(f.get("id")) || 0;
  const title = String(f.get("title") || "").trim().slice(0, 120), body = String(f.get("body") || "").trim().slice(0, 1500);
  const hhs = String(f.get("handhelds") || "all").split(",").map(s => s.trim()).filter(Boolean).join(", ").slice(0, 200) || "all";
  const db = env.DB;
  if (id && f.get("action") === "delete") {
    if (!(await db.prepare("SELECT 1 FROM answers WHERE test_id = ?").bind(id).first())) await db.prepare("DELETE FROM tests WHERE id = ? AND version = ?").bind(id, v).run();
  } else if (id && title) await db.prepare("UPDATE tests SET title = ?, body = ?, handhelds = ? WHERE id = ? AND version = ?").bind(title, body, hhs, id, v).run();
  else if (title) await db.prepare("INSERT INTO tests (version, n, title, body, handhelds) VALUES (?, (SELECT COALESCE(MAX(n), 0) + 1 FROM tests WHERE version = ?), ?, ?, ?)").bind(v, v, title, body, hhs).run();
  return done(`/board/t/${v}/edit`, "saved");
}

// One report, for its tester and maintainers; a maintainer counts its bones
export async function reportPage(req, env, v, id) {
  const p = await currentPerson(req, env);
  const rep = await env.DB.prepare("SELECT r.*, pe.name FROM reports r JOIN people pe ON pe.id = r.person_id WHERE r.id = ? AND r.version = ?").bind(id, v).first();
  if (!p || !rep || !(p.id === rep.person_id || p.roles.has("mod"))) return notFound();
  const ans = (await env.DB.prepare("SELECT a.answer, a.note, a.request_id, t.n, t.title FROM answers a JOIN tests t ON t.id = a.test_id WHERE a.report_id = ? ORDER BY t.n").bind(id).all()).results;
  const maint = p.roles.has("mod");
  return page({ title: tr("{name}'s {v} report", { name: rep.name, v }), person: p, crumb: tr("Test {v}", { v }), body: html`<a class="back" href="${`/board/t/${v}/grid`}">‹ ${tr("The grid")}</a>
<h1>${tr("{name}'s {v} report", { name: rep.name, v })}</h1><p class="sub">${rep.board || rep.handheld}${rep.sent_at ? "" : " · " + tr("not sent yet")}</p>
${rep.logs_key && (p.id === rep.person_id || p.roles.has("maint")) ? html`<p><a class="btn" href="${`/board/t/logs/${rep.id}`}" download>${tr("Download the logs")}</a></p>` : rep.logs_key ? html`<p class="small">${tr("It has logs; maintainers read them.")}</p>` : html`<p class="small">${tr("No logs.")}</p>`}
<ul class="tl">${ans.map(a => html`<li><b>${a.n} ${a.title}:</b> ${tr(ANSWERS[a.answer])}${a.note ? html`. ${a.note}` : ""}${a.request_id ? html` · <a href="${`/board/${a.request_id}`}">#${a.request_id}</a>` : ""}</li>`)}</ul>
${rep.logs_key && !rep.logs_ok ? html`<p class="small">${tr("These logs do not name {v}: check them before counting.", { v })}</p>` : ""}
${maint && rep.person_id !== p.id && rep.sent_at && !rep.logs_ok && !rep.checked ? html`<div class="btns"><form method="post" action="${`/board/t/${v}/report/${id}/count`}"><button class="btn pri">${tr("Count its bones")}</button></form>
<form method="post" action="${`/board/t/${v}/report/${id}/reject`}"><button class="btn quiet">${tr("Not a real test")}</button></form></div>` : ""}` });
}
export async function checkReport(req, env, ctx, v, id, ok) {
  const p = await currentPerson(req, env);
  if (!p || !p.roles.has("mod")) return notFound();
  // checked: 1 counted, 2 not a real test; nobody checks their own
  const r = await env.DB.prepare("UPDATE reports SET checked = ? WHERE id = ? AND version = ? AND sent_at IS NOT NULL AND person_id != ? AND checked = 0 AND logs_ok = 0 RETURNING id").bind(ok ? 1 : 2, id, v, p.id).first();
  if (!r) return notFound();
  if (ok) await release(env, ctx, "answer", `report:${id}:%`);
  else for (const b of (await env.DB.prepare("SELECT id FROM bones WHERE kind = 'answer' AND ref LIKE ?").bind(`report:${id}:%`).all()).results) await takeBack(env, b.id, en("Not a real test"), ctx);
  return done("/board/inbox", "saved");
}
export async function reportLogs(req, env, id) {
  const p = await currentPerson(req, env);
  const rep = await env.DB.prepare("SELECT person_id, logs_key FROM reports WHERE id = ?").bind(id).first();
  if (!p || !rep || !rep.logs_key || !(p.id === rep.person_id || p.roles.has("maint"))) return notFound();
  const o = await env.MEDIA.get(rep.logs_key);
  if (!o) return notFound();
  return new Response(o.body, { headers: { "content-type": "application/octet-stream", "content-disposition": 'attachment; filename="zyperos-logs.tar.gz"', "cache-control": "private, no-store", "x-content-type-options": "nosniff" } });
}
// For the inbox: sent reports with no logs, waiting for a check
export async function waitingReports(db) {
  return (await db.prepare(`SELECT r.id, r.version, r.handheld, r.board, pe.name FROM reports r JOIN people pe ON pe.id = r.person_id
    WHERE r.sent_at IS NOT NULL AND r.logs_ok = 0 AND r.checked = 0 AND pe.blocked = 0 ORDER BY r.sent_at LIMIT 50`).all()).results;
}
