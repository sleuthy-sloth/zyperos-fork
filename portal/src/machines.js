// A maintainer's machine tells the Board its own queues, for the Control
// Room (src/control-room.js): build slots, merge trains, a handheld in use.
// A hosted page cannot read a computer, so a small script on the machine
// (tools/board-report.py) sends them, once a minute, with the machine's own
// token. The token is made on the page, shown once, and kept as its SHA-256.
// The Board keeps each machine's last report and when it came, nothing more,
// but for the coordinator it last named: a report with none leaves that one.
//
// A report is data from another computer: every field is checked, texts are
// cut by a limit and shown escaped, and a report past a limit is refused
// whole, with the reason, so the kept one never holds a part of a bad one.
import { html, json, done } from "./http.js";
import { now } from "./db.js";
import { over } from "./limits.js";
import { currentPerson } from "./auth/session.js";
import { refreshRole } from "./auth/oauth.js";
import { page, notFound } from "./pages/layout.js";
import { tr } from "./i18n.js";
import { alarmsForReport } from "./control-room.js";
import { answersWaiting } from "./decisions.js";
import { saving } from "./reads.js";

// A machine that sent nothing for this long is silent: its numbers leave the
// stations, and the page says when it was last seen
export const SILENT_MS = 5 * 60000;
export const LIMITS = { lanes: 8, rows: 100, prs: 30, text: 200, gates: 20, flaky: 5, session: 80, sessions: 60, title: 120, recap: 400, ask: 200, answers: 4, answer: 40, model: 60, app: 40, uses: 8, usage: 6, program: 40, cores: 1024, memMb: 1e8, bytes: 262144, machines: 5, slots: 64, count: 100000 };
const KINDS = ["build", "train", "device", "other"];
// What a job says it is, and its class in the build queue: 1 a release build,
// 2 a merge train, 3 work that goes first, 5 other declared work. A job that
// declared nothing has no class and comes after them all
export const JOB_KINDS = ["release", "train", "preflight", "checks", "build", "kit", "study"];
export const JOB_CLASSES = [1, 2, 3, 5];
// The machine's owner is a maintainer now, not blocked and not gone: a lost
// role ends its reports too
const OWNER_IS_MAINT = `EXISTS (SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id JOIN people o ON o.id = i.person_id
  WHERE i.person_id = m.person_id AND i.provider = 'github' AND rc.role = 'maint' AND o.blocked = 0 AND o.deleted_at IS NULL)`;

const isObj = v => !!v && typeof v === "object" && !Array.isArray(v);
// A count from another computer: whole, not negative, and not past a limit,
// so no number of its can make the page draw without end
const whole = (v, max = LIMITS.count) => Number.isInteger(v) && v >= 0 && v <= max;
const text = v => typeof v === "string" && v.length <= LIMITS.text;
const session = v => typeof v === "string" && v.length <= LIMITS.session && /^[A-Za-z0-9_-]*$/.test(v);

