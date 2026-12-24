// The Control Room: the whole line from a player's report to a release, as
// eleven stations, for maintainers. Each station has a number against a
// limit, a lamp, and a mode: Auto (it runs alone), Assist (a tool does it
// and a person says yes) or Manual (a person does it). The goal is that
// ZyperOS runs alone; this is where that shows.
//
// Three sources: the Board's own rows, GitHub in one kept read
// (src/github.js) and what each maintainer's machine reports
// (src/machines.js). snapshot() reads them; line() is pure and turns one
// snapshot into stations, alarms and rows, with the viewer's days
// (src/zone.js). A source that gave nothing leaves its stations with no number
// and a lamp that is off: no number is made up.
// The words are the page's (src/pages/control-room.js).
import { wrongIn } from "./kept.js";
import { READS, dayKey, readsNow } from "./reads.js";
import { now, getSetting, putSetting, inMain } from "./db.js";
import { reviewRows, statesOf, conf, isOn } from "./zyperbot-queue.js";
import { plannedVersions, newestFinal, cmpVersion } from "./plans.js";
import { githubState, githubMark, CHANGED } from "./github.js";
import { machinesNow, SILENT_MS } from "./machines.js";
import { openAlarms, alarmNotes, writeAlarms } from "./alarms.js";
import { forYou, forYouSources, dutyOf } from "./for-you.js";
import { zone, dayStart, byDay } from "./zone.js";
import { newestOf, lapsed, allHolds } from "./pull-holds.js";

const MIN = 60000, DAY = 86400000;
export const STATION_IDS = ["reports", "triage", "backlog", "work", "prs", "slots", "train", "main", "tests", "testers", "release"];
// limit: the number at which the level is full. hi: the part of the limit
// where the level's mark stands. pipe: how work leaves the station (it
// flows, or it is slow because a person picks what goes next).
// mode is a first reading of who does the station's work today.
export const SPEC = {
  reports: { mode: "auto", limit: 80, hi: .6, pipe: "run" },
  triage: { mode: "assist", limit: 25, hi: .5, pipe: "run" },
  backlog: { mode: "manual", limit: 250, hi: .6, pipe: "slow" },
  work: { mode: "assist", limit: 150, hi: .7, pipe: "run" },
  prs: { mode: "manual", limit: 100, hi: .5, pipe: "run" },
  slots: { mode: "auto", limit: 20, hi: .4, pipe: "run" },
  // The train's level is the minutes its oldest train has waited
  train: { mode: "assist", limit: 120, hi: .5, pipe: "run" },
  main: { mode: "auto", limit: 60, hi: .9, pipe: "run" },
  tests: { mode: "manual", limit: 20, hi: .8, pipe: "slow" },
  testers: { mode: "assist", limit: 40, hi: .6, pipe: "slow" },
  // The release's level is its planned items merged; it has no mark
  release: { mode: "manual", limit: null, hi: 2, pipe: "run" },
};
// Where each alarm's line is
// (contributorHours, approveHours: the wait of a contributor, and of a run that
// needs our approval, that turns their alarm red; labels: jobs of one session; askMin, askRedMin:
// how long a session waits for a person; lostHours: how long one that is gone
// is said)
export const ALARM = { queue: 20, queueWarn: 8, trainMin: 120, gates: 3, conflicts: 5, contributors: 1, contributorHours: 24, approveHours: 1, labels: 3, rowMin: 1, askMin: 15, askRedMin: 120, lostHours: 24, review: 8, flaky: 5, askDays: 7, diskGb: 80, triageWarn: 12 };
export const STAGES = ["none", "claimed", "draft", "review", "train", "merged", "ready"];

