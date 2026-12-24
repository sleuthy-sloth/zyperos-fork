// Rows read, as D1 counts them (meta.rows_read): the free plan gives 5
// million a day for the whole Board, and past that every read fails until
// midnight UTC. A test gives env.DB through meter(), and asks what it cost.
import { env } from "cloudflare:workers";

export function meter(db = env.DB) {
  const by = new Map(), raw = Symbol("raw"), sqlOf = Symbol("sql");
  const count = (sql, meta) => { const k = sql.replace(/\s+/g, " ").trim(), x = by.get(k) || { runs: 0, rows: 0 }; x.runs++; x.rows += (meta && meta.rows_read) || 0; by.set(k, x); };
  const wrap = (st, sql) => ({
    [raw]: st, [sqlOf]: sql,
    bind: (...b) => wrap(st.bind(...b), sql),
    async all() { const r = await st.all(); count(sql, r.meta); return r; },
    async run() { const r = await st.run(); count(sql, r.meta); return r; },
    // first() gives no meta: the same statement's first row, from all(). A
    // read of one row by its key costs the same either way
    async first(col) { const r = await st.all(); count(sql, r.meta); const row = r.results[0] ?? null; return col === undefined || !row ? row : row[col]; },
  });
  const DB = {
    prepare: sql => wrap(db.prepare(sql), sql),
    async batch(list) { const out = await db.batch(list.map(s => s[raw])); out.forEach((r, i) => count(list[i][sqlOf], r.meta)); return out; },
  };
  return { DB, reset: () => by.clear(), rows: () => [...by.values()].reduce((a, x) => a + x.rows, 0),
    // The dearest statements first, for a message that says where the rows go
    top: (n = 6) => [...by].sort((a, b) => b[1].rows - a[1].rows).slice(0, n).map(([sql, x]) => `${x.rows} in ${x.runs}: ${sql.slice(0, 150)}`).join("\n") };
}

