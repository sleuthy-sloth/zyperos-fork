// An item's history: every text change is kept in edits (who, when, via
// what, the old and new text), and stream() mixes it with the steps, files,
// interest and comments in time order, as each viewer may see it.
import { now } from "./db.js";
import { tr } from "./i18n.js";
import { urgentMarks } from "./urgent.js";

// One text change, as a statement to run beside the change itself
export const editRow = (db, { requestId, commentId = null, field, old, neu, personId = null, via = null, kind = "edit" }) =>
  db.prepare("INSERT INTO edits (request_id, comment_id, field, old, new, person_id, via, kind, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)")
    .bind(requestId, commentId, field, String(old ?? ""), String(neu ?? ""), personId, via, kind, now());

// Translations made before edits existed (migrations/0026_edits.sql runs the same)
export const BACKFILL_SQL = [
  `INSERT INTO edits (request_id, field, old, new, via, kind, created_at)
     SELECT id, 'title', orig_title, title, 'Workers AI', 'translate', MAX(created_at, updated_at) FROM requests WHERE orig_title IS NOT NULL`,
  `INSERT INTO edits (request_id, field, old, new, via, kind, created_at)
     SELECT id, 'body', orig_body, COALESCE(body, ''), 'Workers AI', 'translate', MAX(created_at, updated_at) FROM requests WHERE orig_body IS NOT NULL`,
  `INSERT INTO edits (request_id, comment_id, field, old, new, via, kind, created_at)
     SELECT request_id, id, 'comment', orig_body, body, 'Workers AI', 'translate', created_at FROM comments WHERE orig_body IS NOT NULL`,
];

// "via MCP" for any tool; the stored name is the team's to see
export function viaLabel(via) {
  if (!via) return null;
  return via === "import" || via === "Workers AI" ? via : "MCP";
}

// Words removed (-) and added (+) between two texts, the rest (=). A word
// keeps the line break after it; the common start and end are set aside
// before the comparison, so a long text with a small change costs little
export function wordDiff(a, b) {
  const words = t => (String(t || "").match(/\S+\s*/g) || []).map(w => w.replace(/[ \t]+$/, "").replace(/\s*\n\s*$/, "\n"));
  let x = words(a), y = words(b);
  let pre = 0;
  while (pre < x.length && pre < y.length && x[pre] === y[pre]) pre++;
  let post = 0;
  while (post < x.length - pre && post < y.length - pre && x[x.length - 1 - post] === y[y.length - 1 - post]) post++;
  const head = x.slice(0, pre), tail = x.slice(x.length - post);
  x = x.slice(pre, x.length - post); y = y.slice(pre, y.length - post);
  const out = [];
  const put = (op, w) => {
    const last = out[out.length - 1];
    if (last && last.op === op) last.text += (last.text.endsWith("\n") ? "" : " ") + w; else out.push({ op, text: w });
  };
  for (const w of head) put("=", w);
  if (x.length * y.length > 1e6) { for (const w of x) put("-", w); for (const w of y) put("+", w); }
  else {
    // L[i][j]: the longest common run of x[i..] and y[j..]
    const L = Array.from({ length: x.length + 1 }, () => new Uint16Array(y.length + 1));
    for (let i = x.length - 1; i >= 0; i--) for (let j = y.length - 1; j >= 0; j--)
      L[i][j] = x[i] === y[j] ? L[i + 1][j + 1] + 1 : Math.max(L[i + 1][j], L[i][j + 1]);
    let i = 0, j = 0;
    while (i < x.length && j < y.length) {
      if (x[i] === y[j]) { put("=", x[i]); i++; j++; } else if (L[i + 1][j] >= L[i][j + 1]) put("-", x[i++]); else put("+", y[j++]);
    }
    while (i < x.length) put("-", x[i++]);
    while (j < y.length) put("+", y[j++]);
  }
  for (const w of tail) put("=", w);
  return out;
}