// Whose a job is: the session that started it and the folder it runs in
function owner(r, name) {
  if (r.session != null && !session(r.session)) return { error: `${name} "session" is at most ${LIMITS.session} letters, digits, _ and -` };
  if (r.folder != null && !text(r.folder)) return { error: `${name} "folder" is a text of at most ${LIMITS.text} characters` };
  const folder = (r.folder || "").trim();
  return { owner: { ...(r.session ? { session: r.session } : {}), ...(folder ? { folder } : {}) } };
}
// What a job declared: its kind, the pull request and the item it serves, its
// class, and a kind that failed the queue's own check of its command. Until
// when a hold keeps it from its start is an ISO time in UTC
const ISO = /^\d{4}-\d\d-\d\dT\d\d:\d\d:\d\d(?:\.\d{1,3})?Z$/, isoTime = v => typeof v === "string" && ISO.test(v) && Number.isFinite(Date.parse(v));
function declared(r) {
  for (const k of ["kind", "kind_refused"]) if (r[k] != null && r[k] !== "" && !JOB_KINDS.includes(r[k])) return { error: `a row's "${k}" is one of ${JOB_KINDS.join(", ")}, or empty` };
  for (const k of ["pr", "item"]) if (r[k] != null && !(whole(r[k]) && r[k] > 0)) return { error: `a row's "${k}" is a number, 1 to ${LIMITS.count}` };
  if (r.class != null && !JOB_CLASSES.includes(r.class)) return { error: `a row's "class" is one of ${JOB_CLASSES.join(", ")}` };
  if (r.held_until != null && r.held_until !== "" && !isoTime(r.held_until)) return { error: 'a row\'s "held_until" is an ISO time in UTC, or empty' };
  return { said: Object.fromEntries(["kind", "pr", "item", "class", "kind_refused", "held_until"].filter(k => r[k]).map(k => [k, r[k]])) };
}
// A session of a coding tool that works on ZyperOS on this machine: what it
// does, and what it asks a person. "gone" is one whose process is no more
// with no end said; its why is the state it had
export const SESSION_STATES = ["working", "waits", "idle", "ended", "gone"];
const LIVE_WHY = ["turn", "question", "permission", "form", "answer", "turn_end", "start", "error"];
const END_WHY = ["clear", "resume", "logout", "prompt_input_exit", "bypass_permissions_disabled", "other", "end"];
const WHYS = { working: LIVE_WHY, waits: LIVE_WHY, idle: LIVE_WHY, ended: END_WHY, gone: ["working", "waits", "idle"] };
// A text's length as people count it, so a picture letter is one
const upTo = (v, max) => typeof v === "string" && v.length <= max * 2 && [...v].length <= max;
function sessionRow(s, t) {
  if (!isObj(s)) return { error: "a session is an object" };
  if (!session(s.session) || !s.session) return { error: `a session's "session" is 1 to ${LIMITS.session} letters, digits, _ and -` };
  if (s.host != null && !session(s.host)) return { error: `a session's "host" is at most ${LIMITS.session} letters, digits, _ and -` };
  if (!SESSION_STATES.includes(s.state)) return { error: `a session's "state" is one of ${SESSION_STATES.join(", ")}` };
  if (!WHYS[s.state].includes(s.why)) return { error: `a session's "why" when it is ${s.state} is one of ${WHYS[s.state].join(", ")}` };
  for (const [k, max] of [["folder", LIMITS.text], ["branch", LIMITS.title], ["title", LIMITS.title], ["model", LIMITS.model], ["app", LIMITS.app], ["recap", LIMITS.recap], ["ask", LIMITS.ask], ["refused_what", LIMITS.title]])
    if (s[k] != null && !upTo(s[k], max)) return { error: `a session's "${k}" is a text of at most ${max} characters` };
  for (const k of ["since", "seen", "started"]) if (!isoTime(s[k]) || Date.parse(s[k]) > t + 60000) return { error: `a session's "${k}" is an ISO time in UTC, not in the future` };
  for (const k of ["turns", "background", "refused"]) if (s[k] != null && !whole(s[k])) return { error: `a session's "${k}" is a whole number, ${LIMITS.count} at most` };
  if (s.blocked != null && typeof s.blocked !== "boolean") return { error: 'a session\'s "blocked" is true or false' };
  if (s.answers != null && !(Array.isArray(s.answers) && s.answers.length <= LIMITS.answers && s.answers.every(a => upTo(a, LIMITS.answer)))) return { error: `a session's "answers" is at most ${LIMITS.answers} texts of ${LIMITS.answer} characters` };
  const texts = Object.fromEntries(["folder", "branch", "title", "model", "app", "recap", "ask"].map(k => [k, (s[k] || "").trim()]));
  return { row: { session: s.session, host: s.host || "", ...texts, answers: s.answers || [], blocked: !!s.blocked, state: s.state, why: s.why, since: s.since, seen: s.seen, started: s.started, turns: s.turns || 0, background: s.background || 0, refused: s.refused || 0, refused_what: s.refused ? (s.refused_what || "").trim() : "" } };
}
// Whose something is: a session's ids and its folder, all empty for a person's
// own terminal
function whose(u, name) {
  for (const k of ["session", "host"]) if (u[k] != null && !session(u[k])) return { error: `${name} "${k}" is at most ${LIMITS.session} letters, digits, _ and -` };
  if (u.folder != null && !text(u.folder)) return { error: `${name} "folder" is a text of at most ${LIMITS.text} characters` };
  return { ids: { session: u.session || "", host: u.host || "", folder: (u.folder || "").trim() } };
}
const past = (v, t) => isoTime(v) && Date.parse(v) <= t + 60000;
// A handheld on the machine's cable: there or not, the sessions that used it
// in the last 10 minutes, and its last use
function deviceUse(l, t) {
  if (l.connected == null) return { use: {} };
  if (typeof l.connected !== "boolean") return { error: 'a lane\'s "connected" is true or false' };
  if (l.uses != null && !(Array.isArray(l.uses) && l.uses.length <= LIMITS.uses)) return { error: `a lane's "uses" is a list of at most ${LIMITS.uses}` };
  const uses = [];
  for (const u of l.uses || []) {
    if (!isObj(u)) return { error: "a use is an object" };
    const w = whose(u, "a use's");
    if (w.error) return w;
    if (!whole(u.n) || u.n < 1) return { error: `a use's "n" is 1 to ${LIMITS.count}` };
    if (!past(u.last, t)) return { error: 'a use\'s "last" is an ISO time in UTC, not in the future' };
    // Its first call too, from a reporter that says it
    if (u.first != null && !(past(u.first, t) && Date.parse(u.first) <= Date.parse(u.last))) return { error: 'a use\'s "first" is an ISO time in UTC, not after its "last"' };
    uses.push({ ...w.ids, n: u.n, ...(u.first != null ? { first: u.first } : {}), last: u.last });
  }
  let last_use = null;
  if (l.last_use != null) {
    if (!isObj(l.last_use)) return { error: 'a lane\'s "last_use" is an object' };
    const w = whose(l.last_use, 'a "last_use"');
    if (w.error) return w;
    if (!past(l.last_use.at, t)) return { error: 'a "last_use" "at" is an ISO time in UTC, not in the future' };
    last_use = { ...w.ids, at: l.last_use.at };
  }
  return { use: { connected: l.connected, uses, last_use } };
}
// The session that coordinates its owner's others on this machine, and when it
// last said so (its beat). src/for-you.js says what that changes
function coordinator(c, t) {
  if (!isObj(c)) return { error: '"coordinator" is an object' };
  if (!session(c.session) || !c.session) return { error: `the coordinator's "session" is 1 to ${LIMITS.session} letters, digits, _ and -` };
  if (c.host != null && !session(c.host)) return { error: `the coordinator's "host" is at most ${LIMITS.session} letters, digits, _ and -` };
  if (!past(c.beat, t)) return { error: 'the coordinator\'s "beat" is an ISO time in UTC, not in the future' };
  return { coordinator: { session: c.session, host: c.host || "", beat: c.beat } };
}
// Who uses the processor: a session with all that it started, or a program by its name
function usageRow(u) {
  if (!isObj(u)) return { error: 'a "usage" row is an object' };
  const w = whose(u, 'a "usage" row\'s'), own = !!(u.session || u.host);
  if (w.error) return w;
  if (own ? u.name != null : !(upTo(u.name, LIMITS.program) && u.name.trim())) return { error: `a "usage" row has a session or a "name" of 1 to ${LIMITS.program} characters` };
  if (!whole(u.cpu, LIMITS.cores * 100)) return { error: `a "usage" row's "cpu" is a whole number, ${LIMITS.cores * 100} at most` };
  if (!whole(u.mem_mb, LIMITS.memMb)) return { error: `a "usage" row's "mem_mb" is a whole number, ${LIMITS.memMb} at most` };
  return { row: { ...(own ? { session: w.ids.session, host: w.ids.host } : { name: u.name.trim() }), cpu: u.cpu, mem_mb: u.mem_mb } };
}
// What holds a train that waits: the job at the head of the queue
function holder(h, t) {
  if (!isObj(h)) return { error: 'a row\'s "held_by" is an object' };
  if (h.what != null && !text(h.what)) return { error: `a "held_by" row's "what" is a text of at most ${LIMITS.text} characters` };
  const o = owner(h, 'a "held_by" row\'s');
  if (o.error) return o;
  if (!Number.isInteger(h.since) || h.since <= 0 || h.since > t + 60000) return { error: 'a "held_by" row\'s "since" is a time in milliseconds, not in the future' };
  if (h.slots != null && !(whole(h.slots, LIMITS.slots) && h.slots >= 1)) return { error: `a "held_by" row's "slots" is 1 to ${LIMITS.slots}` };
  return { held: { what: (h.what || "").trim(), ...o.owner, since: h.since, slots: h.slots || 1 } };
}

