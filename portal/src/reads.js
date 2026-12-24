// The day's reads. D1's free plan gives 5 million rows read a UTC day to the
// whole Cloudflare account, and past that every query of every Worker in it
// fails until midnight UTC, those that have nothing to do with the Board too.
// So the Board counts the rows it reads and brakes by itself, in two steps:
// - careful, from READS.careful: it reads only what a person waits for. What
//   is off then asks saving(): grep for it, or see README.md, "The day's reads".
// - stop, from READS.stop: a query of a request that comes now is refused
//   before it is sent, in the words that dbRefused (src/db.js) knows from D1,
//   so the Board answers as it does when D1 itself refuses (src/soft.js). What
//   is left to the plan's end stays for the account's other Workers.
// Each day begins at 0, so the Board comes back by itself.
//
// The rules of the count:
// 1. Every query is counted, by what D1 says it read (meta.rows_read). guard()
//    gives the Worker's env a database that does it, at each way in: a
//    request, the timer, Zyper's forms (src/index.js). first() gives no meta,
//    so it is all() here, as it is inside D1's own first(), and gives the
//    same. What the Board does not use (raw, query, exec, dump, a session) is refused
//    by name, so nothing is ever read uncounted.
// 2. The sum is kept in the isolate, and written as one statement: when it
//    grew by READS.write, when a step is reached, and otherwise READS.writeMs
//    after the first row not written yet, once it is READS.least. So an isolate
//    that ends loses fewer than READS.least rows, and one that is cut short
//    those of READS.writeMs, READS.write and the request it was in at most.
// 3. An isolate asks for the day's sum at most once in READS.askMs. A write
//    gives it back as well, and a visitor's page asks for it in the statement
//    that it makes anyway (dayColumn, in cacheKey).
// 4. A request that began before the stop goes on to its end, for GOES_ON_MS
//    at most: a step cut in the middle is worse than its few rows.
// 5. One failed read or write of the sum closes nothing, whatever the fault: the
//    isolate goes on in the step that the last sum it knows says, with its own
//    rows since, and tries again after READS.askMs. One that never knew a sum
//    goes on as always. When D1 refuses a request's own query, that request is
//    answered as src/soft.js says, and no other is held back for it.
//
// The Board sees its own reads only. The other Workers' and wrangler's are not
// in the number, so the account's own is higher.
// Every number of the brake
export const READS = {
  plan: 5000000, careful: 3000000, stop: 4000000,
  // The Control Room's alarm is on from this part of careful
  warn: .8,
  write: 5000, least: 200, writeMs: 15000, askMs: 60000,
  // Whether a write waits for its time by itself, after the answer went out.
  // The tests' requests end when all they left does, so there it is off
  waits: true,
};
const HOUR = 3600000, DAY = 24 * HOUR, GOES_ON_MS = 60000, TIMER_MS = 15 * 60000, KEPT_DAYS = 30;
export const midnight = t => t - t % DAY + DAY;

// The day's sum is one setting: { n: the day's rows, h: the last hour that
// wrote, now: that hour's rows, last: those of the hour before it, w: how many
// writes made it }. w is for the eye: a sum that comes from a few writes while
// the Board is used all day is one that isolates lose
const PREFIX = "rows_read:";
export const dayKey = t => PREFIX + new Date(t).toISOString().slice(0, 10);
const WRITE = `INSERT INTO settings (key, value) VALUES (?1, json_object('n', ?2, 'h', ?3, 'now', ?2, 'last', 0, 'w', 1)) ON CONFLICT(key) DO UPDATE SET value = json_object(
  'n', json_extract(value, '$.n') + ?2, 'h', ?3, 'now', CASE json_extract(value, '$.h') WHEN ?3 THEN json_extract(value, '$.now') + ?2 ELSE ?2 END,
  'last', CASE json_extract(value, '$.h') WHEN ?3 THEN json_extract(value, '$.last') WHEN ?3 - 1 THEN json_extract(value, '$.now') ELSE 0 END, 'w', COALESCE(json_extract(value, '$.w'), 0) + 1) RETURNING value`;
const parsed = value => { try { const v = JSON.parse(value); return v && Number.isFinite(v.n) ? v : null; } catch { return null; } };
export const dropOldReads = (db, t) => db.prepare("DELETE FROM settings WHERE key >= ? AND key < ?").bind(PREFIX, dayKey(t - KEPT_DAYS * DAY)).run();

