// When something was last taken from what visitors see: a hidden or closed
// item, a take-down, a block, a hidden comment, an edit, an account. The last
// copies of pages (src/soft.js) that began before it are not shown again. It
// must be readable when the database refuses, so it is in R2: an object for
// each time, removed/<time, counted down>-<random>, so the first one listed is
// the newest, and two at once never write one key.
const PREFIX = "removed/", END = 1e13, KEEP_MS = 2 * 86400000, KNOWN_MS = 60000;
const keyOf = t => PREFIX + String(END - t).padStart(13, "0");
const timeOf = key => END - Number(key.slice(PREFIX.length).split("-")[0]);
const put = async (env, t, name = crypto.randomUUID()) => { await env.MEDIA.put(`${keyOf(t)}-${name}`, ""); };

let known = null;

// What removes has removed already: a fault here never makes it fail. The time
// is in settings too, removed_at, where the list's copy is compared with it
// (keepHome in src/soft.js); a mark R2 did not take waits there as
// removed_pending, for the next request or the timer
export async function markRemoved(env) {
  // No page is kept, so none is old
  if (!(Number(env.PAGE_CACHE_SECONDS) > 0)) return;
  await putPending(env).catch(e => console.error("mark that waits", e.message));
  const t = Date.now(), names = ["removed_at"];
  known = null;
  // Once more when R2 does not take it
  try { await put(env, t).catch(() => put(env, t)); } catch (e) { names.push("removed_pending"); console.error("mark of a removal", e.message); }
  try {
    await env.DB.prepare(`INSERT INTO settings (key, value) VALUES ${names.map(k => `('${k}', ?1)`).join(", ")}
      ON CONFLICT(key) DO UPDATE SET value = MAX(CAST(value AS INTEGER), CAST(excluded.value AS INTEGER))`).bind(String(t)).run();
  } catch (e) { console.error("time of a removal", e.message); }
}
// The mark that waits, written with its own time. asked: its value, when the
// caller has read it already (cacheKey in src/index.js). Of two at once each
// writes the same key, and only that value is cleared: a newer one waits on
export async function putPending(env, asked) {
  const value = asked ?? ((await env.DB.prepare("SELECT value FROM settings WHERE key = 'removed_pending'").first()) || {}).value;
  if (!value) return;
  await put(env, Number(value), "waited");
  known = null;
  await env.DB.prepare("DELETE FROM settings WHERE key = 'removed_pending' AND value = ?").bind(value).run();
}
// 0 when nothing was. Throws when R2 does not answer: then no copy is shown.
// Asked only while the database refuses, when nothing is removed, so an answer
// is good for a minute: a list costs as much as a write
export async function lastRemoved(env) {
  const now = Date.now();
  if (known && Math.abs(now - known.asked) < KNOWN_MS) return known.t;
  const [o] = (await env.MEDIA.list({ prefix: PREFIX, limit: 1 })).objects;
  known = { asked: now, t: o ? timeOf(o.key) : 0 };
  return known.t;
}
// The timer: a copy lives a day at most, so its marks go after two
export async function dropMarks(env, t = Date.now()) {
  const old = (await env.MEDIA.list({ prefix: PREFIX, startAfter: keyOf(t - KEEP_MS) })).objects.map(o => o.key);
  if (old.length) await env.MEDIA.delete(old);
}

// The steps that only add to what visitors see, or change no words of
// anybody's. Every other step marks: a new one does too, until it is put here.
// inbox/sessions runs a tool's drafts, and each marks for itself (src/mcp/act.js)
const ADDS = new RegExp("^/board/(?:hooks/github|new|me/notify|signout|inbox/sessions(?:/\\d+)?|inbox/\\d+/accept|control-room/machines|comment/\\d+/helpful"
  + "|t/[\\w.-]+/(?:answer|send|report/\\d+/\\w+)|\\d+/(?:vote|follow|comment|works|broken|still|join|claim|claim/approve|media|logs|logs/helped|logs/allow|plan|urgent|needs-design|area|crash))$");
export const onlyAdds = path => ADDS.test(path);