// Where an item is on its way. The local train is the gate here, so an open
// pull request in a train is a stage of its own.
export function stageOf(it, trainPrs) {
  if (it.status === "ready") return "ready";
  // Live already (a site or Discord item is, at its merge): done for its version
  if (it.status === "released") return "merged";
  if (inMain(it.prs)) return "merged";
  const open = it.prs.filter(p => p.state === "open");
  if (open.some(p => trainPrs.has(p.n))) return "train";
  if (open.length) return "review";
  if (it.prs.some(p => p.state === "draft")) return "draft";
  return it.who.length ? "claimed" : "none";
}
// The next release: the lowest planned version above the newest final
export function nextVersion(planned, final) {
  return planned.filter(v => !final || cmpVersion(v, final) > 0).sort(cmpVersion)[0] || null;
}
// The jobs of the build queue that a session started on its machine. A job
// says the app's id of its session, or the session's own when it has none
export function jobsOf(m, s) {
  const mine = list => list.filter(j => j.session && j.session === (s.host || s.session)).length;
  const build = m.state.lanes.filter(l => l.kind === "build");
  return { running: build.reduce((a, l) => a + mine(l.running), 0), waiting: build.reduce((a, l) => a + mine(l.waiting), 0) };
}
// The sessions on the page: those that wait for a person, the longest wait
// first, then those that work, are idle, are gone, each the newest first. One
// that ended is not shown. One that stopped after auto mode refused a step
// waits for a person too, though it asks nothing. lamp: a wait is amber, then
// red as its alarm is
export const forPerson = s => s.state === "waits" || (s.state === "idle" && s.refused > 0);
// and has for this many minutes: one that is answered at once is nobody's work.
// The lane's rows (src/for-you.js) after rowMin, the alarm after askMin
export const waitsFor = (s, t, min) => forPerson(s) && t - s.since >= min * MIN;
const SESSION_ORDER = ["working", "idle", "gone"];
function sessionRows(live, open, t) {
  const pull = b => (b && b !== "main" ? open.find(p => p.branch === b && !p.outside) || open.find(p => p.branch === b) : null);
  return live.flatMap(m => (m.state.sessions || []).filter(s => s.state !== "ended").map(s => ({ ...s, machine: m.id, since: Date.parse(s.since), seen: Date.parse(s.seen), jobs: jobsOf(m, s), pr: (pull(s.branch) || {}).n || null,
    lamp: forPerson(s) ? (t - Date.parse(s.since) >= ALARM.askRedMin * MIN ? "bad" : "warn") : s.state === "working" ? "ok" : s.state === "gone" ? "bad" : "off" })))
    .sort((a, b) => !forPerson(a) - !forPerson(b) || (forPerson(a) ? 0 : SESSION_ORDER.indexOf(a.state) - SESSION_ORDER.indexOf(b.state)) || (forPerson(a) ? a.since - b.since : b.seen - a.seen));
}
// Each session's title by its ids, of every machine that reported: a job, a
// handheld's use and the processor's say ids only. Of two with one app's id
// (one that ended, and the one after it) the one that did not end
export function sessionNames(machines) {
  const names = new Map(), all = machines.flatMap(m => (m.state && m.state.sessions) || []);
  for (const s of [...all.filter(s => s.state === "ended"), ...all.filter(s => s.state !== "ended")]) for (const id of [s.session, s.host]) if (id && (s.title || s.folder)) names.set(id, s.title || s.folder);
  return names;
}
export const nameOf = (names, w) => (w.host && names.get(w.host)) || (w.session && names.get(w.session)) || "";
// The sessions that used a handheld at once, in the last 10 minutes: each can
// undo what the other does. Sessions that took turns are none: a use is a time,
// from its first call to its last, and two are at once when those times
// overlap. A session that holds the handheld's lock has it from then to now,
// between its calls too, so another's call in that time is at once with it. A
// lock says who in its own words: the holder is known by a session's id, or by
// the folder that its words begin with. A report that says no first call is an
// older one: there two sessions are enough. A use with no session is a person's
// own terminal
export function atOnce(l, t) {
  const uses = (l.uses || []).filter(u => u.session || u.host);
  if (uses.length < 2 || uses.some(u => !u.first)) return uses.length > 1 ? uses : [];
  const holds = r => {
    const id = r.session || r.who, word = String(r.who || "").split(" ")[0], by = uses.filter(u => id && (u.session === id || u.host === id)), near = by.length ? by : uses.filter(u => word && u.folder === word);
    return near.length === 1 ? near[0] : null;
  };
  const times = uses.map(u => ({ u, from: Date.parse(u.first), to: Date.parse(u.last) }));
  for (const r of l.running || []) { const h = times.find(x => x.u === holds(r)); if (h) { h.from = Math.min(h.from, r.since); h.to = t; } }
  return times.filter(a => times.some(b => a !== b && a.from < b.to && b.from < a.to)).map(x => x.u);
}
// When a train should end, as its machine last said. A time that went by since
// is no time any more: the train is later than usual
export const endOf = (r, t) => (r.eta && r.eta > t ? { eta: r.eta, ...(r.late ? { late: true } : {}) } : r.late || r.eta ? { late: true } : {});
// The build queue's classes, in its order; 0 is a job that declared nothing
const CLASSES = [1, 2, 3, 5, 0];
// A report of the older script has no class; its priority lane was for trains
// and releases only, and class 2 is that lane
const classOf = j => j.class || (j.lane === "first" ? 2 : 0);

// The work that goes first in the build queue, for the answer to a machine's
// report: every open pull request of a contributor, then what is urgent, then
// what is planned for the next release. One entry for each pull request and
// item; an item with no open pull request has one with none. FIRST_MAX at
// most. What is dropped first: the release's items with no pull request, the
// newest ones first, then its other ones; a contributor's last.
export const FIRST_MAX = 200;
const WHY = ["contributor", "urgent", "release"];
export function firstWork(items, version, prs) {
  const open = items.filter(it => it.status !== "released"), out = [];
  const opened = it => it.prs.filter(p => p.state === "open" || p.state === "draft").map(p => p.n);
  const outside = new Set(prs.filter(p => p.outside).map(p => p.n)), linked = new Set();
  for (const it of open) {
    // New is not on the board yet, so it is not in the release
    const why = it.urgent ? "urgent" : version && it.plan === version && it.status !== "new" ? "release" : null, list = opened(it);
    for (const n of list) if (outside.has(n)) { linked.add(n); out.push({ pr: n, item: it.id, why: "contributor" }); } else if (why) out.push({ pr: n, item: it.id, why });
    if (why && !list.length) out.push({ pr: null, item: it.id, why });
  }
  for (const n of outside) if (!linked.has(n)) out.push({ pr: n, item: null, why: "contributor" });
  const by = e => WHY.indexOf(e.why);
  return out.sort((a, b) => by(a) - by(b) || (a.pr == null) - (b.pr == null) || (a.pr ?? a.item) - (b.pr ?? b.item)).slice(0, FIRST_MAX);
}
const most = list => { const m = new Map(); for (const x of list) m.set(x, (m.get(x) || 0) + 1); const e = [...m].sort((a, b) => b[1] - a[1])[0]; return e ? { name: e[0], n: e[1] } : null; };
const avg3 = days => (days.length >= 4 ? Math.round(days.slice(-4, -1).reduce((a, d) => a + d.n, 0) / 3) : null);
const oldest = (list, key) => list.reduce((m, x) => (x[key] && (m == null || x[key] < m) ? x[key] : m), null);

