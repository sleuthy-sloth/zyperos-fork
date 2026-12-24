// Who counts. A young account can post (to New, a few a day), but its votes
// do not move the board and its bones wait, until it is "seasoned": a
// Discord or GitHub account 90 days old, 7 days on our Discord, or (email
// only) 30 days on the Board. Maintainers always count. The moment is kept
// on the person (people.seasoned_at), so every list can ask it in SQL.

const DAY = 86400000;
const NEVER = 9e15;

// The same rule as refreshSeasoned's SQL, for one person row
export function seasonedAt(p) {
  const at = [
    p.discord_created_at ? p.discord_created_at + 90 * DAY : NEVER,
    p.github_created_at ? p.github_created_at + 90 * DAY : NEVER,
    p.discord_joined_at ? p.discord_joined_at + 7 * DAY : NEVER,
    !p.discord_created_at && !p.github_created_at ? p.created_at + 30 * DAY : NEVER,
  ];
  return Math.min(...at);
}

const SEASONED = `CASE
      WHEN EXISTS (SELECT 1 FROM identities i JOIN role_cache rc ON rc.github_id = i.provider_id
        WHERE i.person_id = people.id AND i.provider = 'github' AND rc.role = 'maint') THEN 0
      ELSE MIN(COALESCE(discord_created_at + ${90 * DAY}, ${NEVER}), COALESCE(github_created_at + ${90 * DAY}, ${NEVER}),
        COALESCE(discord_joined_at + ${7 * DAY}, ${NEVER}),
        CASE WHEN discord_created_at IS NULL AND github_created_at IS NULL THEN created_at + ${30 * DAY} ELSE ${NEVER} END) END`;
// Written only when it is another: a write makes every kept page and the line old
const SEASONED_SQL = `UPDATE people SET seasoned_at = ${SEASONED}`, ANOTHER = `seasoned_at IS NOT ${SEASONED}`;
export async function refreshSeasoned(db, personId) {
  await db.prepare(SEASONED_SQL + ` WHERE id = ? AND ${ANOTHER}`).bind(personId).run();
}
// Everyone not counted yet (people from before 0010, or a missed update): daily
export async function backfillSeasoned(db) {
  await db.prepare(SEASONED_SQL + ` WHERE seasoned_at IS NULL AND deleted_at IS NULL AND ${ANOTHER}`).run();
}

// The votes that only time brings in: those of the people whose seasoned_at
// passed since the last run. On the timer (src/index.js), so such a vote counts
// up to 15 minutes late; every other change is counted as it is written
// (triggers, migrations/0043). With no run yet, it counts for everyone
const SEASONED_TO = "votes_seasoned_to";
export async function countSeasoned(db) {
  // The database's clock, as the rule itself uses
  const m = await db.prepare("SELECT CAST(strftime('%s', 'now') AS INTEGER) * 1000 AS t, COALESCE((SELECT CAST(value AS INTEGER) FROM settings WHERE key = ?), -1) AS last").bind(SEASONED_TO).first();
  await db.batch([
    db.prepare(`UPDATE requests SET votes_n = (SELECT n FROM vote_counts WHERE request_id = requests.id)
      WHERE id IN (SELECT v.request_id FROM people p JOIN votes v ON v.person_id = p.id WHERE p.seasoned_at > ? AND p.seasoned_at <= ?)`).bind(m.last, m.t),
    db.prepare("INSERT INTO settings (key, value) VALUES (?, ?) ON CONFLICT(key) DO UPDATE SET value = excluded.value").bind(SEASONED_TO, String(m.t)),
  ]);
}

// In SQL: the person p counts now (not blocked, seasoned). The view
// vote_counts (migrations/0043) has the same rule for the items' votes: a
// change here needs a migration that makes the view again and counts them all
export const COUNTS_NOW = "(p.blocked = 0 AND p.deleted_at IS NULL AND p.seasoned_at IS NOT NULL AND p.seasoned_at <= CAST(strftime('%s', 'now') AS INTEGER) * 1000)";

// When a Discord account joined our server, asked of Zyper (null: not a member)
export async function fetchJoined(env, discordId) {
  if (!env.DISCORD_GUILD_ID || !env.DISCORD_TOKEN) return null;
  try {
    const r = await fetch(`https://discord.com/api/v10/guilds/${env.DISCORD_GUILD_ID}/members/${discordId}`, { headers: { Authorization: "Bot " + env.DISCORD_TOKEN }, signal: AbortSignal.timeout(Number(env.DISCORD_TIMEOUT_MS) || 5000) });
    if (!r.ok) return null;
    const t = Date.parse((await r.json()).joined_at || "");
    return Number.isFinite(t) ? t : null;
  } catch { return null; }
}

export async function keepJoined(env, personId, discordId) {
  const t = await fetchJoined(env, discordId);
  if (t) await env.DB.prepare("UPDATE people SET discord_joined_at = ? WHERE id = ?").bind(t, personId).run();
  await refreshSeasoned(env.DB, personId);
}

// Daily: young Discord people who may have joined since (50 a day)
export async function refreshJoined(env) {
  if (!env.DISCORD_GUILD_ID) return;
  const rows = (await env.DB.prepare(`SELECT p.id, i.provider_id AS did FROM people p JOIN identities i ON i.person_id = p.id AND i.provider = 'discord'
    WHERE p.deleted_at IS NULL AND p.blocked = 0 AND (p.seasoned_at IS NULL OR p.seasoned_at > ?) ORDER BY RANDOM() LIMIT 50`).bind(Date.now()).all()).results;
  for (const r of rows) await keepJoined(env, r.id, r.did);
}
