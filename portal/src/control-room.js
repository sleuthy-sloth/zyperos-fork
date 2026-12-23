// The Control Room: the whole line from a player's report to a release, as
// eleven stations, for maintainers. Each station has a number against a
// limit, a lamp, and a mode: Auto (it runs alone), Assist (a tool does it
// and a person says yes) or Manual (a person does it). The goal is that
// ZyperOS runs alone; this is where that shows.
//
// Three sources: the Board's own rows, GitHub in one kept read
// (src/github.js) and what each maintainer's machine reports
// (src/machines.js). snapshot() reads them; line() is pure and turns one
// snapshot into stations, alarms and rows. A source that gave nothing leaves
// its stations with no number and a lamp that is off: no number is made up.
// The words are the page's (src/pages/control-room.js).
import { now, getSetting, putSetting, VOTES } from "./db.js";
import { reviewStates, conf, used, isOn } from "./zyperbot-queue.js";
import { plannedVersions, newestFinal, cmpVersion } from "./plans.js";
import { githubState } from "./github.js";
import { machinesNow } from "./machines.js";
import { openAlarms, alarmNotes, writeAlarms } from "./alarms.js";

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
// needs our approval, that turns their alarm red; labels: jobs of one session)
export const ALARM = { queue: 20, queueWarn: 8, trainMin: 120, gates: 3, conflicts: 5, contributors: 1, contributorHours: 24, approveHours: 1, labels: 3, review: 8, flaky: 5, askDays: 7, diskGb: 80, triageWarn: 12 };
export const STAGES = ["none", "claimed", "draft", "review", "train", "merged", "ready"];