// zone: whose days it counts, of the viewer (src/zone.js). The snapshot has
// times, so one that is kept gives each viewer their own days
export function line(snap, zone = "UTC") {
  const t = snap.now, gh = snap.gh || null, me = snap.viewer || {}, reads = snap.reads || null;
  // ---- the machines that report now
  const live = snap.machines.filter(m => !m.silent && m.state);
  const lanes = kind => live.flatMap(m => m.state.lanes.filter(l => l.kind === kind));
  const build = lanes("build"), rails = lanes("train");
  const waiting = build.flatMap(l => l.waiting), running = build.flatMap(l => l.running);
  const waitN = build.reduce((a, l) => a + (l.waiting_total ?? l.waiting.length), 0);
  const busy = running.reduce((a, r) => a + (r.slots || 1), 0), slotsTotal = build.reduce((a, l) => a + (l.slots || 0), 0);
  const trains = rails.flatMap(l => [...l.running.map(r => ({ ...r, state: "running" })), ...l.waiting.map(r => ({ ...r, state: "waiting" }))]);
  const trainPrs = new Set(trains.flatMap(r => r.prs || []));
  // With no pull request known in any train, the station counts the trains: those that run, else those that wait
  const railsRun = trains.filter(r => r.state === "running").length;
  const byTrain = trains.length && !trainPrs.size ? (railsRun ? "run" : "wait") : "";
  const oldJob = oldest(waiting, "since"), oldTrain = oldest(trains.filter(r => r.state === "waiting"), "since");
  const gates = live.flatMap(m => m.state.gates || []).sort((a, b) => a.at - b.at).slice(-14);
  let failRun = 0;
  for (let i = gates.length - 1; i >= 0 && !gates[i].ok; i--) failRun++;
  const flakyBy = new Map();
  for (const m of live) for (const f of m.state.flaky || []) flakyBy.set(f.check, (flakyBy.get(f.check) || 0) + f.n);
  const flaky = [...flakyBy].map(([check, n]) => ({ check, n })).sort((a, b) => b.n - a.n);
  const disks = live.map(m => (m.state.gauges || {}).disk_free_gb).filter(v => v != null), disk = disks.length ? Math.min(...disks) : null;
  const changed = live.map(m => (m.state.gauges || {}).folders_changed).filter(v => v != null);
  const silent = snap.machines.filter(m => m.silent);

  // ---- the Board's items
  const items = snap.items.map(it => ({ ...it, stage: stageOf(it, trainPrs) }));
  const version = nextVersion(snap.planned, snap.final);
  const order = s => STAGES.indexOf(s);
  const rel = version ? items.filter(it => it.plan === version && it.status !== "new").sort((a, b) => order(b.stage) - order(a.stage)) : [];
  const relN = s => rel.filter(it => it.stage === s).length, relDone = relN("merged") + relN("ready");
  const open = items.filter(it => it.status !== "released");
  const fresh = open.filter(it => it.status === "new"), work = open.filter(it => it.status === "progress"), free = open.filter(it => it.status === "accepted" && !it.who.length);
  const workN = s => work.filter(it => it.stage === s).length;
  const asked = open.filter(it => it.asked && it.status !== "new");
  const state = it => (snap.states.get(it.id) || { state: "review" }).state;
  const ready = fresh.filter(it => state(it) === "review").length, withBot = fresh.filter(it => state(it) === "bot").length, onReporter = fresh.filter(it => state(it) === "reporter").length;
  const oldNew = oldest(fresh, "created"), oldAsk = oldest(asked, "askedAt");
  const mergedWait = open.filter(it => it.stage === "merged");
  const posts = byDay(snap.posts.map(p => p.at), t, zone), postsNow = posts.at(-1).n, midnight = dayStart(t, zone);
  const bot = snap.bot;

  // ---- GitHub
  const prs = gh ? gh.open : [], outside = prs.filter(p => p.outside && !p.draft), conflict = prs.filter(p => p.mergeable === "CONFLICTING");
  // What contributors wait for from us (waitsOf in src/github.js), the oldest wait first.
  // held: a maintainer said Not yet to it, and that counts (src/pull-holds.js)
  const holdsNow = snap.holds || [], isHeld = p => holdsNow.some(h => h.pr === p.n && !lapsed(h, newestOf(p.waits), t));
  const theirs = prs.flatMap(p => (p.waits || []).map(w => ({ pr: p.n, title: p.title, author: p.author, waits_for: w.what, since: w.since, last: newestOf([w]), held: isHeld(p) }))).sort((a, b) => a.since - b.since);
  const theirPrs = new Set(theirs.map(w => w.pr)), undecided = theirs.filter(w => !w.held), theirN = what => undecided.filter(w => w.waits_for === what).length, hours = at => (t - at) / 3600000;
  const theirsLate = undecided.some(w => hours(w.since) >= (w.waits_for === "run" ? ALARM.approveHours : ALARM.contributorHours));
  const red = prs.filter(p => p.ci === "red").length, drafts = prs.filter(p => p.draft).length;
  // When GitHub does not answer, the days are those of its last read: nobody
  // knows the merges of a day that it was not asked about
  const merges = gh ? byDay(gh.out, gh.failed ? gh.at : t, zone) : [], mergesNow = merges.length ? merges.at(-1).n : 0;
  const week = gh ? gh.merged.filter(p => t - p.merged < 7 * DAY && p.created).map(p => p.merged - p.created).sort((a, b) => a - b) : [];
  const cycleH = week.length ? Math.round(week[Math.floor(week.length / 2)] / 360000) / 10 : null;
  // Test cards: the releases tagged test/v<version>-<name>.<n>, the newest of each name
  const cards = new Map();
  for (const r of gh ? gh.releases : []) { const m = r.tag.match(/^test\/v[\d.]+-(.+)\.(\d+)$/); if (m && (!cards.has(m[1]) || cards.get(m[1]).at < r.at)) cards.set(m[1], { name: `${m[1]}.${m[2]}`, at: r.at }); }
  const cardList = [...cards.values()].sort((a, b) => b.at - a.at);
  const rcs = gh && version ? gh.releases.map(r => r.tag.match(/^v([\d.]+)-rc\.(\d+)$/)).filter(m => m && m[1] === version).map(m => Number(m[2])) : [];
  const finalRel = gh && snap.final ? gh.releases.find(r => r.tag === "v" + snap.final) : null, finalAt = finalRel ? finalRel.at : null;
  const paceDays = finalAt && relDone && rel.length > relDone ? Math.round((rel.length - relDone) / (relDone / Math.max(1, (t - finalAt) / DAY))) : null;

  // ---- the stations, in the order work flows
  const mins = oldTrain ? (t - oldTrain) / MIN : 0;
  const S = {
    reports: { n: postsNow, lamp: "ok",
      f: { avg: avg3(posts), bugs: snap.lastDay.bugs, ideas: snap.lastDay.ideas, trend: posts.slice(-5).map(p => p.n), top: most(snap.posts.filter(p => p.at >= midnight).map(p => p.handheld || "Every handheld")), tickets: snap.lastDay.tickets } },
    triage: { n: fresh.length, lamp: fresh.length >= SPEC.triage.limit ? "bad" : fresh.length >= ALARM.triageWarn ? "warn" : "ok", hands: ready,
      f: { day: bot.day, cap: bot.cap, ready, withBot, onReporter, acted: bot.acted, week: bot.week, undone: bot.undone, left: Math.max(0, bot.cap - bot.day), oldNew, drafts: snap.drafts } },
    backlog: { n: free.length, lamp: "ok",
      f: { bugs: free.filter(it => it.kind === "bug").length, ideas: free.filter(it => it.kind === "idea").length, planned: version ? relN("none") : null, version,
        design: free.filter(it => it.design).length, votes: free.length ? Math.max(...free.map(it => it.votes)) : null, top: most(free.map(it => it.hh)) } },
    work: { n: work.length, lamp: "ok",
      f: { nopr: workN("claimed") + workN("none"), draft: workN("draft"), review: workN("review"), train: workN("train"), merged: workN("merged"),
        today: work.filter(it => it.act >= midnight).length, quiet: work.filter(it => it.act && t - it.act >= 5 * DAY).length, changed: changed.length ? changed.reduce((a, b) => a + b, 0) : null } },
    prs: gh ? { n: prs.length, lamp: conflict.length >= ALARM.conflicts ? "warn" : "ok", hands: new Set(undecided.map(w => w.pr)).size,
      f: { drafts, conflicts: conflict.length, outside: theirPrs.size, held: new Set(theirs.filter(w => w.held).map(w => w.pr)).size, mine: conflict.filter(p => me.login && p.author === me.login).length, train: rails.length ? trainPrs.size : null,
        noItem: prs.filter(p => !snap.linked.has(p.n)).length, oldest: oldest(prs, "created") } } : { n: null, lamp: "off", f: {} },
    slots: build.length ? { n: waitN, lamp: waitN >= ALARM.queue ? "bad" : waitN >= ALARM.queueWarn ? "warn" : "ok",
      f: { busy, total: slotsTotal, oldJob, all: waiting.filter(j => j.slots > 1).length, late: waiting.filter(j => (t - j.since) / MIN >= 120).length, noname: waiting.filter(j => !j.who && !j.folder).length, disk } } : { n: null, lamp: "off", f: {} },
    train: rails.length ? { n: byTrain ? railsRun || trains.length : trainPrs.size, lamp: mins > ALARM.trainMin || failRun >= ALARM.gates ? "bad" : "ok", lvl: mins / SPEC.train.limit,
      f: { trains: trains.length, byTrain, held: oldTrain, failRun, pass: gates.filter(g => g.ok).length, gates: gates.length, flaky: flaky[0] || null,
 } } : { n: null, lamp: "off", f: {} },
    main: gh ? { n: mergesNow, lamp: red * 2 > prs.length ? "warn" : "ok",
      f: { avg: avg3(merges), trend: merges.slice(-5).map(d => d.n), red, open: prs.length, cycleH, running: gh.runs ? gh.runs.running : null } } : { n: null, lamp: "off", f: {} },
    tests: gh ? { n: cardList.length, lamp: "ok", f: { wait: mergedWait.length, version, rc: rcs.length ? Math.max(...rcs) : null } } : { n: null, lamp: "off", f: {} },
    testers: { n: asked.length, lamp: oldAsk && (t - oldAsk) / DAY >= ALARM.askDays ? "warn" : "ok", f: { oldAsk, onReporter, reports: snap.reports } },
    release: version ? { n: version, lamp: "ok", lvl: rel.length ? relDone / rel.length : 0,
      f: { done: relDone, total: rel.length, final: snap.final, finalAt, stages: Object.fromEntries(STAGES.map(s => [s, relN(s)])), nopr: relN("none") + relN("claimed"), paceDays } } : { n: null, lamp: "off", lvl: null, f: { final: snap.final, finalAt } },
  };
  const stations = STATION_IDS.map(id => {
    const s = S[id], spec = SPEC[id];
    const lvl = s.lamp === "off" ? null : s.lvl !== undefined ? s.lvl : s.n / spec.limit;
    return { id, mode: spec.mode, hi: spec.hi, pipe: spec.pipe, hands: 0, ...s, lvl };
  });
  // A pipe beside a station whose lamp is red stands still
  stations.forEach((s, i) => { const next = stations[i + 1]; s.out = s.lamp === "bad" || (next && next.lamp === "bad") ? "held" : s.pipe; });
  const by = Object.fromEntries(stations.map(s => [s.id, s]));

  // ---- the alarms: nineteen fixed tiles, each on at its own line. machine is
  // the one whose report lights it; the Board's and GitHub's have none
  const from = f => (live.find(f) || {}).id ?? null;
  const waits = m => m.state.lanes.filter(l => l.kind === "build").reduce((a, l) => a + (l.waiting_total ?? l.waiting.length), 0), most1 = Math.max(0, ...live.map(waits));
  // The session with the most jobs whose declared kind failed the queue's
  // check. Counted in the build lanes only: a train's job is in both
  const wrong = live.flatMap(m => { const n = new Map(); for (const l of m.state.lanes) if (l.kind === "build") for (const j of [...l.running, ...l.waiting]) if (j.kind_refused && j.session) n.set(j.session, (n.get(j.session) || 0) + 1);
    return [...n].map(([session, n]) => ({ machine: m.id, session, n })); }).sort((a, b) => b.n - a.n)[0] || { n: 0 };
  // Work with no version is in no release's count and on no version's page
  const unplanned = work.filter(it => !it.plan).sort((a, b) => a.id - b.id);
  // The sessions that wait for a person, and those that stopped at work with no end said
  const sessions = sessionRows(live, prs, t), named = s => ({ title: s.title || s.folder || s.branch, since: s.since });
  const asking = sessions.filter(s => waitsFor(s, t, ALARM.askMin));
  const lost = sessions.filter(s => s.state === "gone" && s.why !== "idle" && t - s.seen < ALARM.lostHours * 3600000);
  // The handhelds that two sessions used at once
  const names = sessionNames(snap.machines);
  const shared = live.flatMap(m => m.state.lanes.filter(l => l.kind === "device").map(l => ({ machine: m.id, name: l.name, uses: atOnce(l, t) }))).filter(d => d.uses.length > 1);
  const tiles = [
    { key: "queue", on: waitN >= ALARM.queue, level: "bad", st: "slots", f: { n: waitN }, machine: from(m => waits(m) === most1) },
    { key: "held", on: mins > ALARM.trainMin, level: "bad", st: "train", f: { since: oldTrain }, machine: from(m => m.state.lanes.some(l => l.kind === "train" && l.waiting.some(r => r.since === oldTrain))) },
    { key: "gates", on: failRun >= ALARM.gates, level: "bad", st: "train", f: { n: failRun }, machine: from(m => (m.state.gates || []).some(g => g === gates.at(-1))) },
    { key: "checks", on: !!gh && red * 2 > prs.length, level: "warn", st: "main", f: { red, open: prs.length } },
    { key: "conflicts", on: conflict.length >= ALARM.conflicts, level: "warn", st: "prs", f: { n: conflict.length } },
    { key: "contributors", on: undecided.length >= ALARM.contributors, level: theirsLate ? "bad" : "warn", st: "prs", f: { runs: theirN("run"), reviews: theirN("review"), answers: theirN("answer"), since: undecided.length ? undecided[0].since : null } },
    { key: "review", on: ready + snap.drafts >= ALARM.review, level: "warn", st: "triage", f: { ready, drafts: snap.drafts } },
    { key: "flaky", on: !!flaky[0] && flaky[0].n >= ALARM.flaky, level: "warn", st: "train", f: flaky[0] || {}, machine: from(m => (m.state.flaky || []).some(f => f.check === flaky[0].check)) },
    { key: "bot", on: bot.stopped || bot.day >= bot.cap, level: "bad", st: "triage", f: {} },
    { key: "reporter", on: !!oldAsk && (t - oldAsk) / DAY >= ALARM.askDays, level: "warn", st: "testers", f: { since: oldAsk } },
    { key: "disk", on: disk != null && disk < ALARM.diskGb, level: "bad", st: "slots", f: { gb: disk }, machine: from(m => (m.state.gauges || {}).disk_free_gb === disk) },
    { key: "machine", on: silent.length > 0, level: "bad", st: "slots", f: silent.length ? { name: silent[0].name, seen: silent[0].seen_at } : {}, machine: silent.length ? silent[0].id : null },
    { key: "label", on: wrong.n >= ALARM.labels, level: "warn", st: "slots", f: { n: wrong.n, session: wrong.session }, machine: wrong.machine },
    { key: "unplanned", on: unplanned.length > 0, level: "warn", st: "work", f: { n: unplanned.length, ids: unplanned.slice(0, 50).map(it => it.id) } },
    { key: "asks", on: asking.length > 0, level: asking.length && t - asking[0].since >= ALARM.askRedMin * MIN ? "bad" : "warn", st: "work", f: { n: asking.length, since: asking.length ? asking[0].since : null, sessions: asking.map(s => ({ ...named(s), kind: s.state === "waits" ? "asks" : "refused" })) }, machine: (asking[0] || {}).machine },
    { key: "lost", on: lost.length > 0, level: "warn", st: "work", f: { n: lost.length, sessions: lost.map(named) }, machine: (lost[0] || {}).machine },
    { key: "device", on: shared.length > 0, level: "warn", st: "slots", f: { n: shared.length, name: shared.length ? shared[0].name : null, sessions: shared.length ? shared[0].uses.map(u => ({ title: nameOf(names, u) || u.folder, since: Date.parse(u.last) })) : [] }, machine: (shared[0] || {}).machine },
    // A number kept on an item is not what its tables say (src/kept.js)
    { key: "kept", on: !!(snap.wrong || []).length, level: "warn", st: "backlog", f: { wrong: snap.wrong || [] } },
    // The Board's own rows read today, near its first step or past it (src/reads.js)
    { key: "reads", on: !!reads && reads.rows >= READS.warn * READS.careful, level: reads && reads.mode ? "bad" : "warn", st: "reports", f: { rows: reads ? reads.rows : 0 } },
  ];
  // Since when each is on and who handles it (src/alarms.js)
  const kept = snap.alarms || new Map();
  const alarms = tiles.map(a => { const k = a.on && kept.get(a.key);
    return { ...a, machine: a.on ? a.machine ?? null : null, since: k ? k.on_since : null, taken_by: (k && k.taken_name) || null, taken_client: (k && k.taken_client) || null, note: (k && k.note) || null, note_at: (k && k.note_at) || null }; });

  // ---- what waits for the viewer (src/for-you.js); with none (the timer, a
  // machine's report) there is no lane. A post waits since it was ready
  const posted = fresh.filter(it => state(it) === "review").map(it => ({ id: it.id, at: Math.min(t, (snap.states.get(it.id) || {}).at || it.created) }));
  const duty = me.id ? dutyOf(me, snap.machines, t) : null;
  const lane = me.id && snap.forYou ? forYou({ now: t, me, duty, sources: snap.forYou, holds: holdsNow, items: open, posts: posted, theirs, alarms, notes: snap.notes || [], sessions, trains, prs, machines: snap.machines }) : [];

  // ---- what is in each station now, five rows at most, and every
  // contributor who waits (20 at most)
  const others = outside.filter(p => !theirPrs.has(p.n)).slice(0, 3);
  // Jobs that wait, together by folder and session, in the queue's order
  const whose = j => ({ who: j.who || j.folder || "", session: j.session || "", lane: j.lane || "" });
  const serves = j => ({ kind: j.kind || "", pr: j.pr || null, item: j.item || null });
  const together = (jobs, more = () => ({})) => {
    const groups = new Map();
    for (const j of jobs) {
      const w = whose(j), m = more(j), key = JSON.stringify([w.who, w.session, m]), g = groups.get(key) || { ...w, ...m, n: 0, since: j.since, place: Infinity };
      g.n++; g.since = Math.min(g.since, j.since); g.place = Math.min(g.place, j.place ?? Infinity); g.lane = g.lane || w.lane;
      groups.set(key, g);
    }
    return [...groups.values()].sort((a, b) => (a.place === b.place ? a.since - b.since : a.place - b.place)).map(({ place, ...g }) => g);
  };
  // The same jobs by class, for the open station: how many, the longest wait,
  // and the first few with what each serves
  const classes = CLASSES.map(c => { const jobs = waiting.filter(j => classOf(j) === c); return { class: c, n: jobs.length, since: oldest(jobs, "since"), jobs: together(jobs, serves).slice(0, 4) }; }).filter(c => c.n);
  // The holds in force: jobs that keep their place and do not start before a time
  const holds = waiting.filter(j => j.held_until && Date.parse(j.held_until) > t).map(j => ({ ...whose(j), ...serves(j), what: j.what, until: Date.parse(j.held_until) })).sort((a, b) => a.until - b.until);
  const titles = new Map([...(gh ? gh.merged : []), ...prs].map(p => [p.n, p.title]));
  const pick = (it, more = {}) => ({ id: it.id, title: it.title, ...more });
  const rows = {
    reports: open.slice().sort((a, b) => b.created - a.created).slice(0, 5).map(it => pick(it, { at: it.created })),
    triage: fresh.slice().sort((a, b) => a.created - b.created).slice(0, 5).map(it => pick(it, { at: it.created })),
    backlog: free.slice().sort((a, b) => (b.kind === "bug") - (a.kind === "bug") || b.votes - a.votes).slice(0, 5).map(it => pick(it, { kind: it.kind, votes: it.votes })),
    work: work.filter(it => it.stage === "claimed" || it.stage === "none").sort((a, b) => (a.act || 0) - (b.act || 0)).slice(0, 5).map(it => pick(it, { at: it.act || it.updated })),
    prs: [...theirs.slice(0, 20), ...others.map(p => ({ pr: p.n, title: p.title, author: p.author })),
      ...conflict.filter(p => !theirPrs.has(p.n) && !others.includes(p)).slice(0, 2).map(p => ({ pr: p.n, title: p.title, conflict: true }))],
    slots: [...running.map(r => ({ ...whose(r), ...serves(r), what: r.what, slots: r.slots || 1, since: r.since })), ...together(waiting).slice(0, 4)],
    train: [...trains.slice(0, 12).map(r => ({ what: r.what, prs: r.prs || [], pulls: (r.prs || []).map(n => ({ n, title: titles.get(n) || "" })), since: r.since, state: r.state, session: r.session || "", lane: r.lane || "", held: r.held_by || null,
      ...(r.stage ? { stage: r.stage } : {}), ...endOf(r, t) })), ...flaky.slice(0, 3).map(f => ({ check: f.check, n: f.n }))],
    main: gh ? gh.merged.slice(0, 5).map(p => ({ pr: p.n, title: p.title, at: p.merged })) : [],
    tests: cardList.slice(0, 5).map(c => ({ card: c.name, at: c.at })),
    testers: asked.slice().sort((a, b) => (a.askedAt || 0) - (b.askedAt || 0)).slice(0, 5).map(it => pick(it, { at: it.askedAt })),
    release: rel.filter(it => it.stage !== "merged" && it.stage !== "ready").sort((a, b) => order(a.stage) - order(b.stage)).slice(0, 5).map(it => pick(it, { stage: it.stage })),
  };

  // ---- the log: the Board's last steps and the last merges, newest first
  const log = [...snap.events.map(e => ({ t: e.t, id: e.id, text: e.text })), ...(gh ? gh.merged.slice(0, 8).map(p => ({ t: p.merged, pr: p.n })) : [])].sort((a, b) => b.t - a.t).slice(0, 10);

  return { now: t, version, final: snap.final, stations, by, held: stations.find(s => s.lamp === "bad") || null, warned: stations.some(s => s.lamp === "warn"), forYou: lane, duty,
    autoN: stations.filter(s => s.mode === "auto").length, alarms, rows, unplanned: unplanned.slice(0, 50).map(it => ({ id: it.id, title: it.title, kind: it.kind })), sessions, names, classes, holds, unlisted: waitN - waiting.length, contributors: theirs, first: firstWork(items, version, prs), notes: (snap.notes || []).map(n => ({ ...n, st: (tiles.find(a => a.key === n.key) || {}).st })),
    top: { posts, merges: gh ? merges : null, rel: rel.map(it => ({ id: it.id, stage: it.stage })), done: relDone },
    machines: snap.machines, gates, log, reads, sources: { github: gh ? { at: gh.at, failed: !!gh.failed } : null } };
}