// What this isolate knows of the Board's one database, whatever object a
// request has for it: with a state for each object, a new object for each
// request would ask each time and write next to nothing, and nobody would see
// it. Only plain values: a promise of one request is no other's to wait for
let isolate;
// The state of an isolate that just began. Also for the tests, where one isolate runs them all
export const newIsolate = () => { isolate = { day: 0, kept: 0, asked: null, tally: 0, since: null, waiting: 0, failed: null }; };
newIsolate();
// At the day's turn all is new but the rows not written yet: they are few, and count for the new day
function today(t) {
  const s = isolate, day = Math.floor(t / DAY);
  if (s.day !== day) Object.assign(s, { day, kept: 0, asked: null });
  return s;
}
const near = (at, t, ms) => at !== null && Math.abs(t - at) < ms;
const modeAt = n => (n >= READS.stop ? "stop" : n >= READS.careful ? "careful" : "");
const modeOf = s => modeAt(s.kept + s.tally);
const stopped = () => new Error("The Board stops here: the rest of D1's daily row read limit is for the account's other Workers");

const DB = Symbol("the database"), SENT = Symbol("the statement"), COLUMN = "AS rows_read_today";
const refuse = name => () => { throw new Error(`${name}() is not counted (src/reads.js): use all(), run(), first() or batch()`); };

class Statement {
  constructor(brake, st, sql) { this.brake = brake; this[SENT] = st; this.sql = sql; }
  bind(...values) { return new Statement(this.brake, this[SENT].bind(...values), this.sql); }
  all() { return this.brake.send([this.sql], () => this[SENT].all()); }
  run() { return this.brake.send([this.sql], () => this[SENT].run()); }
  async first(column) {
    const row = (await this.all()).results[0];
    if (!row) return null;
    if (column === undefined) return row;
    if (row[column] === undefined) throw new Error(`D1_COLUMN_NOTFOUND: Column not found (${column})`, { cause: new Error("Column not found") });
    return row[column];
  }
}
Statement.prototype.raw = refuse("raw");

// The database that one request sees
class Brake {
  constructor(db, ctx, goesOn) { this[DB] = db; this.ctx = ctx; this.goesOn = goesOn; this.began = null; this.asking = null; }
  prepare(sql) { return new Statement(this, this[DB].prepare(sql), sql); }
  batch(list) { return this.send(list.map(s => s.sql), () => this[DB].batch(list.map(s => s[SENT]))); }

  async send(sqls, query) {
    const carries = sqls.some(q => q.includes(COLUMN)), first = this.began === null;
    await this.allow(!carries);
    let out;
    try { out = await query(); } catch (e) {
      this.count((e && e.meta) || {});
      if (carries) this.unknown(e);
      throw e;
    }
    for (const r of [].concat(out)) this.count(r.meta || {});
    // It asked and learned that the Board stopped: this request ends here too
    if (carries) { this.learn(out.results[0].rows_read_today); if (first && this.mode() === "stop") this.began = null; }
    return out;
  }
  // Whether a query may go: refused once the Board stopped, unless its request began before
  async allow(asks) {
    if (this.began !== null && near(this.began, Date.now(), this.goesOn)) return;
    if (asks) await this.ask();
    if (this.mode() === "stop") throw stopped();
    this.began ??= Date.now();
  }
  mode() { return modeOf(today(Date.now())); }
  // Knows the day's sum, asked when it is older than READS.askMs. In the stop
  // nothing is asked, until the day's turn
  async ask() {
    const t = Date.now(), s = today(t);
    if (near(s.asked, t, READS.askMs) || modeOf(s) === "stop") return;
    // Of two requests at once one asks again; none goes on that knows nothing yet
    if (s.asked !== null) s.asked = t;
    this.asking ??= this[DB].prepare(`SELECT value ${COLUMN} FROM settings WHERE key = ?`).bind(dayKey(t)).all().then(r => {
      this.learn(r.results.length ? r.results[0].rows_read_today : null);
      this.count(r.meta || {});
    }, e => this.unknown(e)).finally(() => { this.asking = null; });
    await this.asking;
  }
  // The sum did not come: the last one known stands, and is asked again when its time passed
  unknown(e) { const t = Date.now(); console.error("the day's reads", e.message); today(t).asked = t; }
  learn(value) {
    const t = Date.now(), s = today(t), v = parsed(value);
    s.asked = t;
    // It only grows: an answer that comes late takes nothing back
    if (v) s.kept = Math.max(s.kept, v.n);
  }
  count({ rows_read: rows }) {
    const t = Date.now(), s = today(t);
    if (!(rows > 0)) return;
    const before = modeAt(s.kept + s.tally);
    s.tally += rows;
    s.since ??= t;
    // A write that failed is not tried again at each query
    if (near(s.failed, t, READS.askMs)) return;
    if (s.tally >= READS.write || modeAt(s.kept + s.tally) !== before || (s.tally >= READS.least && !near(s.since, t, READS.writeMs))) this.later(this.write());
    else if (READS.waits && this.ctx && s.tally >= READS.least && !(s.waiting > t)) {
      // If this request is cut short before then, the next one after it does it
      s.waiting = t + 2 * READS.writeMs;
      this.later(new Promise(done => setTimeout(done, READS.writeMs)).then(() => { s.waiting = 0; return this.write(); }));
    }
  }
  later(p) { if (this.ctx) this.ctx.waitUntil(p); }
  // The rows not written yet, as one statement. When it fails they are counted
  // still. Its own rows go with the next, and are no reason for one
  async write() {
    const t = Date.now(), db = this[DB], s = today(t), n = s.tally;
    if (s.since === null) return;
    Object.assign(s, { tally: 0, since: null, kept: s.kept + n });
    try {
      const r = await db.prepare(WRITE).bind(dayKey(t), n, new Date(t).getUTCHours()).all();
      this.learn(r.results[0].value);
      s.tally += (r.meta && r.meta.rows_read) || 0;
      s.failed = null;
    } catch (e) {
      console.error("the day's reads", e.message);
      // At a turn of the day meanwhile kept began again, without them
      if (s.day === Math.floor(t / DAY)) s.kept -= n;
      s.tally += n; s.since ??= t; s.failed = t;
    }
  }
}
for (const name of ["query", "exec", "dump", "withSession"]) Brake.prototype[name] = refuse(name);