// Where a train is, and when it should end (tools/board-report.py): "cause" is
// a failed gate that looks for the pull request that broke it
export const TRAIN_STAGES = ["preflight", "check", "linux", "merge", "cause"];
// An end is at most a week away: more is a wrong clock
const END_MAX = 7 * 86400000;
function trainEnd(r, t) {
  if (r.stage != null && r.stage !== "" && !TRAIN_STAGES.includes(r.stage)) return { error: `a row's "stage" is one of ${TRAIN_STAGES.join(", ")}` };
  if (r.eta != null && !(Number.isInteger(r.eta) && r.eta > 0 && r.eta < t + END_MAX)) return { error: 'a row\'s "eta" is a time in milliseconds, a week ahead at most' };
  if (r.late != null && typeof r.late !== "boolean") return { error: 'a row\'s "late" is true or false' };
  return { end: { ...(r.stage ? { stage: r.stage } : {}), ...(r.eta ? { eta: r.eta } : {}), ...(r.late ? { late: true } : {}) } };
}

// One job: what runs, who it is for, since when, and (a train) its pull requests
function row(r, t) {
  if (!isObj(r)) return { error: "a row is an object" };
  if (!text(r.what) || !r.what.trim()) return { error: `a row's "what" is a text of 1 to ${LIMITS.text} characters` };
  if (r.who != null && !text(r.who)) return { error: `a row's "who" is a text of at most ${LIMITS.text} characters` };
  // A minute of grace for a clock that runs ahead
  if (!Number.isInteger(r.since) || r.since <= 0 || r.since > t + 60000) return { error: 'a row\'s "since" is a time in milliseconds, not in the future' };
  if (r.slots != null && !(whole(r.slots, LIMITS.slots) && r.slots >= 1)) return { error: `a row's "slots" is 1 to ${LIMITS.slots}` };
  if (r.prs != null && !(Array.isArray(r.prs) && r.prs.length <= LIMITS.prs && r.prs.every(n => whole(n) && n > 0))) return { error: `a row's "prs" is at most ${LIMITS.prs} pull request numbers` };
  if (r.lane != null && r.lane !== "" && r.lane !== "first") return { error: 'a row\'s "lane" is "first" or empty' };
  if (r.place != null && !(whole(r.place) && r.place >= 1)) return { error: `a row's "place" is 1 to ${LIMITS.count}` };
  const o = owner(r, "a row's"), h = r.held_by != null ? holder(r.held_by, t) : {}, d = declared(r), e = trainEnd(r, t);
  if (o.error || h.error || d.error || e.error) return { error: o.error || h.error || d.error || e.error };
  return { row: { what: r.what.trim(), who: (r.who || "").trim(), since: r.since, slots: r.slots || 1, ...o.owner, ...(r.lane ? { lane: r.lane } : {}), ...(r.place ? { place: r.place } : {}), ...d.said,
    ...(r.prs && r.prs.length ? { prs: [...new Set(r.prs)] } : {}), ...(h.held ? { held_by: h.held } : {}), ...e.end } };
}
function rows(list, t) {
  if (list == null) return { rows: [] };
  if (!Array.isArray(list)) return { error: '"running" and "waiting" are lists' };
  const out = [];
  for (const r of list) { const c = row(r, t); if (c.error) return c; out.push(c.row); }
  return { rows: out };
}