const OPEN = "('new', 'accepted', 'progress', 'ready')";
// What counts as a post of a day: what a person posted themself, on the
// Board or with Zyper's forms on Discord (those carry no address of an
// original). Not what a maintainer moved here from Discord, GitHub, the
// release notes or the tracker, posted for someone, or made from a pull
// request: on a day of such work those were ten times the players' posts
const POSTED = "r.status NOT IN ('draft', 'hidden') AND (r.origin_provider IS NULL OR (r.origin_provider = 'discord' AND r.origin_url IS NULL))";

// ---- the Board's own tables, kept as one value. Reading them is thousands of
// rows, for a page that is read each minute and more, and D1 counts each row.
// changes has two counts that go up with every write to them (triggers,
// migrations/0038 and 0043): what visitors' pages show too, and what only the
// line reads. A reader compares their sum and reads the tables only when it is another.
//
// The value has only what the database holds, with its times: whatever
// depends on the time now (a day's posts, ZyperBot's day, where a new post is,
// every age) is worked out as it is shown. It has nothing of one viewer: their
// drafts and name are added by snapshot(). It does have what only maintainers
// see (New posts, Urgent), so this file is the only one that reads it, and
// each way in is a maintainer's: the page and its stamp, the MCP's tool, and
// the timer's and a report's own answer.
const BOARD = "control_room_board", BOARD_FORM = 4;
const ITEM = "r.id, r.kind, r.title, r.status, r.handheld, r.planned_for, r.asked, r.asked_at, r.needs_design, r.urgent, r.created_at, r.updated_at, r.votes_n";
async function readBoard(env, t) {
  const db = env.DB, all = async (sql, ...b) => (await db.prepare(sql).bind(...b).all()).results,
    // The last seven days of any zone begin after this
    from = t - 8 * DAY;
  const [reqs, claims, links, made, tickets, reviews, tries, sent, fresh, reports, events, planned] = await Promise.all([
    // The released ones by their own index, which is empty but for a release's day
    all(`SELECT ${ITEM} FROM requests r WHERE r.status IN ${OPEN} UNION ALL SELECT ${ITEM} FROM requests r INDEXED BY requests_out
      WHERE r.status = 'released' AND r.planned_for IS NOT NULL AND r.released_in IS NULL`),
    all("SELECT cp.request_id, cp.person_id, c.last_activity FROM claim_people cp JOIN claims c ON c.request_id = cp.request_id"),
    // All of them, once: fewer rows than the open items' own, found item by item
    all("SELECT number, request_id, rel, state FROM prs ORDER BY number, request_id"),
    all(`SELECT r.id, r.created_at AS at, r.kind, r.handheld FROM requests r WHERE r.created_at >= ? AND ${POSTED}`, from),
    // Which of them came from a handheld: the tickets once, not one for each post
    all("SELECT request_id AS id FROM tickets WHERE request_id IS NOT NULL"),
    all("SELECT created_at AS at, acted_at IS NOT NULL AND undone_at IS NULL AS acted, undone_at IS NOT NULL AS undone FROM bot_reviews WHERE created_at > ?", from),
    all("SELECT created_at AS at FROM bot_tries WHERE created_at > ?", from),
    db.prepare("SELECT COUNT(*) AS n FROM bot_sent").first(),
    reviewRows(env),
    db.prepare("SELECT COUNT(*) AS n FROM reports WHERE sent_at IS NOT NULL AND logs_ok = 0 AND checked = 0").first(),
    all("SELECT e.created_at AS t, e.request_id AS id, e.text FROM events e JOIN requests r ON r.id = e.request_id WHERE r.status NOT IN ('hidden', 'draft', 'new') ORDER BY e.created_at DESC, e.id DESC LIMIT 10"),
    plannedVersions(db),
  ]);
  const who = new Map(), prs = new Map(), asked = new Set(tickets.map(x => x.id)), posts = made.map(({ id, ...p }) => ({ ...p, ticket: asked.has(id) }));
  for (const c of claims) { const x = who.get(c.request_id) || { who: [], act: c.last_activity }; x.who.push(c.person_id); who.set(c.request_id, x); }
  for (const p of links) { const x = prs.get(p.request_id) || []; x.push({ n: p.number, rel: p.rel, state: p.state }); prs.set(p.request_id, x); }
  const items = reqs.map(r => { const c = who.get(r.id) || { who: [], act: null };
    return { id: r.id, kind: r.kind, title: r.title, status: r.status, hh: r.handheld || "Every handheld", plan: r.planned_for || null, asked: !!r.asked, askedAt: r.asked_at || null,
      design: !!r.needs_design, urgent: !!r.urgent, created: r.created_at, updated: r.updated_at, votes: r.votes_n, who: c.who, act: c.act, prs: prs.get(r.id) || [] }; });
  return { items, linked: [...new Set(links.filter(p => p.state === "open" || p.state === "draft").map(p => p.number))], posts, reviews, tries: tries.map(x => x.at), sent: sent.n, fresh, reports: reports.n, events, planned };
}
// old: how old it may be when a table changed since, for a caller that looks
// each few minutes anyway
async function keptBoard(env, t, old = 0) {
  const r = await env.DB.prepare("SELECT (SELECT SUM(n) FROM changes) AS n, (SELECT value FROM settings WHERE key = ?) AS value").bind(BOARD).first();
  let kept = null;
  try { kept = JSON.parse(r.value); } catch {}
  if (kept && kept.form === BOARD_FORM && (kept.n === r.n || (t >= kept.at && t - kept.at < old))) return kept.board;
  // The count is from before the read: a write that comes meanwhile makes the next reader read again
  const board = await readBoard(env, t);
  await putSetting(env.DB, BOARD, JSON.stringify({ form: BOARD_FORM, n: r.n, at: t, board }));
  return board;
}