const ORDER = { step: 0, event: 0, urgent: 0, edit: 1, files: 2, interest: 3, comment: 4 };
const edited = f => f === "title" ? tr("edited the title") : f === "body" ? tr("edited the text") : tr("edited a comment");
const added = (kind, n) => kind === "log" ? tr("added {n} log files", { n }) : kind === "picture" ? tr("added {n} pictures", { n }) : tr("added {n} videos", { n });

// The item's history and comments, in time order, as this viewer may see
// them: old text only for its author and the team (and a translation's
// original for everyone until the team edits that field); log names only
// for people who may open logs; the Urgent mark only for maintainers
// (src/urgent.js); nothing from hidden comments
export async function stream(env, r, p, { show = "all" } = {}) {
  const db = env.DB, id = r.id, team = !!(p && p.roles && p.roles.has("mod")), maint = !!(p && p.roles && p.roles.has("maint"));
  const { readsLogs } = await import("./media.js");
  const { langName } = await import("./translate.js");
  const { COUNTS_NOW } = await import("./trust.js");
  const all = (q, ...b) => db.prepare(q).bind(...b).all().then(x => x.results);
  const [evs, eds, files, ints, coms, cpics, logsOk, owner, marks] = await Promise.all([
    all(`SELECT e.id, e.text, e.created_at, e.step, e.via, e.person_id, pe.name FROM events e LEFT JOIN people pe ON pe.id = e.person_id
      WHERE e.request_id = ? ORDER BY e.created_at, e.id`, id),
    all(`SELECT ed.*, pe.name, c.person_id AS c_person, cp.blocked AS c_blocked FROM edits ed LEFT JOIN people pe ON pe.id = ed.person_id
      LEFT JOIN comments c ON c.id = ed.comment_id LEFT JOIN people cp ON cp.id = c.person_id
      WHERE ed.request_id = ? AND (ed.comment_id IS NULL OR (c.hidden = 0 AND cp.blocked = 0)) ORDER BY ed.created_at, ed.id`, id),
    all(`SELECT m.kind, m.name, m.person_id, m.comment_id, m.created_at, pe.name AS who FROM media m LEFT JOIN people pe ON pe.id = m.person_id
      WHERE m.request_id = ? AND m.kind IN ('log', 'picture', 'video') ORDER BY m.created_at, m.slot`, id),
    all(`SELECT i.created_at, pe.name FROM interest i JOIN people pe ON pe.id = i.person_id
      WHERE i.request_id = ? AND pe.blocked = 0 AND pe.deleted_at IS NULL ORDER BY i.created_at`, id),
    all(`SELECT c.id, c.body, c.lang, c.orig_body, c.is_dev, c.created_at, c.person_id, pe.name,
        (SELECT COUNT(*) FROM comment_votes v JOIN people p ON p.id = v.person_id WHERE v.comment_id = c.id AND ${COUNTS_NOW}) AS helpful,
        EXISTS (SELECT 1 FROM comment_votes WHERE comment_id = c.id AND person_id = ?) AS mine
      FROM comments c JOIN people pe ON pe.id = c.person_id
      WHERE c.request_id = ? AND pe.blocked = 0 AND c.hidden = 0 ORDER BY c.created_at, c.id`, p ? p.id : 0, id),
    all("SELECT key, comment_id, type, kind FROM media WHERE request_id = ? AND comment_id IS NOT NULL ORDER BY slot", id),
    readsLogs(env, id, p),
    r.person_id ? db.prepare("SELECT id, blocked FROM people WHERE id = ?").bind(r.person_id).first() : null,
    maint ? urgentMarks(db, id) : [],
  ]);
  const out = [];
  const add = (e, seq) => { e._o = ORDER[e.kind]; e._s = seq; out.push(e); };
  const together = new Map();
  for (const c of coms) add({ kind: "comment", at: c.created_at, who: c.name, text: "", via: null, comment: { ...c, pics: cpics.filter(m => m.comment_id === c.id && m.kind === "comment"), logs: cpics.filter(m => m.comment_id === c.id && m.kind === "log").length } }, c.id);
  if (show !== "comments") {
    let step = null;
    for (const e of evs) {
      add({ kind: e.step !== step ? "step" : "event", at: e.created_at, who: e.name || null, text: e.text, via: e.via || null }, e.id);
      step = e.step;
    }
    for (const m of marks) add({ kind: "urgent", at: m.created_at, who: m.name || null, via: m.via || null, text: m.is_on ? tr("marked it urgent: {why}", { why: m.why }) : tr("took Urgent off") }, m.id);
    const mayOld = ownerId => team || !!(p && ownerId && p.id === ownerId);
    const itemOwner = owner && !owner.blocked ? owner.id : null;
    // An item's title and text translated at once are one line
    eds.forEach((e, n) => {
      const key = x => `${x.field}:${x.comment_id || 0}`;
      // A comment's translation shows in its own card
      if (e.kind === "translate" && e.comment_id) return;
      if (e.kind === "translate") {
        const editedLater = eds.slice(n + 1).some(x => x.kind === "edit" && key(x) === key(e));
        const shows = !editedLater || mayOld(itemOwner);
        const lang = r.lang && /^[a-z]{2}$/.test(r.lang) && r.lang !== "en" ? langName(r.lang) : tr("another language");
        let line = together.get(e.created_at);
        if (!line) {
          line = { kind: "edit", at: e.created_at, who: null, field: e.field, edit: "translate", via: e.via || null, text: tr("Translated from {language}", { language: lang }), parts: [] };
          together.set(e.created_at, line);
          add(line, e.id);
        }
        if (shows) line.parts.push(e);
        return;
      }
      const editedLater = eds.slice(n + 1).some(x => x.kind === "edit" && key(x) === key(e));
      const ownerId = e.comment_id ? (e.c_blocked ? null : e.c_person) : itemOwner;
      const shows = e.kind === "translate" && !editedLater ? true : mayOld(ownerId);
      const lang = r.lang && /^[a-z]{2}$/.test(r.lang) && r.lang !== "en" ? langName(r.lang) : tr("another language");
      add({ kind: "edit", at: e.created_at, who: e.name || null, field: e.field, edit: e.kind, via: e.via || null,
        text: e.kind === "translate" ? tr("Translated from {language}", { language: lang }) : edited(e.field), ...(shows ? { old: e.old, neu: e.new } : {}) }, e.id);
    });
    // Files a person added in the same minute are one line. A comment's logs
    // are in the comment's, unless that is hidden
    const groups = new Map(), shown = new Set(coms.map(c => c.id));
    for (const f of files) {
      if (shown.has(f.comment_id)) continue;
      const k = `${f.person_id}:${f.kind}:${Math.floor(f.created_at / 60000)}`;
      if (!groups.has(k)) groups.set(k, { ...f, n: 0, names: [] });
      const g = groups.get(k); g.n++; if (f.name) g.names.push(f.name);
    }
    let seq = 0;
    for (const g of groups.values()) {
      // Who sent a log shows only to those who may open logs, and to the sender
      const named = g.kind !== "log" || logsOk || !!(p && p.id === g.person_id);
      add({ kind: "files", at: g.created_at, who: named ? g.who || null : null, via: null, text: added(g.kind, g.n),
        ...(g.kind === "log" && logsOk && g.names.length ? { title: g.names.join(", ") } : {}) }, seq++);
    }
    ints.forEach((i, n) => add({ kind: "interest", at: i.created_at, who: i.name, via: null, text: tr("is interested") }, n));
  }
  for (const line of together.values()) {
    if (line.parts.length) { line.old = line.parts.map(x => x.old).join("\n\n"); line.neu = line.parts.map(x => x.new).join("\n\n"); }
    delete line.parts;
  }
  out.sort((a, b) => a.at - b.at || a._o - b._o || a._s - b._s);
  return out.map(({ _o, _s, ...e }) => e);
}