// A report, checked: { state } with only the fields the Board knows, or { error }
export function checkPayload(x, t = now()) {
  if (!isObj(x)) return { error: "a report is an object" };
  if (!Array.isArray(x.lanes)) return { error: '"lanes" is a list' };
  if (x.lanes.length > LIMITS.lanes) return { error: `at most ${LIMITS.lanes} lanes` };
  const lanes = [];
  for (const l of x.lanes) {
    if (!isObj(l)) return { error: "a lane is an object" };
    if (!text(l.name) || !l.name.trim()) return { error: `a lane's "name" is a text of 1 to ${LIMITS.text} characters` };
    if (l.kind != null && !KINDS.includes(l.kind)) return { error: `a lane's "kind" is one of ${KINDS.join(", ")}` };
    for (const k of ["slots", "free"]) if (l[k] != null && !whole(l[k], LIMITS.slots)) return { error: `a lane's "${k}" is a whole number, ${LIMITS.slots} at most` };
    if (l.waiting_total != null && !whole(l.waiting_total)) return { error: `a lane's "waiting_total" is a whole number, ${LIMITS.count} at most` };
    const run = rows(l.running, t), wait = rows(l.waiting, t);
    if (run.error || wait.error) return { error: run.error || wait.error };
    if (run.rows.length + wait.rows.length > LIMITS.rows) return { error: `at most ${LIMITS.rows} rows a lane` };
    if (l.waiting_total != null && l.waiting_total < wait.rows.length) return { error: 'a lane\'s "waiting_total" is not less than its waiting rows' };
    const d = l.kind === "device" ? deviceUse(l, t) : { use: {} };
    if (d.error) return d;
    lanes.push({ name: l.name.trim(), kind: l.kind || "other", ...(l.slots != null ? { slots: l.slots } : {}), ...(l.free != null ? { free: l.free } : {}),
      running: run.rows, waiting: wait.rows, ...(l.waiting_total != null ? { waiting_total: l.waiting_total } : {}), ...d.use });
  }
  const state = { lanes };
  if (x.gauges != null) {
    if (!isObj(x.gauges)) return { error: '"gauges" is an object' };
    const g = {};
    if (x.gauges.disk_free_gb != null) { if (typeof x.gauges.disk_free_gb !== "number" || !(x.gauges.disk_free_gb >= 0) || !(x.gauges.disk_free_gb <= 1e7)) return { error: '"disk_free_gb" is a number' }; g.disk_free_gb = Math.round(x.gauges.disk_free_gb); }
    for (const k of ["folders", "folders_changed"]) if (x.gauges[k] != null) { if (!whole(x.gauges[k])) return { error: `"${k}" is a whole number` }; g[k] = x.gauges[k]; }
    if (x.gauges.load1 != null) { if (typeof x.gauges.load1 !== "number" || !(x.gauges.load1 >= 0) || !(x.gauges.load1 <= LIMITS.count)) return { error: '"load1" is a number' }; g.load1 = Math.round(x.gauges.load1 * 10) / 10; }
    if (x.gauges.cores != null) { if (!whole(x.gauges.cores, LIMITS.cores) || x.gauges.cores < 1) return { error: `"cores" is 1 to ${LIMITS.cores}` }; g.cores = x.gauges.cores; }
    state.gauges = g;
  }
  if (x.gates != null) {
    if (!Array.isArray(x.gates) || x.gates.length > LIMITS.gates) return { error: `"gates" is a list of at most ${LIMITS.gates}` };
    state.gates = [];
    for (const g of x.gates) {
      if (!isObj(g) || !Number.isInteger(g.at) || g.at <= 0 || g.at > t + 60000 || typeof g.ok !== "boolean" || (g.prs != null && !whole(g.prs))) return { error: 'a gate is { "at": a time, "ok": true or false, "prs": a count }' };
      state.gates.push({ at: g.at, ok: g.ok, prs: g.prs || 0 });
    }
    state.gates.sort((a, b) => a.at - b.at);
  }
  if (x.flaky != null) {
    if (!Array.isArray(x.flaky) || x.flaky.length > LIMITS.flaky) return { error: `"flaky" is a list of at most ${LIMITS.flaky}` };
    state.flaky = [];
    for (const f of x.flaky) {
      if (!isObj(f) || !text(f.check) || !f.check.trim() || !whole(f.n)) return { error: 'a flaky check is { "check": its name, "n": a count }' };
      state.flaky.push({ check: f.check.trim(), n: f.n });
    }
    state.flaky.sort((a, b) => b.n - a.n);
  }
  if (x.usage != null) {
    if (!Array.isArray(x.usage) || x.usage.length > LIMITS.usage) return { error: `"usage" is a list of at most ${LIMITS.usage}` };
    state.usage = [];
    for (const u of x.usage) { const c = usageRow(u); if (c.error) return c; state.usage.push(c.row); }
  }
  if (x.sessions != null) {
    if (!Array.isArray(x.sessions) || x.sessions.length > LIMITS.sessions) return { error: `"sessions" is a list of at most ${LIMITS.sessions}` };
    state.sessions = [];
    for (const s of x.sessions) { const c = sessionRow(s, t); if (c.error) return c; state.sessions.push(c.row); }
  }
  if (x.coordinator != null) {
    const c = coordinator(x.coordinator, t);
    if (c.error) return c;
    state.coordinator = c.coordinator;
  }
  return { state };
}