// Where an item is on its way. The local train is the gate here, so an open
// pull request in a train is a stage of its own.
export function stageOf(it, trainPrs) {
  if (it.status === "ready") return "ready";
  // Live already (a site or Discord item is, at its merge): done for its version
  if (it.status === "released") return "merged";
  const fixes = it.prs.filter(p => p.rel === "fixes");
  if (fixes.length && fixes.every(p => p.state === "merged")) return "merged";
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

export function line(snap) {
  const t = snap.now, gh = snap.gh || null, me = snap.viewer || {};
  // ---- the machines that report now
  const live = snap.machines.filter(m => !m.silent && m.state);
  const lanes = kind => live.flatMap(m => m.state.lanes.filter(l => l.kind === kind));
  const build = lanes("build"), rails = lanes("train");
  const waiting = build.flatMap(l => l.waiting), running = build.flatMap(l => l.running);
  const waitN = build.reduce((a, l) => a + (l.waiting_total ?? l.waiting.length), 0);
  const busy = running.reduce((a, r) => a + (r.slots || 1), 0), slotsTotal = build.reduce((a, l) => a + (l.slots || 0), 0);
  const trains = rails.flatMap(l => [...l.running.map(r => ({ ...r, state: "running" })), ...l.waiting.map(r => ({ ...r, state: "waiting" }))]);
  const trainPrs = new Set(trains.flatMap(r => r.prs || []));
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
  const posts = snap.posts, postsNow = posts.length ? posts.at(-1).n : 0;
  const bot = snap.bot;

  // ---- GitHub
  const prs = gh ? gh.open : [], outside = prs.filter(p => p.outside && !p.draft), conflict = prs.filter(p => p.mergeable === "CONFLICTING");
  // What contributors wait for from us (waitsOf in src/github.js), the oldest wait first
  const theirs = prs.flatMap(p => (p.waits || []).map(w => ({ pr: p.n, title: p.title, author: p.author, waits_for: w.what, since: w.since }))).sort((a, b) => a.since - b.since);
  const theirPrs = new Set(theirs.map(w => w.pr)), theirN = what => theirs.filter(w => w.waits_for === what).length, hours = at => (t - at) / 3600000;
  const theirsLate = theirs.some(w => hours(w.since) >= (w.waits_for === "run" ? ALARM.approveHours : ALARM.contributorHours));
  const red = prs.filter(p => p.ci === "red").length, drafts = prs.filter(p => p.draft).length;
  const merges = gh ? gh.days : [], mergesNow = merges.length ? merges.at(-1).n : 0;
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
      f: { avg: avg3(posts), bugs: snap.today.bugs, ideas: snap.today.ideas, trend: posts.slice(-5).map(p => p.n), top: snap.today.top, tickets: snap.today.tickets } },
    triage: { n: fresh.length, lamp: fresh.length >= SPEC.triage.limit ? "bad" : fresh.length >= ALARM.triageWarn ? "warn" : "ok", hands: ready,
      f: { day: bot.day, cap: bot.cap, ready, withBot, onReporter, acted: bot.acted, week: bot.week, undone: bot.undone, left: Math.max(0, bot.cap - bot.day), oldNew, drafts: snap.drafts } },
    backlog: { n: free.length, lamp: "ok",
      f: { bugs: free.filter(it => it.kind === "bug").length, ideas: free.filter(it => it.kind === "idea").length, planned: version ? relN("none") : null, version,
        design: free.filter(it => it.design).length, votes: free.length ? Math.max(...free.map(it => it.votes)) : null, top: most(free.map(it => it.hh)) } },
    work: { n: work.length, lamp: "ok",
      f: { nopr: workN("claimed") + workN("none"), draft: workN("draft"), review: workN("review"), train: workN("train"), merged: workN("merged"),
        today: work.filter(it => it.act && t - it.act < DAY).length, quiet: work.filter(it => it.act && t - it.act >= 5 * DAY).length, changed: changed.length ? changed.reduce((a, b) => a + b, 0) : null } },
    prs: gh ? { n: prs.length, lamp: conflict.length >= ALARM.conflicts ? "warn" : "ok", hands: theirPrs.size,
      f: { drafts, conflicts: conflict.length, outside: theirPrs.size, mine: conflict.filter(p => me.login && p.author === me.login).length, train: rails.length ? trainPrs.size : null,
        noItem: prs.filter(p => !snap.linked.has(p.n)).length, oldest: oldest(prs, "created") } } : { n: null, lamp: "off", f: {} },
    slots: build.length ? { n: waitN, lamp: waitN >= ALARM.queue ? "bad" : waitN >= ALARM.queueWarn ? "warn" : "ok",
      f: { busy, total: slotsTotal, oldJob, all: waiting.filter(j => j.slots > 1).length, late: waiting.filter(j => (t - j.since) / MIN >= 120).length, noname: waiting.filter(j => !j.who && !j.folder).length, disk } } : { n: null, lamp: "off", f: {} },
    train: rails.length ? { n: trainPrs.size, lamp: mins > ALARM.trainMin || failRun >= ALARM.gates ? "bad" : "ok", lvl: mins / SPEC.train.limit,
      f: { trains: trains.length, held: oldTrain, failRun, pass: gates.filter(g => g.ok).length, gates: gates.length, flaky: flaky[0] || null,
        list: trains.map(r => ({ what: r.what, prs: (r.prs || []).length, since: r.since, state: r.state })) } } : { n: null, lamp: "off", f: {} },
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

  // ---- the alarms: fourteen fixed tiles, each on at its own line. machine is
  // the one whose report lights it; the Board's and GitHub's have none
  const from = f => (live.find(f) || {}).id ?? null;
  const waits = m => m.state.lanes.filter(l => l.kind === "build").reduce((a, l) => a + (l.waiting_total ?? l.waiting.length), 0), most1 = Math.max(0, ...live.map(waits));
  // The session with the most jobs whose declared kind failed the queue's
  // check. Counted in the build lanes only: a train's job is in both
  const wrong = live.flatMap(m => { const n = new Map(); for (const l of m.state.lanes) if (l.kind === "build") for (const j of [...l.running, ...l.waiting]) if (j.kind_refused && j.session) n.set(j.session, (n.get(j.session) || 0) + 1);
    return [...n].map(([session, n]) => ({ machine: m.id, session, n })); }).sort((a, b) => b.n - a.n)[0] || { n: 0 };
  // Work with no version is in no release's count and on no version's page
  const unplanned = work.filter(it => !it.plan).sort((a, b) => a.id - b.id);
  const tiles = [
    { key: "queue", on: waitN >= ALARM.queue, level: "bad", st: "slots", f: { n: waitN }, machine: from(m => waits(m) === most1) },
    { key: "held", on: mins > ALARM.trainMin, level: "bad", st: "train", f: { since: oldTrain }, machine: from(m => m.state.lanes.some(l => l.kind === "train" && l.waiting.some(r => r.since === oldTrain))) },
    { key: "gates", on: failRun >= ALARM.gates, level: "bad", st: "train", f: { n: failRun }, machine: from(m => (m.state.gates || []).some(g => g === gates.at(-1))) },
    { key: "checks", on: !!gh && red * 2 > prs.length, level: "warn", st: "main", f: { red, open: prs.length } },
    { key: "conflicts", on: conflict.length >= ALARM.conflicts, level: "warn", st: "prs", f: { n: conflict.length } },
    { key: "contributors", on: theirs.length >= ALARM.contributors, level: theirsLate ? "bad" : "warn", st: "prs", f: { runs: theirN("run"), reviews: theirN("review"), answers: theirN("answer"), since: theirs.length ? theirs[0].since : null } },
    { key: "review", on: ready + snap.drafts >= ALARM.review, level: "warn", st: "triage", f: { ready, drafts: snap.drafts } },
    { key: "flaky", on: !!flaky[0] && flaky[0].n >= ALARM.flaky, level: "warn", st: "train", f: flaky[0] || {}, machine: from(m => (m.state.flaky || []).some(f => f.check === flaky[0].check)) },
    { key: "bot", on: bot.stopped || bot.day >= bot.cap, level: "bad", st: "triage", f: {} },
    { key: "reporter", on: !!oldAsk && (t - oldAsk) / DAY >= ALARM.askDays, level: "warn", st: "testers", f: { since: oldAsk } },
    { key: "disk", on: disk != null && disk < ALARM.diskGb, level: "bad", st: "slots", f: { gb: disk }, machine: from(m => (m.state.gauges || {}).disk_free_gb === disk) },
    { key: "machine", on: silent.length > 0, level: "bad", st: "slots", f: silent.length ? { name: silent[0].name, seen: silent[0].seen_at } : {}, machine: silent.length ? silent[0].id : null },
    { key: "label", on: wrong.n >= ALARM.labels, level: "warn", st: "slots", f: { n: wrong.n, session: wrong.session }, machine: wrong.machine },
    { key: "unplanned", on: unplanned.length > 0, level: "warn", st: "work", f: { n: unplanned.length, ids: unplanned.slice(0, 50).map(it => it.id) } },
  ];
  // Since when each is on and who handles it (src/alarms.js)
  const kept = snap.alarms || new Map();
  const alarms = tiles.map(a => { const k = a.on && kept.get(a.key);
    return { ...a, machine: a.on ? a.machine ?? null : null, since: k ? k.on_since : null, taken_by: (k && k.taken_name) || null, taken_client: (k && k.taken_client) || null, note: (k && k.note) || null }; });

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
  const pick = (it, more = {}) => ({ id: it.id, title: it.title, ...more });
  const rows = {
    reports: open.slice().sort((a, b) => b.created - a.created).slice(0, 5).map(it => pick(it, { at: it.created })),
    triage: fresh.slice().sort((a, b) => a.created - b.created).slice(0, 5).map(it => pick(it, { at: it.created })),
    backlog: free.slice().sort((a, b) => (b.kind === "bug") - (a.kind === "bug") || b.votes - a.votes).slice(0, 5).map(it => pick(it, { kind: it.kind, votes: it.votes })),
    work: work.filter(it => it.stage === "claimed" || it.stage === "none").sort((a, b) => (a.act || 0) - (b.act || 0)).slice(0, 5).map(it => pick(it, { at: it.act || it.updated })),
    prs: [...theirs.slice(0, 20), ...others.map(p => ({ pr: p.n, title: p.title, author: p.author })),
      ...conflict.filter(p => !theirPrs.has(p.n) && !others.includes(p)).slice(0, 2).map(p => ({ pr: p.n, title: p.title, conflict: true }))],
    slots: [...running.map(r => ({ ...whose(r), ...serves(r), what: r.what, slots: r.slots || 1, since: r.since })), ...together(waiting).slice(0, 4)],
    train: [...trains.slice(0, 4).map(r => ({ what: r.what, prs: r.prs || [], since: r.since, state: r.state, session: r.session || "", lane: r.lane || "", held: r.held_by || null })), ...flaky.slice(0, 3).map(f => ({ check: f.check, n: f.n }))],
    main: gh ? gh.merged.slice(0, 5).map(p => ({ pr: p.n, title: p.title, at: p.merged })) : [],
    tests: cardList.slice(0, 5).map(c => ({ card: c.name, at: c.at })),
    testers: asked.slice().sort((a, b) => (a.askedAt || 0) - (b.askedAt || 0)).slice(0, 5).map(it => pick(it, { at: it.askedAt })),
    release: rel.filter(it => it.stage !== "merged" && it.stage !== "ready").sort((a, b) => order(a.stage) - order(b.stage)).slice(0, 5).map(it => pick(it, { stage: it.stage })),
  };

  // ---- the log: the Board's last steps and the last merges, newest first
  const log = [...snap.events.map(e => ({ t: e.t, id: e.id, text: e.text })), ...(gh ? gh.merged.slice(0, 8).map(p => ({ t: p.merged, pr: p.n })) : [])].sort((a, b) => b.t - a.t).slice(0, 10);

  return { now: t, version, final: snap.final, stations, by, held: stations.find(s => s.lamp === "bad") || null, warned: stations.some(s => s.lamp === "warn"),
    autoN: stations.filter(s => s.mode === "auto").length, alarms, rows, unplanned: unplanned.slice(0, 50).map(it => ({ id: it.id, title: it.title, kind: it.kind })), classes, holds, unlisted: waitN - waiting.length, contributors: theirs, first: firstWork(items, version, prs), notes: (snap.notes || []).map(n => ({ ...n, st: (tiles.find(a => a.key === n.key) || {}).st })),
    top: { posts, merges: gh ? merges : null, rel: rel.map(it => ({ id: it.id, stage: it.stage })), done: relDone },
    machines: snap.machines, gates, log, sources: { github: gh ? { at: gh.at, failed: !!gh.failed } : null } };
}

