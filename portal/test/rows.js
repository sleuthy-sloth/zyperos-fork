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

// A Board of the real one's size: 340 requests (13 new, 216 open), 1,000
// events, 400 votes, 310 drafts, 160 people, and what goes with them. The
// first person is a maintainer
export async function bigBoard(t = Date.now()) {
  const db = env.DB, HOUR = 3600000, list = [], add = (sql, ...b) => list.push(db.prepare(sql).bind(...b));
  const range = (n, f) => { for (let i = 1; i <= n; i++) f(i); };
  range(160, i => {
    add("INSERT INTO people (id, name, created_at, seasoned_at) VALUES (?, ?, 1, 1)", i, "person " + i);
    add("INSERT INTO identities (provider, provider_id, person_id, login) VALUES (?, ?, ?, ?)", i % 3 ? "discord" : "github", "id" + i, i, "login" + i);
  });
  add("INSERT INTO identities (provider, provider_id, person_id, login) VALUES ('github', 'owner', 1, 'tarikbc')");
  range(53, i => add("INSERT INTO role_cache (github_id, role, checked_at) VALUES (?, 'dev', ?)", "id" + i * 3, t));
  add("INSERT INTO role_cache (github_id, role, checked_at) VALUES ('owner', 'maint', ?)", t);
  // 1 to 216 open (40 in progress, 20 ready), 217 to 229 new, then 90 released, 21 closed, merged or hidden
  const status = i => (i <= 156 ? "accepted" : i <= 196 ? "progress" : i <= 216 ? "ready" : i <= 229 ? "new" : i <= 319 ? "released" : ["closed", "merged", "hidden"][i % 3]);
  range(340, i => add("INSERT INTO requests (id, kind, title, body, status, handheld, person_id, area, lang, planned_for, released_in, created_at, updated_at) VALUES (?, ?, ?, 'Some words about it', ?, 'GKD Pixel 2', ?, 'firmware', 'en', ?, ?, ?, ?)",
    i, i % 2 ? "bug" : "idea", "Item " + i, status(i), 1 + (i % 160), i % 4 ? null : "1.1.3", status(i) === "released" ? "1.1.2" : null, t - (341 - i) * 5 * HOUR, t - (341 - i) * HOUR));
  range(1000, i => add("INSERT INTO events (request_id, text, person_id, created_at, step) VALUES (?, 'A step', 1, ?, 'accepted')", 1 + (i % 340), t - (1000 - i) * HOUR / 2));
  range(400, i => add("INSERT OR IGNORE INTO votes (request_id, person_id) VALUES (?, ?)", 1 + ((i * 7) % 230), 1 + ((i * 13) % 160)));
  range(310, i => add("INSERT INTO mcp_drafts (person_id, client, tool, args, summary, request_id, status, created_at) VALUES (1, 'a tool', 'comment', '{}', 's', ?, ?, 1)", 1 + (i % 340), i > 304 ? "waiting" : "done"));
  range(500, i => add("INSERT INTO comments (request_id, person_id, body, lang, created_at) VALUES (?, ?, 'Words', 'en', ?)", 1 + (i % 230), 1 + (i % 160), t - i * HOUR));
  range(600, i => add("INSERT OR IGNORE INTO follows (request_id, person_id) VALUES (?, ?)", 1 + ((i * 3) % 340), 1 + ((i * 11) % 160)));
  range(220, i => add("INSERT INTO prs (number, request_id, rel, state) VALUES (?, ?, 'fixes', ?)", 700 + i, 100 + i, i > 60 && i < 120 ? "open" : "merged"));
  range(60, i => { add("INSERT INTO claims (request_id, last_activity, created_at) VALUES (?, ?, 1)", 150 + i, t); add("INSERT INTO claim_people (request_id, person_id) VALUES (?, ?)", 150 + i, 3); });
  range(100, i => add("INSERT INTO interest (request_id, person_id, created_at) VALUES (?, ?, 1)", i, 3 + (i % 50)));
  range(300, i => add("INSERT INTO edits (request_id, field, old, new, kind, created_at) VALUES (?, 'body', 'a', 'b', 'edit', 1)", 1 + (i % 340)));
  range(200, i => add("INSERT INTO media (key, request_id, person_id, type, size, slot, kind, created_at) VALUES (?, ?, 1, 'image/png', 1, 1, 'picture', 1)", "r/" + i, 1 + (i % 230)));
  range(120, i => add("INSERT INTO bot_reviews (request_id, action, created_at) VALUES (?, 'accept', ?)", 100 + i, t - i * 2 * HOUR));
  range(900, i => add("INSERT INTO updates (person_id, request_id, text, created_at) VALUES (?, ?, 'x', 1)", 1 + (i % 160), 1 + (i % 340)));
  range(80, i => add("INSERT INTO pending_interest (request_id, provider, provider_id, vote) VALUES (?, 'discord', ?, 1)", i, "waits" + i));
  for (let i = 0; i < list.length; i += 500) await db.batch(list.slice(i, i + 500));
}