export async function tokenHash(token) {
  return [...new Uint8Array(await crypto.subtle.digest("SHA-256", new TextEncoder().encode(token)))].map(b => b.toString(16).padStart(2, "0")).join("");
}
// A new machine and its token: zbm_ and 32 random bytes. Only its hash is kept
export async function newMachine(env, personId, name) {
  const bytes = crypto.getRandomValues(new Uint8Array(32));
  const token = "zbm_" + btoa(String.fromCharCode(...bytes)).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
  const r = await env.DB.prepare("INSERT INTO machines (person_id, name, token_hash, created_at) VALUES (?, ?, ?, ?) RETURNING id").bind(personId, name, await tokenHash(token), now()).first();
  return { id: r.id, token };
}

const maintainer = async (req, env) => { const p = await currentPerson(req, env); return p && p.roles.has("maint") ? p : null; };

// The page's "Add a machine": its token, shown this once
export async function addMachine(req, env) {
  const p = await maintainer(req, env);
  if (!p) return notFound();
  const name = String((await req.formData()).get("name") || "").replace(/\s+/g, " ").trim().slice(0, 40);
  if (!name) return done("/board/control-room", "machine-name");
  const have = (await env.DB.prepare("SELECT COUNT(*) AS n FROM machines WHERE person_id = ?").bind(p.id).first()).n;
  if (have >= LIMITS.machines) return done("/board/control-room", "machine-max");
  const { token } = await newMachine(env, p.id, name);
  const r = page({ title: tr("A token for {name}", { name }), person: p, crumb: tr("Control Room"), body: html`<h1>${tr("A token for {name}", { name })}</h1>
<p class="sub">${tr("Copy it now. The Board keeps only its hash and cannot show it again.")}</p>
<p class="prline"><code>${token}</code><button type="button" class="btn quiet" data-copy="${token}">${tr("Copy")}</button></p>
<p class="sub">${tr("Save it in the token file that the machine's {config} names. Then {command} shows what the machine will send, and sends nothing.", { config: html`<code>board-report.json</code>`, command: html`<code>python3 tools/board-report.py --print</code>` })}</p>
<p><a class="btn pri" href="/board/control-room">${tr("Back to the Control Room")}</a></p>` });
  r.headers.set("cache-control", "no-store");
  return r;
}