// The three sources, read once
export async function snapshot(env, person, t = now(), old = 0, asKept = false) {
  const db = env.DB;
  const [board, sets, drafts, final, gh, machines, alarms, notes, waiting, holds] = await Promise.all([
    keptBoard(env, t, old),
    db.prepare("SELECT key, value FROM settings WHERE key IN ('zyperbot_stopped', 'zyperbot_person', 'kept_checked', ?)").bind(dayKey(t)).all(),
    // With no viewer (the timer, a machine's report): the most that wait for
    // one maintainer, so an alarm that any of them sees is on
    person ? null
      : db.prepare(`SELECT COALESCE(MAX(n), 0) AS n FROM (SELECT (SELECT COUNT(*) FROM mcp_drafts d WHERE d.person_id = i.person_id AND d.status = 'waiting') AS n
          FROM role_cache rc JOIN identities i ON i.provider = 'github' AND i.provider_id = rc.github_id WHERE rc.role = 'maint')`).first(),
    newestFinal(env),
    githubState(env, t, asKept),
    machinesNow(env, t),
    openAlarms(db),
    // Shown on the page only: an answer with no viewer has none
    person ? alarmNotes(db, t) : [],
    person ? forYouSources(env, person, t) : null,
    // Not in the kept part: a few rows, and with no viewer too, for the alarm
    allHolds(db),
  ]);
  const set = Object.fromEntries(sets.results.map(x => [x.key, x.value])), { daily, max } = conf(env), key = await isOn(env);
  const after = (list, ms) => list.filter(x => (x.at ?? x) > t - ms), week = after(board.reviews, 7 * DAY);
  const used = after(board.reviews, DAY).length + after(board.tries, DAY).length + board.sent, stopped = !!set.zyperbot_stopped || !key;
  const states = statesOf(board.fresh, { on: !stopped && used < daily, bot: Number(set.zyperbot_person) || 0, max, t });
  const lastDay = after(board.posts, DAY), sum = k => week.reduce((a, x) => a + (x[k] ? 1 : 0), 0);
  return { now: t, viewer: person ? { id: person.id, name: person.name, login: person.github || null } : {}, items: board.items, states, linked: new Set(board.linked),
    bot: { day: used, cap: daily, stopped, week: week.length, acted: sum("acted"), undone: sum("undone") },
    drafts: waiting ? waiting.drafts.length : drafts.n, forYou: waiting, reports: board.reports, posts: board.posts, lastDay: { bugs: lastDay.filter(x => x.kind === "bug").length, ideas: lastDay.filter(x => x.kind === "idea").length, tickets: lastDay.filter(x => x.ticket).length },
    planned: board.planned, final, gh, machines, events: board.events, alarms, notes, holds, wrong: wrongIn(set.kept_checked), reads: readsNow(env, set[dayKey(t)], t) };
}