const OPEN = "('new', 'accepted', 'progress', 'ready')";
// What counts as a post of a day: what a person posted themself, on the
// Board or with Zyper's forms on Discord (those carry no address of an
// original). Not what a maintainer moved here from Discord, GitHub, the
// release notes or the tracker, posted for someone, or made from a pull
// request: on a day of such work those were ten times the players' posts
const POSTED = "r.status NOT IN ('draft', 'hidden') AND (r.origin_provider IS NULL OR (r.origin_provider = 'discord' AND r.origin_url IS NULL))";

// The three sources, read once
export async function snapshot(env, person, t = now()) {
  const db = env.DB, all = async (sql, ...b) => (await db.prepare(sql).bind(...b).all()).results;
  const day0 = Math.floor(t / DAY) - 6;
  const [reqs, claims, links, linked, perDay, today, week, stopped, day, states, drafts, reports, events, planned, final, gh, machines, alarms, notes] = await Promise.all([
    all(`SELECT r.id, r.kind, r.title, r.status, r.handheld, r.planned_for, r.asked, r.asked_at, r.needs_design, r.urgent, r.created_at, r.updated_at, ${VOTES} AS votes
      FROM requests r WHERE r.status IN ${OPEN} OR (r.status = 'released' AND r.planned_for IS NOT NULL AND r.released_in IS NULL)`),
    all("SELECT cp.request_id, cp.person_id, c.last_activity, c.warned FROM claim_people cp JOIN claims c ON c.request_id = cp.request_id"),
    all(`SELECT number, request_id, rel, state FROM prs WHERE request_id IN (SELECT id FROM requests WHERE status IN ${OPEN})`),
    all("SELECT DISTINCT number FROM prs WHERE state IN ('open', 'draft')"),
    all(`SELECT CAST(r.created_at / ${DAY} AS INTEGER) AS d, COUNT(*) AS n FROM requests r WHERE r.created_at >= ? AND ${POSTED} GROUP BY d`, day0 * DAY),
    all(`SELECT r.kind, r.handheld, EXISTS (SELECT 1 FROM tickets k WHERE k.request_id = r.id) AS ticket FROM requests r WHERE r.created_at > ? AND ${POSTED}`, t - DAY),
    db.prepare("SELECT COUNT(*) AS n, COALESCE(SUM(acted_at IS NOT NULL AND undone_at IS NULL), 0) AS acted, COALESCE(SUM(undone_at IS NOT NULL), 0) AS undone FROM bot_reviews WHERE created_at > ?").bind(t - 7 * DAY).first(),
    getSetting(db, "zyperbot_stopped"),
    used(env),
    reviewStates(env),
    // With no viewer (the timer, a machine's report): the most that wait for
    // one maintainer, so an alarm that any of them sees is on
    person ? db.prepare("SELECT COUNT(*) AS n FROM mcp_drafts WHERE person_id = ? AND status = 'waiting'").bind(person.id).first()
      : db.prepare(`SELECT COALESCE(MAX(n), 0) AS n FROM (SELECT COUNT(*) AS n FROM mcp_drafts d WHERE d.status = 'waiting' AND EXISTS (SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id
          WHERE i.person_id = d.person_id AND i.provider = 'github' AND rc.role = 'maint') GROUP BY d.person_id)`).first(),
    db.prepare("SELECT COUNT(*) AS n FROM reports WHERE sent_at IS NOT NULL AND logs_ok = 0 AND checked = 0").first(),
    all("SELECT e.created_at AS t, e.request_id AS id, e.text FROM events e JOIN requests r ON r.id = e.request_id WHERE r.status NOT IN ('hidden', 'draft', 'new') ORDER BY e.created_at DESC, e.id DESC LIMIT 10"),
    plannedVersions(db),
    newestFinal(env),
    githubState(env, t),
    machinesNow(env, t),
    openAlarms(db),
    alarmNotes(db, t),
  ]);
  const who = new Map(), prs = new Map();
  for (const c of claims) { const x = who.get(c.request_id) || { who: [], act: c.last_activity, warned: !!c.warned }; x.who.push(c.person_id); who.set(c.request_id, x); }
  for (const p of links) { const x = prs.get(p.request_id) || []; x.push({ n: p.number, rel: p.rel, state: p.state }); prs.set(p.request_id, x); }
  const items = reqs.map(r => { const c = who.get(r.id) || { who: [], act: null, warned: false };
    return { id: r.id, kind: r.kind, title: r.title, status: r.status, hh: r.handheld || "Every handheld", plan: r.planned_for || null, asked: !!r.asked, askedAt: r.asked_at || null,
      design: !!r.needs_design, urgent: !!r.urgent, created: r.created_at, updated: r.updated_at, votes: r.votes, who: c.who, act: c.act, warned: c.warned, prs: prs.get(r.id) || [] }; });
  const byDay = new Map(perDay.map(x => [x.d, x.n]));
  const posts = Array.from({ length: 7 }, (_, i) => ({ d: new Date((day0 + i) * DAY).toISOString().slice(0, 10), n: byDay.get(day0 + i) || 0 }));
  const top = most(today.map(x => x.handheld || "Every handheld"));
  return { now: t, viewer: person ? { id: person.id, login: person.github || null } : {}, items, states, linked: new Set(linked.map(x => x.number)),
    bot: { day, cap: conf(env).daily, stopped: !!stopped || !(await isOn(env)), week: week.n, acted: week.acted, undone: week.undone },
    drafts: drafts.n, reports: reports.n, posts, today: { bugs: today.filter(x => x.kind === "bug").length, ideas: today.filter(x => x.kind === "idea").length, top, tickets: today.filter(x => x.ticket).length },
    planned, final, gh, machines, events, alarms, notes };
}