// A Board of the real one's size (23 December 2026): 353 requests (239 open,
// 14 of them new), 1,120 events, 411 votes, 379 drafts, 164 people, and what
// goes with them. The first person is a maintainer
export async function bigBoard(t = Date.now()) {
  const db = env.DB, HOUR = 3600000, list = [], add = (sql, ...b) => list.push(db.prepare(sql).bind(...b));
  const range = (n, f) => { for (let i = 1; i <= n; i++) f(i); };
  range(164, i => {
    add("INSERT INTO people (id, name, created_at, seasoned_at) VALUES (?, ?, 1, 1)", i, "person " + i);
    add("INSERT INTO identities (provider, provider_id, person_id, login) VALUES (?, ?, ?, ?)", i % 3 ? "discord" : "github", "id" + i, i, "login" + i);
  });
  add("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', 'owner', 1, 'tarikbc')");
  range(54, i => add("INSERT INTO role_cache (github_id, role, checked_at) VALUES (?, 'dev', ?)", "id" + i * 3, t));
  add("INSERT INTO role_cache (github_id, role, checked_at) VALUES ('owner', 'maint', ?)", t);
  // 1 to 225 open (90 in progress, 5 ready), 226 to 239 new, then 77 released, 37 closed, merged or hidden
  const status = i => (i <= 130 ? "accepted" : i <= 220 ? "progress" : i <= 225 ? "ready" : i <= 239 ? "new" : i <= 316 ? "released" : ["closed", "merged", "hidden"][i % 3]);
  range(353, i => add("INSERT INTO requests (id, kind, title, body, status, handheld, person_id, area, lang, planned_for, released_in, created_at, updated_at) VALUES (?, ?, ?, 'Some words about it', ?, 'GKD Pixel 2', ?, 'firmware', 'en', ?, ?, ?, ?)",
    i, i % 2 ? "bug" : "idea", "Item " + i, status(i), 1 + (i % 164), i % 4 ? null : "1.1.3", status(i) === "released" ? "1.1.2" : null, t - (354 - i) * HOUR, t - (354 - i) * HOUR));
  range(1120, i => add("INSERT INTO events (request_id, text, person_id, created_at, step) VALUES (?, 'A step', 1, ?, 'accepted')", 1 + (i % 353), t - (1120 - i) * HOUR / 2));
  range(411, i => add("INSERT INTO votes (request_id, person_id) VALUES (?, ?)", 1 + (i % 239), 1 + ((i * 13 + Math.floor(i / 239)) % 164)));
  range(379, i => add("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, status, created_at) VALUES (1, 'a tool', 'comment', '{}', 's', ?, ?, 1)", 1 + (i % 353), i > 373 ? "waiting" : "done"));
  range(240, i => add("INSERT INTO comments (request_id, person_id, body, lang, created_at) VALUES (?, ?, 'Words', 'en', ?)", 1 + (i % 239), 1 + (i % 164), t - i * HOUR));
  range(600, i => add("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)", 1 + ((i * 3) % 353), 1 + ((i * 11) % 164)));
  range(87, i => add("INSERT INTO prs (number, request_id, rel, state) VALUES (?, ?, 'fixes', ?)", 1000 + i, 130 + i, i > 50 ? "open" : "merged"));
  range(105, i => { add("INSERT INTO claims (request_id, last_activity, created_at) VALUES (?, ?, 1)", 130 + i, t - 3 * HOUR); add("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)", 130 + i, i % 3 ? 1 : 3); });
  range(100, i => add("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, 1)", i, 3 + (i % 50)));
  range(300, i => add("INSERT INTO edits (request_id, field, old, new, kind, created_at) VALUES (?, 'body', 'a', 'b', 'edit', 1)", 1 + (i % 353)));
  range(110, i => add("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES (?, ?, 1, 'image/png', 1, 1, 'picture', 1)", "r/" + i, 1 + (i % 239)));
  range(120, i => add("INSERT INTO bot_reviews (request_id, action, created_at) VALUES (?, 'accept', ?)", 100 + i, t - i * 2 * HOUR));
  // The last 30 wait for their person's next email, an hour after the one before
  range(370, i => add("INSERT INTO updates (person_id, request_id, text, created_at, sent) VALUES (?, ?, 'x', ?, ?)", 1 + (i % 164), 1 + (i % 353), i > 340 ? t - HOUR / 2 : t - 2 * HOUR, i > 340 ? 0 : t - HOUR));
  range(80, i => add("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'discord', ?, 1)", i, "waits" + i));
  range(14, i => add("INSERT INTO tickets (id, ip_hash, size, key, created_at, request_id) VALUES (?, 'h', 1, 'k', ?, ?)", "ticket" + i, t - i * HOUR, i % 2 ? 200 + i : null));
  range(30, i => add("INSERT INTO alarms (id, key, on_since, off_at) VALUES (?, 'queue', ?, ?)", i, t - i * 5 * HOUR, t - i * 5 * HOUR + HOUR));
  // The pack: 160 bones of 40 people, half of them this season's, and who waits for a first sign-in
  range(160, i => add("INSERT INTO bones (person_id, amount, kind, ref, status, season, created_at) VALUES (?, ?, ?, ?, ?, ?, ?)", 1 + (i % 40), 10 + (i % 5) * 5, ["bug_ok", "idea_ok", "answer", "bug_fixed", "verify", "pr_merged", "idea_shipped"][i % 7], "req:" + i, i % 16 ? "ok" : "held", i % 2 ? null : i % 4 ? "1.1.1" : "1.1.2", t - i * HOUR));
  range(60, i => add("INSERT INTO past_credits (name, provider, provider_id, release, kind, item) VALUES (?, 'github', ?, ?, ?, ?)", "helper " + (i % 25), "past" + (i % 25), "1.0." + (i % 5), ["bug", "idea", "code"][i % 3], "Item " + i));
  range(12, i => add("INSERT INTO pull_holds (person_id, pr, seen, at) VALUES (1, ?, ?, ?)", 900 + i, t - i * HOUR, t - i * HOUR));
  range(92, i => add("INSERT INTO alarm_notes (alarm_id, step, via, note, created_at) VALUES (?, 'note', 'a tool', 'words', ?)", 1 + (i % 30), t - i * HOUR));
  for (let i = 0; i < list.length; i += 500) await db.batch(list.slice(i, i + 500));
}