// A short string that changes when what the page shows can have changed. An
// open page asks for it each 15 seconds, so it is a few rows: the count of
// changes in the Board's own tables (the drafts are in it), the newest
// alarm and note, how many alarms are on, the last step of this viewer's decisions, what anyone said Not yet to, each machine's last report and which are silent now
export async function stamp(env, person, t = now()) {
  const [r, machines] = await Promise.all([
    env.DB.prepare(`SELECT (SELECT SUM(n) FROM changes) AS c, (SELECT MAX(id) FROM alarms) AS a,
      (SELECT COUNT(*) FROM alarms WHERE off_at IS NULL) AS o, (SELECT MAX(id) FROM alarm_notes) AS n,
      (SELECT MAX(id) FROM decision_steps WHERE person_id = ?1) AS s,
      (SELECT MAX(id) FROM pull_holds) AS h`).bind(person.id).first(),
    env.DB.prepare("SELECT id, seen_at FROM machines ORDER BY id").all()]);
  return [r.c, r.a, r.o, r.n, r.s, r.h, ...machines.results.map(m => `${m.id}:${m.seen_at || 0}${m.seen_at && t - m.seen_at > SILENT_MS ? "s" : ""}`)].map(v => v ?? 0).join(".");
}
// The whole one: the Board's part and GitHub's. The page takes the first
// before it reads and the second after, since its own read can be the new one
// The viewer's zone is in it: the page's days are another zone's when it changes
export const wholeStamp = async (env, person, t = now(), board = stamp(env, person, t)) => `${await board}|${await githubMark(env, t)}|${zone()}`;

