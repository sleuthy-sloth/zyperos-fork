import { tr } from "./i18n.js";

// A limit counted over the last 24 hours frees when its oldest counted row
// leaves the window: "in 3 h", "in 20 min", in the page's language
export function waitWords(ms) {
  const min = Math.max(1, Math.ceil(ms / 60000));
  return min < 60 ? tr("in {n} min", { n: min }) : tr("in {n} h", { n: Math.ceil(min / 60) });
}

// The Board's own people wait for no count: the limits below and beside the
// posts, comments, asks, uploads and tools are for everyone else
export const unlimited = p => !!(p && p.roles && p.roles.has("maint"));

// Simple counted limits in D1: true when this key passed max in its window
export async function over(db, key, max, windowMs) {
  const w = Math.floor(Date.now() / windowMs);
  const r = await db.prepare("INSERT INTO hits (k, n, until) VALUES (?, 1, ?) ON CONFLICT(k) DO UPDATE SET n = n + 1 RETURNING n")
    .bind(`${key}:${w}`, (w + 1) * windowMs).first();
  return r.n > max;
}