// env with the database that counts and brakes. ctx: whose waitUntil may write
// after the answer. One that is guarded already is guarded anew, by the same count
export const guard = (env, ctx, { timer = false } = {}) => ({ ...env, DB: new Brake(rawOf(env.DB), ctx, timer ? TIMER_MS : GOES_ON_MS) });
const rawOf = db => (db instanceof Brake ? db[DB] : db);

// Whether the Board reads only what a person waits for now: "careful", "stop", or ""
export async function saving(env) {
  if (!(env.DB instanceof Brake)) return "";
  if (!env.DB.mode()) await env.DB.ask();
  return env.DB.mode();
}
// Until when, in the stamp's answer: an open Control Room asks for nothing before that (public/board/board.js)
export const PAUSED = "x-board-paused-until";
export const SAVES = "The Board saves its database's reads until 00:00 UTC, so this is off until then. Tools that do a person's own step still work.";
// What the isolate has not written yet, now (the timer, at its end)
export const writeReads = env => env.DB.write();
// The day's sum as one more column of a statement that is made anyway, when it is time to ask
export function dayColumn(env) {
  const t = Date.now();
  return env.DB instanceof Brake && !near(today(t).asked, t, READS.askMs) ? `, (SELECT value FROM settings WHERE key = '${dayKey(t)}') ${COLUMN}` : "";
}

// ---- what the Control Room says of it (src/pages/control-room.js). value is
// the day's setting: { rows, writes, mode, next: { step, at } }. next is the step that
// comes next and when, by the last hour's reads; at is null when it is not
// today, and next is null when no step is left, or nothing can be said yet
export function readsNow(env, value, t) {
  const v = parsed(value) || { n: 0, h: -2, now: 0, last: 0, w: 0 }, left = env.DB instanceof Brake ? today(t).tally : 0;
  const rows = v.n + left, writes = v.w || 0, mode = modeAt(rows), hour = new Date(t).getUTCHours(), part = t % HOUR / HOUR;
  const [cur, last] = v.h === hour ? [v.now + left, v.last] : [left, v.h === hour - 1 ? v.now : 0];
  // The last 60 minutes: this hour's, and the part of the one before that they still have
  const hours = hour ? 1 : part, rate = (cur + (hour ? last * (1 - part) : 0)) / hours, step = mode === "" ? "careful" : mode === "careful" ? "stop" : null;
  if (!step || hours < .1) return { rows, writes, mode, next: null };
  const at = rate > 0 ? t + (READS[step] - rows) / rate * HOUR : Infinity;
  return { rows, writes, mode, next: { step, at: at < midnight(t) ? Math.round(at) : null } };
}
