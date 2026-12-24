// Similar by meaning. Each item's title and text become a vector (Workers
// AI, @cf/baai/bge-m3: multilingual) kept in a Vectorize index by the item's
// id; a new text's nearest items come back with a match percentage. Without
// the AI (tests, or an outage) the word match (similar in src/words.js) answers.
import { now } from "./db.js";
import { similar, words, items, score } from "./words.js";

const MODEL = "@cf/baai/bge-m3";
const MIN = 70; // percent
const TEXT_MAX = 2000;

async function embed(env, texts) {
  if (!env.AI || !env.VECTORIZE) return null;
  try {
    const r = await env.AI.run(MODEL, { text: texts.map(t => String(t).slice(0, TEXT_MAX)) });
    return Array.isArray(r && r.data) ? r.data : null;
  } catch { return null; }
}

export async function indexRequest(env, id) {
  const r = await env.DB.prepare("SELECT id, title, body FROM requests WHERE id = ?").bind(id).first();
  if (!r) return false;
  const v = await embed(env, [`${r.title}\n${r.body || ""}`]);
  if (!v) return false;
  try {
    await env.VECTORIZE.upsert([{ id: String(r.id), values: v[0] }]);
    await env.DB.prepare("UPDATE requests SET vector_at = ? WHERE id = ?").bind(now(), r.id).run();
    return true;
  } catch { return false; }
}

// Daily: items never indexed, or edited since (100 a day)
export async function indexMissing(env) {
  if (!env.AI || !env.VECTORIZE) return;
  const rows = (await env.DB.prepare("SELECT id FROM requests WHERE status != 'draft' AND (vector_at IS NULL OR vector_at < updated_at) ORDER BY id LIMIT 100").all()).results;
  for (const r of rows) await indexRequest(env, r.id);
}

// ZyperBot's search of the Board (src/zyperbot.js) and the MCP's similar:
// the items nearest by meaning, each with its match and no lower limit (a
// duplicate in other words can score low), beside the items that share the
// most words. Never ranked or cut by votes. New and closed items too: a
// second report of a New item, or of an idea closed as not planned, is what
// a review looks for.
export async function searchBoard(env, text, exclude = 0, { meaning = 20, byWords = 10 } = {}) {
  const near = [];
  const v = await embed(env, [text]);
  if (v) {
    try { for (const m of (await env.VECTORIZE.query(v[0], { topK: meaning + 1 })).matches || []) near.push({ id: Number(m.id), match: Math.round(m.score * 100) }); } catch { near.length = 0; }
  }
  const rows = (await items(env.DB)).filter(r => r.id !== exclude);
  const byId = new Map(rows.map(r => [r.id, r]));
  const item = r => ({ id: r.id, kind: r.kind, title: r.title, status: r.status, handheld: r.handheld || "Every handheld", ...(r.close_reason ? { close_reason: r.close_reason } : {}) });
  const out = new Map();
  for (const m of near.slice(0, meaning)) { const r = byId.get(m.id); if (r) out.set(r.id, { ...item(r), match: m.match }); }
  const ws = words(text);
  const scored = ws.length ? rows.map(r => ({ r, n: score(r, ws) })).filter(x => x.n >= 2).sort((a, b) => b.n - a.n || b.r.id - a.r.id).slice(0, byWords) : [];
  for (const { r, n } of scored) out.set(r.id, { ...(out.get(r.id) || item(r)), words: n });
  return [...out.values()];
}

// The nearest items a person may see, by meaning first, then by words
export async function findSimilar(env, text, handheld, { exclude = 0, includeNew = true } = {}) {
  const words = await similar(env.DB, text, handheld, { exclude, includeNew });
  const v = await embed(env, [text]);
  if (!v) return words;
  let matches = [];
  try { matches = ((await env.VECTORIZE.query(v[0], { topK: 10 })).matches || []); } catch { return words; }
  const near = matches.map(m => ({ id: Number(m.id), match: Math.round(m.score * 100) })).filter(m => m.match >= MIN && m.id !== exclude);
  if (!near.length) return words;
  const rows = (await items(env.DB)).filter(r => r.status !== "closed" && (includeNew || r.status !== "new"));
  const byMeaning = near.map(m => { const r = rows.find(x => x.id === m.id); return r ? { id: r.id, title: r.title, status: r.status, handheld: r.handheld, votes: r.votes, match: m.match } : null; }).filter(Boolean);
  const out = [...byMeaning];
  for (const w of words) if (!out.some(o => o.id === w.id)) out.push(w);
  return out.slice(0, 5);
}
