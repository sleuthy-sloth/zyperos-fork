// Pixel art on whole cells, Zyper's way (DESIGN.md 10.1): drawn in the
// text's own color, crisp at any size that is a whole number of cells. The
// art is design/pixel/, shared with the launcher and the site. One-color art
// has two letters: X is the text's color and x its shaded tone, at 55%, as
// design/tools/pixelart.py draws it. This is the one place that draws it.
import { raw } from "../http.js";
import { GLYPHS, STATION_ART } from "../gen/pixel.js";

// A sprite's cells as path data: its X cells, and its x cells apart
export function shape(rows) {
  let d = "", o = "";
  rows.forEach((r, y) => { for (const m of r.matchAll(/X+|x+/g)) { const p = `M${m.index} ${y}h${m[0].length}v1h-${m[0].length}z`; if (m[0][0] === "X") d += p; else o += p; } });
  return { d, o };
}
const cache = new Map();
const shapeOf = rows => { if (!cache.has(rows)) cache.set(rows, shape(rows)); return cache.get(rows); };
// The two tones, as paths of one SVG
export const tones = rows => { const { d, o } = shapeOf(rows); return `<path fill="currentColor" d="${d}"/>${o ? `<path fill="currentColor" fill-opacity=".55" d="${o}"/>` : ""}`; };

// A glyph's cells as one path, for drawing it into another SVG (src/card.js)
export function glyphPath(name) {
  const rows = GLYPHS[name];
  return { d: shapeOf(rows).d, w: rows[0].length, h: rows.length };
}

// px("bug") -> an inline SVG glyph, its size set by CSS (.px)
export function px(name, cls = "") {
  const rows = GLYPHS[name];
  return raw(`<svg class="px px-${name}${cls ? " " + cls : ""}" viewBox="0 0 ${rows[0].length} ${rows.length}" aria-hidden="true" shape-rendering="crispEdges">${tones(rows)}</svg>`);
}

// station("train", 2) -> a Control Room station's mark (design/pixel/stations),
// cell pixels a cell: its size is in the tag, so it is whole cells wherever it goes
export function station(name, cell = 2) {
  const rows = STATION_ART[name], w = rows[0].length, h = rows.length;
  return raw(`<svg class="sx" width="${w * cell}" height="${h * cell}" viewBox="0 0 ${w} ${h}" aria-hidden="true" shape-rendering="crispEdges">${tones(rows)}</svg>`);
}