// Any maintainer removes a machine (one that went silent for good lights an
// alarm for all of them); its token stops at once
export async function removeMachine(req, env, id) {
  const p = await maintainer(req, env);
  if (!p) return notFound();
  const r = await env.DB.prepare("DELETE FROM machines WHERE id = ? RETURNING id").bind(id).first();
  return r ? done("/board/control-room", "machine-removed") : notFound();
}

// POST /board/machine: a machine's report, with its token as the proof
export async function machineReport(req, env) {
  const got = (req.headers.get("Authorization") || "").match(/^Bearer (zbm_[\w-]{20,100})$/);
  if (!got) return json({ error: "no" }, 401);
  const m = await env.DB.prepare(`SELECT m.id, m.person_id, i.provider_id AS github_id, i.login, rc.checked_at FROM machines m
      JOIN identities i ON i.person_id = m.person_id AND i.provider = 'github' JOIN role_cache rc ON rc.github_id = i.provider_id
    WHERE m.token_hash = ? AND ${OWNER_IS_MAINT}`).bind(await tokenHash(got[1])).first();
  if (!m) return json({ error: "no" }, 401);
  // A maintainer's role is asked again once a day, as on their own visits:
  // a machine goes on reporting when its owner does not come by, and access
  // that was taken away must end for it too
  if ((!m.checked_at || m.checked_at < now() - 86400000) && await refreshRole(env, m.github_id, m.login) !== "maint") return json({ error: "no" }, 401);
  if (await over(env.DB, `machine:${m.id}`, 10, 60000)) return json({ error: "Too many reports. One in 10 seconds is enough." }, 429);
  if (Number(req.headers.get("content-length")) > LIMITS.bytes) return json({ error: `A report is at most ${LIMITS.bytes} bytes.` }, 413);
  const body = await req.text();
  if (new TextEncoder().encode(body).length > LIMITS.bytes) return json({ error: `A report is at most ${LIMITS.bytes} bytes.` }, 413);
  let x;
  try { x = JSON.parse(body); } catch { return json({ error: "not JSON" }, 400); }
  const c = checkPayload(x, now());
  if (c.error) return json({ error: c.error }, 400);
  // The report replaces the kept one, and the coordinator it does not name stays
  await env.DB.prepare(`UPDATE machines SET seen_at = ?2, state = CASE WHEN json_type(?1, '$.coordinator') IS NULL AND json_type(state, '$.coordinator') IS NOT NULL
    THEN json_set(?1, '$.coordinator', json_extract(state, '$.coordinator')) ELSE ?1 END WHERE id = ?3`).bind(JSON.stringify(c.state), now(), m.id).run();
  // The answer says which alarms are on and which work goes first, as of 5
  // minutes ago at most, so a watcher and the build queue on the machine ask
  // for nothing more. The report is kept already: a fault here is the Board's,
  // and does not refuse it
  // While the day's reads are saved (src/reads.js) the answer has neither, and says so
  const paused = await saving(env);
  const { alarms, queue } = paused ? {} : await alarmsForReport(env).catch(e => { console.error("alarms", e && e.message || e); return {}; });
  // and which decisions have an answer that waits for its session, so the
  // watcher can tell that session. Not the answer: its own tool reads it
  const answered = await answersWaiting(env, m.person_id).catch(e => { console.error("decisions", e && e.message || e); return null; });
  return json({ ok: true, ...(alarms ? { alarms } : {}), ...(queue ? { queue } : {}), ...(answered ? { decisions: answered } : {}), ...(paused ? { paused: "The Board saves its database's reads until 00:00 UTC. Until then this answer has no alarms and no queue; the report is kept." } : {}) });
}

// Every maintainer's machine with its last report, oldest machine first
export async function machinesNow(env, t = now()) {
  const list = (await env.DB.prepare(`SELECT m.id, m.person_id, m.name, m.state, m.seen_at, p.name AS owner FROM machines m JOIN people p ON p.id = m.person_id
    WHERE ${OWNER_IS_MAINT} ORDER BY m.id`).all()).results;
  return list.map(m => {
    let state = null;
    try { state = m.state ? JSON.parse(m.state) : null; } catch {}
    return { id: m.id, person_id: m.person_id, name: m.name, owner: m.owner, seen_at: m.seen_at || null, silent: !m.seen_at || t - m.seen_at > SILENT_MS, state };
  });
}