export const controlRoomData = async (env, person, t = now(), asKept = false, zone = "UTC") => line(await snapshot(env, person, t, 0, asKept), zone);

const KEPT = "control_room_alarms", KEPT_MS = 5 * MIN, KEPT_LEAST_MS = MIN;
// The alarms as they are now, with no viewer, and what changed written down;
// and the work that goes first, from the same read of the line. The answer,
// { alarms, queue }, is kept with its time, for the reports that come soon
// after
export async function recordAlarms(env, t = now(), old = 0) {
  const snap = await snapshot(env, null, t, old), room = line(snap);
  await writeAlarms(env.DB, room.alarms, snap.alarms, t);
  const open = await openAlarms(env.DB);
  const alarms = room.alarms.map(a => { const k = open.get(a.key); return { key: a.key, level: a.level, on: !!k, since: k ? k.on_since : null, taken_client: (k && k.taken_client) || null }; });
  const answer = { at: t, alarms, queue: { first: room.first } };
  await putSetting(env.DB, KEPT, JSON.stringify(answer));
  return answer;
}
// The alarms and the work that goes first, for a machine's report. A report
// comes each minute from each machine, day and night, and the line asks
// GitHub when its read is old. So reports read it once in 5 minutes for the
// whole Board, and get the kept answer in between. The first report after that moves the time in one statement, so of two that come
// together one reads. When GitHub told of a change that can move an alarm
// since then (CHANGED in src/github.js), the next report after a minute reads.
// With no answer kept yet, its alarms are null.
export async function alarmsForReport(env, t = now()) {
  const mine = await env.DB.prepare(`INSERT INTO settings (key, value) VALUES (?1, json_object('at', ?2, 'alarms', NULL))
    ON CONFLICT(key) DO UPDATE SET value = json_set(value, '$.at', ?2) WHERE json_extract(value, '$.at') <= ?3
      OR (json_extract(value, '$.at') <= ?4 AND json_extract(value, '$.at') < (SELECT json_extract(value, '$.alarms') FROM settings WHERE key = ?5)) RETURNING key`).bind(KEPT, t, t - KEPT_MS, t - KEPT_LEAST_MS, CHANGED).first();
  // It is of the last 5 minutes at most either way, so a page's read of the
  // tables in that time is as good as its own
  return mine ? recordAlarms(env, t, KEPT_MS) : JSON.parse(await getSetting(env.DB, KEPT));
}