export const controlRoomData = async (env, person, t = now()) => line(await snapshot(env, person, t));

const KEPT = "control_room_alarms", KEPT_MS = 5 * MIN;
// The alarms as they are now, with no viewer, and what changed written down;
// and the work that goes first, from the same read of the line. The answer,
// { alarms, queue }, is kept with its time, for the reports that come soon
// after
export async function recordAlarms(env, t = now()) {
  const snap = await snapshot(env, null, t), room = line(snap);
  await writeAlarms(env.DB, room.alarms, snap.alarms, t);
  const open = await openAlarms(env.DB);
  const alarms = room.alarms.map(a => { const k = open.get(a.key); return { key: a.key, level: a.level, on: !!k, since: k ? k.on_since : null, taken_client: (k && k.taken_client) || null }; });
  const answer = { at: t, alarms, queue: { first: room.first } };
  await putSetting(env.DB, KEPT, JSON.stringify(answer));
  return answer;
}
// The alarms and the work that goes first, for a machine's report. A report comes each minute from each
// machine, and the line is a read of every open item with its votes, claims
// and pull requests: at each report it would add millions of rows a day to a
// database that reads 3.9 million now. So reports read the line once in 5
// minutes for the whole Board, and get the kept answer in between. The first
// report after that moves the time in one statement, so of two that come
// together one reads. With no answer kept yet, its alarms are null.
export async function alarmsForReport(env, t = now()) {
  const mine = await env.DB.prepare(`INSERT INTO settings (key, value) VALUES (?1, json_object('at', ?2, 'alarms', NULL))
    ON CONFLICT(key) DO UPDATE SET value = json_set(value, '$.at', ?2) WHERE json_extract(value, '$.at') <= ?3 RETURNING key`).bind(KEPT, t, t - KEPT_MS).first();
  return mine ? recordAlarms(env, t) : JSON.parse(await getSetting(env.DB, KEPT));
}
