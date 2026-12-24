/**
 * The R36S launch video's pixel art: one art pixel is one millimetre of the
 * R36S (80 x 119), drawn on small canvases and scaled up by the camera without
 * smoothing. Everything here is original drawing; the only shapes taken from
 * elsewhere are ZyperOS's own: Zyper's head (res/web/zyper.svg's polygons) and
 * Zyper whole (src/stickhero.c's Try It hero, the same shapes and colours on
 * its 48 x 42 cells).
 */

export type Ctx = CanvasRenderingContext2D;

/* ---------- numbers ---------- */
export const clamp = (v: number, a: number, b: number) => Math.max(a, Math.min(b, v));
export const lerp = (a: number, b: number, k: number) => a + (b - a) * k;
export const easeIO = (k: number) => (k < 0.5 ? 4 * k * k * k : 1 - Math.pow(-2 * k + 2, 3) / 2);
export const easeOut = (k: number) => 1 - Math.pow(1 - k, 3);
export const back = (k: number) => {
  const c1 = 1.70158, c3 = c1 + 1;
  return 1 + c3 * Math.pow(k - 1, 3) + c1 * Math.pow(k - 1, 2);
};
const BAYER = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
/** The 4 x 4 Bayer threshold of a pixel, 0 to 1: dithers and the block dissolve */
export const bay = (x: number, y: number) => (BAYER[(y & 3) * 4 + (x & 3)] + 0.5) / 16;
/** A seeded random sequence (the same stars every frame) */
export const rnd = (seed: number) => {
  let s = seed % 2147483647;
  if (s <= 0) s += 2147483646;
  return () => (s = (s * 16807) % 2147483647) / 2147483647;
};

/* ---------- the palette: the site's tokens, and the room's ---------- */
export const C = {
  ground: "#e6e4da", surface: "#f5f4ee", raised: "#d9d7cc", edge: "#c9c7bc",
  ink: "#111310", text: "#1a1c1a", soft: "#3d403e", dim: "#5a5d5a", lime: "#bef23c", limeInk: "#476b00",
  body: "#f1f0ea", shade: "#d6d4c9", deep: "#bdbbb0", hi: "#ffffff",
  key: "#2b2d2c", keyHi: "#4f5250", keyLo: "#1a1c1b", glass: "#1d1f21", off: "#0c0e0d",
  night: "#181b22", wall: "#262a35", cream: "#f5f4ee", grey: "#c3c3ba",
};
/** The launcher's ten accents (src/design.h DS_ACCENT), in its order: lime,
 * green, teal, blue, purple, pink, red, orange, yellow, silver */
export const ACCENTS = ["#bef23c", "#5ee08a", "#3fd4c0", "#74b0ff", "#b59bff", "#ff94c8", "#ff7a70", "#ffa04d", "#ffd84d", "#d3d5cf"];

export const mk = (w: number, h: number) => {
  const v = document.createElement("canvas");
  v.width = w;
  v.height = h;
  return v;
};

/* ---------- drawing on a 1 px grid ---------- */
/** A rectangle with its corners rounded on the pixel grid (rt top, rb bottom) */
export function rr(c: Ctx, x: number, y: number, w: number, h: number, rt: number, rb: number, col: string) {
  c.fillStyle = col;
  for (let j = 0; j < h; j++) {
    let ins = 0;
    if (j < rt) {
      const d = rt - j - 0.5;
      ins = Math.round(rt - Math.sqrt(Math.max(0, rt * rt - d * d)));
    } else if (j >= h - rb) {
      const d = j - (h - rb) + 0.5;
      ins = Math.round(rb - Math.sqrt(Math.max(0, rb * rb - d * d)));
    }
    c.fillRect(x + ins, y + j, w - 2 * ins, 1);
  }
}
export function disc(c: Ctx, cx: number, cy: number, r: number, col: string) {
  c.fillStyle = col;
  for (let y = Math.floor(cy - r); y <= Math.ceil(cy + r); y++)
    for (let x = Math.floor(cx - r); x <= Math.ceil(cx + r); x++)
      if ((x + 0.5 - cx) ** 2 + (y + 0.5 - cy) ** 2 <= r * r) c.fillRect(x, y, 1, 1);
}
function crossShape(c: Ctx, cx: number, cy: number, half: number, arm: number, col: string) {
  c.fillStyle = col;
  c.fillRect(Math.round(cx - half), Math.round(cy - arm), Math.round(2 * half), Math.round(2 * arm));
  c.fillRect(Math.round(cx - arm), Math.round(cy - half), Math.round(2 * arm), Math.round(2 * half));
}
/** Rows of characters, each mapped to a colour ('.' and unmapped are clear) */
export function bitmap(c: Ctx, rows: string[], x: number, y: number, map: Record<string, string>) {
  rows.forEach((r, j) => {
    for (let i = 0; i < r.length; i++) {
      const col = map[r[i]];
      if (col) {
        c.fillStyle = col;
        c.fillRect(x + i, y + j, 1, 1);
      }
    }
  });
}
const GLYPH: Record<string, string[]> = {
  A: [".#.", "#.#", "###", "#.#", "#.#"], B: ["##.", "#.#", "##.", "#.#", "##."],
  X: ["#.#", "#.#", ".#.", "#.#", "#.#"], Y: ["#.#", "#.#", ".#.", ".#.", ".#."],
};
/** A 3 x 5 pixel font for the few words drawn into the world */
const FONT3: Record<string, string[]> = {
  r: ["...", "##.", "#.#", "#..", "#.."], o: ["...", ".#.", "#.#", "#.#", ".#."], m: ["...", "##.", "###", "#.#", "#.#"],
  s: ["...", ".##", ".#.", "..#", "##."], P: ["##.", "#.#", "##.", "#..", "#.."], "2": ["##.", "..#", ".#.", "#..", "###"],
};
export function word3(c: Ctx, s: string, x: number, y: number, col: string) {
  [...s].forEach((ch, i) => FONT3[ch] && bitmap(c, FONT3[ch], x + i * 4, y, { "#": col }));
}

/* ---------- the R36S, from tools/build-r36s-model.py's measured places ---------- */
export const OX = 3, OY = 1;
/** The lit screen in the sprite */
export const SCR = { x: OX + 5, y: OY + 2.05, w: 70, h: 52.5 };
export const R36_W = 86, R36_H = 122;
/** Where its keys are in the sprite, for the tour's lights and the remap's glow */
export const KEYS: Record<string, [number, number, number]> = {
  a: [OX + 73.6, OY + 73.6, 5], b: [OX + 65.6, OY + 81.6, 5], x: [OX + 65.6, OY + 65.6, 5], y: [OX + 57.6, OY + 73.6, 5],
  dpad: [OX + 15, OY + 73, 12], fn: [OX + 40, OY + 82.4, 5], select: [OX + 32.6, OY + 89.9, 5], start: [OX + 47.4, OY + 89.9, 5],
  ls: [OX + 13.7, OY + 98.1, 12], rs: [OX + 66.3, OY + 98.1, 12], grille: [OX + 40, OY + 70, 10],
};
export type R36State = {
  dpad?: "up" | "down" | "left" | "right"; a?: boolean; b?: boolean; x?: boolean; y?: boolean;
  fn?: boolean; select?: boolean; start?: boolean; ls?: [number, number]; rs?: [number, number]; vol?: boolean;
};
const spriteCache = new Map<string, HTMLCanvasElement>();
export function r36s(st: R36State = {}) {
  const k = JSON.stringify(st);
  const hit = spriteCache.get(k);
  if (hit) return hit;
  const v = mk(R36_W, R36_H), c = v.getContext("2d")!;
  // side keys: POWER left, the volume rocker right
  rr(c, OX - 2, OY + 16, 4, 8, 1, 1, C.ink); rr(c, OX - 1, OY + 17, 2, 6, 0, 0, C.edge);
  rr(c, OX + 78, OY + 13, 4, 14, 1, 1, C.ink); rr(c, OX + 79, OY + 14, 2, 12, 0, 0, C.edge);
  if (st.vol) { c.fillStyle = C.deep; c.fillRect(OX + 79, OY + 14, 1, 12); }
  // body: outline, shade (right and bottom), face, light edge
  rr(c, OX, OY, 80, 119, 3, 6, C.ink);
  rr(c, OX + 1, OY + 1, 78, 117, 2, 5, C.shade);
  rr(c, OX + 1, OY + 1, 76, 114, 2, 5, C.body);
  c.fillStyle = C.hi; c.fillRect(OX + 3, OY + 1, 72, 1); c.fillRect(OX + 1, OY + 4, 1, 104);
  // glass, and the screen in it
  rr(c, OX + 2, OY + 1, 76, 56, 2, 1, C.glass);
  c.fillStyle = "#2f3235"; c.fillRect(OX + 3, OY + 1, 72, 1); c.fillRect(OX + 2, OY + 3, 1, 52);
  c.fillStyle = C.off; c.fillRect(OX + 5, OY + 2, 70, 53);
  c.fillStyle = C.shade; c.fillRect(OX + 2, OY + 59, 75, 1);
  // speaker grille between the d-pad and A B X Y
  const rows: [number, number[]][] = [[65, [5, 2, 5]], [69, [2, 5, 2]], [73, [5, 2, 5]]];
  rows.forEach(([y, lens]) => [34.4, 40, 45.6].forEach((x, i) => {
    c.fillStyle = C.soft; c.fillRect(Math.round(OX + x - lens[i] / 2), OY + y, lens[i], 1);
    c.fillStyle = C.hi; c.fillRect(Math.round(OX + x - lens[i] / 2), OY + y + 1, lens[i], 1);
  }));
  // d-pad
  const dx = OX + 15, dy = OY + 73, half = 10.75, arm = 3.75;
  crossShape(c, dx + 0.5, dy + 0.8, half + 1, arm + 1, C.deep);
  crossShape(c, dx, dy, half + 1, arm + 1, C.ink);
  crossShape(c, dx, dy, half, arm, C.key);
  c.fillStyle = C.keyHi;
  c.fillRect(Math.round(dx - arm), Math.round(dy - half), Math.round(2 * arm), 1);
  c.fillRect(Math.round(dx - half), Math.round(dy - arm), Math.round(half - arm), 1);
  c.fillRect(Math.round(dx - half), Math.round(dy - arm), 1, Math.round(2 * arm));
  if (st.dpad) {
    c.fillStyle = C.keyLo;
    const r = { up: [dx - arm, dy - half, 2 * arm, half - arm], down: [dx - arm, dy + arm, 2 * arm, half - arm],
      left: [dx - half, dy - arm, half - arm, 2 * arm], right: [dx + arm, dy - arm, half - arm, 2 * arm] }[st.dpad];
    c.fillRect(Math.round(r[0]), Math.round(r[1]), Math.round(r[2]), Math.round(r[3]));
  }
  c.fillStyle = "#7d807d";
  [[0, -1], [0, 1], [-1, 0], [1, 0]].forEach(([ax, ay]) => {
    const tx = Math.round(dx + ax * 7.5), ty = Math.round(dy + ay * 7.5);
    c.fillRect(tx, ty, 1, 1);
    if (ay) c.fillRect(tx - 1, ty - ay, 3, 1); else c.fillRect(tx - ax, ty - 1, 1, 3);
  });
  disc(c, dx, dy, 2, "#232524");
  // round keys
  const key = (x: number, y: number, down?: boolean, g?: string, gc?: string) => {
    disc(c, x + 0.4, y + 0.7, 4.4, C.deep);
    disc(c, x, y, 4.5, C.ink);
    disc(c, x, y, 3.6, down ? C.keyLo : C.key);
    if (!down) { disc(c, x - 0.7, y - 0.7, 2.6, C.keyHi); disc(c, x + 0.2, y + 0.2, 2.7, C.key); }
    if (g && gc) bitmap(c, GLYPH[g], Math.round(x - 1.5), Math.round(y - 2.5) + (down ? 1 : 0), { "#": gc });
  };
  const ax = OX + 65.6, ay = OY + 73.6;
  key(ax + 8, ay, st.a, "A", "#ec8a80"); key(ax, ay + 8, st.b, "B", "#ecc65e");
  key(ax, ay - 8, st.x, "X", "#8fadef"); key(ax - 8, ay, st.y, "Y", "#8fd488");
  key(OX + 40, OY + 82.4, st.fn); key(OX + 32.6, OY + 89.9, st.select); key(OX + 47.4, OY + 89.9, st.start);
  c.fillStyle = C.dim; c.fillRect(OX + 40, OY + 90, 1, 1);
  // the sticks: a grey ring, the black well, the cap (tilted toward an edge)
  ([[13.7, st.ls], [66.3, st.rs]] as [number, [number, number] | undefined][]).forEach(([x, tilt]) => {
    const cx = OX + x, cy = OY + 98.1, [tx, ty] = tilt || [0, 0];
    disc(c, cx + 0.5, cy + 0.9, 11.4, C.deep);
    disc(c, cx, cy, 11.4, C.ink);
    disc(c, cx, cy, 10.6, C.raised);
    disc(c, cx - 0.8, cy - 0.8, 9.4, C.surface); disc(c, cx, cy, 9.4, C.raised);
    disc(c, cx, cy, 8.3, "#141615");
    disc(c, cx + tx, cy + ty, 7.2, C.ink);
    disc(c, cx + tx, cy + ty, 6.5, "#323433");
    disc(c, cx + tx - 0.9, cy + ty - 0.9, 5.2, "#55585a");
    disc(c, cx + tx, cy + ty, 5.2, "#2a2c2b");
    disc(c, cx + tx, cy + ty, 2.2, "#232524");
  });
  spriteCache.set(k, v);
  return v;
}

/* ---------- the GKD Pixel 2, 1 px a millimetre (about 63 x 83), from its render ---------- */
export const P2 = { w: 64, h: 84, scr: { x: 9, y: 7, w: 46, h: 34.5 } };
let p2Sprite: HTMLCanvasElement | null = null;
export function pixel2() {
  if (p2Sprite) return p2Sprite;
  const v = mk(P2.w, P2.h), c = v.getContext("2d")!;
  rr(c, 0, 0, 64, 84, 5, 7, "#2c3a12");
  rr(c, 1, 1, 62, 82, 4, 6, "#7f9c2a");
  rr(c, 1, 1, 60, 80, 4, 6, "#c3d97e");
  c.fillStyle = "#dbe9a8"; c.fillRect(5, 1, 52, 1); c.fillRect(1, 6, 1, 66);
  rr(c, 5, 4, 54, 41, 2, 2, "#1a1c1b");
  c.fillStyle = "#34383a"; c.fillRect(6, 5, 52, 1);
  c.fillStyle = C.off; c.fillRect(9, 7, 46, 35);
  c.fillStyle = "#6f7a5a"; c.fillRect(26, 43, 12, 1);
  // d-pad, A B X Y, the two small keys
  crossShape(c, 15, 60, 8, 3, "#5c605f"); crossShape(c, 15, 59.5, 7.5, 2.6, "#a3a6a4");
  disc(c, 15, 59.5, 1.4, "#7f8381");
  [[49, 52], [55, 58], [43, 58], [49, 64]].forEach(([x, y]) => { disc(c, x, y, 3.4, "#5c605f"); disc(c, x - 0.3, y - 0.3, 2.7, "#a9acaa"); });
  rr(c, 23, 68, 17, 7, 3, 3, "#a8c06a");
  disc(c, 27.5, 71.5, 2.3, "#8d918f"); disc(c, 35.5, 71.5, 2.3, "#8d918f");
  c.fillStyle = "#8aa848"; for (let i = 0; i < 4; i++) c.fillRect(26 + i * 3, 54, 2, 3);
  p2Sprite = v;
  return v;
}

/* ---------- the laptop: closed, opening in three frames, open ---------- */
export const LAP = { w: 74, h: 50, scr: { x: 10, y: 3, w: 54, h: 35 }, port: { x: 0, y: 45 } };
const lapCache: HTMLCanvasElement[] = [];
/** open: 0 closed, 1 and 2 the lid rising, 3 open */
export function laptop(open: number) {
  const o = clamp(Math.round(open), 0, 3);
  if (lapCache[o]) return lapCache[o];
  const v = mk(LAP.w, LAP.h), c = v.getContext("2d")!;
  // the base
  rr(c, 0, 41, 74, 9, 0, 2, C.ink); rr(c, 1, 42, 72, 7, 0, 1, "#cfcdc2");
  c.fillStyle = C.surface; c.fillRect(1, 42, 72, 1);
  c.fillStyle = "#b3b1a6"; c.fillRect(1, 47, 72, 1);
  c.fillStyle = "#a9a79c"; c.fillRect(30, 43, 14, 1);
  c.fillStyle = C.ink; c.fillRect(0, 44, 1, 2);
  if (o === 0) {
    // the lid down on the base: a thin slab, its back toward us
    rr(c, 1, 38, 72, 4, 1, 0, C.ink); rr(c, 2, 39, 70, 3, 0, 0, "#3a3d40");
    c.fillStyle = "#55595c"; c.fillRect(3, 39, 68, 1);
  } else {
    const h = [0, 12, 27, 42][o], top = 42 - h;
    rr(c, 6, top, 62, h, 2, 0, C.ink); rr(c, 7, top + 1, 60, h - 1, 1, 0, "#34373a");
    c.fillStyle = "#4a4d50"; c.fillRect(8, top + 1, 58, 1);
    if (o === 3) { c.fillStyle = C.off; c.fillRect(10, 3, 54, 35); c.fillStyle = "#6b6e6c"; c.fillRect(37, 1, 1, 1); }
    else { c.fillStyle = "#26292c"; c.fillRect(10, top + 3, 54, h - 7); }
  }
  lapCache[o] = v;
  return v;
}

/* ---------- small things ---------- */
type Icon = [string[], Record<string, string>];
export const ICONS: Record<string, Icon> = {
  cart: [["#########", "#RRRRRRR#", "#RLLLLLR#", "#RLLLLLR#", "#RRRRRRR#", "#GGGGGGG#", "#G#G#G#G#", "#########"],
    { "#": C.ink, R: "#8f918e", L: C.lime, G: "#6b6e6c" }],
  disc: [["..#####..", ".#SHHSS#.", "#SHSSSSS#", "#SSS#SSS#", "#SS#.#SS#", "#SSS#SSS#", "#SSSSSSS#", ".#SSSSS#.", "..#####.."],
    { "#": C.ink, S: "#c4ccd6", H: "#ffffff" }],
  note: [["....###.", "....#LL#", "....#.##", "....#...", "....#...", ".####...", "#LLL#...", "#LLL#...", ".###...."],
    { "#": C.ink, L: "#e090a0" }],
  drive: [[".##########.", "#SSSSSSSSSS#", "#SSSSSSSSLS#", "#SSSSSSSSSS#", "############", "#DDDDDDDDDD#", "#D#D#D#D#DD#", ".##########."],
    { "#": C.ink, S: "#e6e4da", L: C.lime, D: "#9a9c9b" }],
  folder: [["####.......", "#YYY#######", "#YYYYYYYYY#", "#WWWWWWWWW#", "#WWWWWWWWW#", "#WWWWWWWWW#", "#WWWWWWWWW#", "###########"],
    { "#": C.ink, Y: "#d9a63e", W: "#f2d27a" }],
  trophy: [["#########", "#YYYYYYY#", "##YWYYYY##", "#.#YYYYY#.#", ".##YYYYY##.", "...#YYY#...", "....#Y#....", "....#Y#....", "...#####...", "...#BBB#...", "...#####..."],
    { "#": C.ink, Y: "#f2c43c", W: "#fff3b0", B: "#8a5a3b" }],
  shield: [["#########", "#SSSSSSS#", "#SWSSSSS#", "#SSSSSSS#", "#SSSSSSS#", ".#SSSSS#.", ".#SSSSS#.", "..#SSS#..", "...###..."],
    { "#": C.ink, S: "#5ec8f2", W: "#c9eefc" }],
  tick: [["......##", ".....##.", "##..##..", ".####...", "..##...."], { "#": C.lime }],
  card: [["..######", ".#WWWWW#", "#WWWWWW#", "#WWWWWW#", "#WWWWWW#", "#WWWWWW#", "#WWWWWW#", "#WWWWWW#", "########"],
    { "#": C.ink, W: "#2b2d2c" }],
  arrow: [["..#..", "..#..", "..#..", "#####", ".###.", "..#.."], { "#": C.lime }],
  tray: [["#.......#", "#.......#", "#########"], { "#": C.cream }],
  cursor: [["#....", "##...", "#W#..", "#WW#.", "#WWW#", "#WW##", "##.#.", "...#."], { "#": C.ink, W: C.surface }],
  crate: [["############", "#BBBBBBBBBB#", "#B#BBBBBB#B#", "#BB#BBBB#BB#", "#BBB#BB#BBB#", "#BBBB##BBBB#", "#BBB#BB#BBB#", "############"],
    { "#": "#3e271a", B: "#b07a4a" }],
  plug: [[".#.#.", ".#.#.", "#####", "#GGG#", "#GGG#", ".###.", "..#..", "..#.."], { "#": C.ink, G: "#e6e4da" }],
  star: [["...#...", "..#W#..", "##WWW##", ".#WWW#.", ".#W#W#.", "#.....#"], { "#": "#f2c43c", W: "#fff3b0" }],
};
const iconCache: Record<string, HTMLCanvasElement> = {};
export function icon(name: string) {
  if (iconCache[name]) return iconCache[name];
  const [rows, map] = ICONS[name];
  const v = mk(Math.max(...rows.map((r) => r.length)), rows.length);
  bitmap(v.getContext("2d")!, rows, 0, 0, map);
  return (iconCache[name] = v);
}
/** A game box on the wall shelf: a plain spine in one of the shelf's colours */
export function box(c: Ctx, x: number, y: number, col: string) {
  c.fillStyle = C.ink; c.fillRect(x, y, 5, 8);
  c.fillStyle = col; c.fillRect(x + 1, y + 1, 3, 6);
  c.fillStyle = "rgba(255,255,255,.35)"; c.fillRect(x + 1, y + 1, 1, 6);
}
export function sparkle(c: Ctx, x: number, y: number, f: number, q: number, col: string) {
  const pts = [[[0, 0]], [[0, 0], [1, 0], [-1, 0], [0, 1], [0, -1]],
    [[1, 0], [-1, 0], [0, 1], [0, -1], [2, 0], [-2, 0], [0, 2], [0, -2]],
    [[2, 0], [-2, 0], [0, 2], [0, -2], [1, 1], [-1, -1], [1, -1], [-1, 1]], [[0, 0]]][f];
  if (!pts) return;
  c.fillStyle = col;
  pts.forEach(([a, b]) => c.fillRect(Math.round(x / q) * q + a * q, Math.round(y / q) * q + b * q, q, q));
}

/* ---------- Zyper's head: res/web/zyper.svg's polygons on a pixel grid ---------- */
const ZYP: [string, number[]][] = [
  ["#969998", [-60.1, -108.1, 93.5, -81, 101, -43.1, 85.7, 43.5, -95.5, 11.6, -80.2, -75.1]],
  ["#525658", [-60.1, -108.1, 93.5, -81, 101, -43.1, 95.8, -13.6, 65.3, -25, 35.6, -40.4, 7, -39.4, -19.6, -50.2, -52.8, -45.9, -85.4, -45.5, -80.2, -75.1]],
  ["#525658", [-31.9, -107.2, -76.5, -119.1, -104, -89.4, -108.6, -29.3, -87.1, -35.7, -66.4, -72.6]],
  ["#525658", [87.2, -45.5, 94.1, -3.7, 112, 9.6, 128.4, -48.5, 112.6, -85.8, 66.6, -89.8]],
  ["#de929e", [-50.3, -106.3, -75.5, -112.8, -92.2, -87.3, -88.5, -62.3, -70.2, -85.5]],
  ["#de929e", [95.2, -56.3, 104.5, -28.3, 116.5, -50.5, 109.6, -80.2, 83.6, -82.7]],
  ["#e4e2d8", [-0.5, -48.8, 17.2, -45.7, 19.5, -6.7, -16, -13]],
  ["#111310", []],
  ["#111310", []],
  ["#e4e2d8", [-1.2, -51, -10.9, -64.9, -41.7, -74.4, -67.1, -68.7, -82.4, -51.1, -74.8, -47.7, -57, -56.8, -35.3, -52.9, -12.4, -44.8]],
  ["#e4e2d8", [28.4, -45.8, 52.7, -45.5, 74.4, -41.7, 88, -27.1, 96.3, -27.7, 87.9, -49.5, 66, -63.5, 33.8, -65.1, 19.9, -55.4]],
  ["#e4e2d8", [2.1, -11.8, 31.6, -6.6, 64, 17.4, 81.7, 55, 75.4, 90.5, 56.1, 119.6, 32, 129.5, 18, 116.9, -2.9, 131.5, -21.2, 120.2, -42.3, 124.5, -56.9, 103.7, -74.4, 110.8, -93.6, 93.2, -101.8, 59.2, -95.6, 23.8, -66, -5.5, -27.5, -17]],
  ["#111310", [-47, 36.4, 31.8, 50.3, 29.4, 57.5, 25.3, 64.1, 19.5, 69.6, 12.3, 73.8, 4.1, 76.5, -4.6, 77.5, -13.5, 76.8, -22.2, 74.4, -30.1, 70.5, -36.8, 65.2, -42.1, 58.8, -45.7, 51.6, -47.4, 44]],
  ["#111310", [-21.2, -17.9, 26.1, -9.6, 25.6, 4.5, 11.4, 16.2, -16.2, 11.4, -25.6, -4.5]],
  ["#d67692", [-13.3, 52.5, 18.2, 58, 11.2, 97.4, 9.6, 102.2, 6.6, 106.2, 2.5, 109, -2.3, 110.5, -7.3, 110.4, -12, 108.8, -16, 105.8, -18.9, 101.7, -20.4, 96.9, -20.3, 91.9]],
];
const headCache: Record<string, HTMLCanvasElement> = {};
/** Zyper's head n pixels wide: each pixel the colour most of its 4 x 4 samples
 * land on (his nose, mouth and tongue win early so they never drop out), pixel
 * eyes (2 x 3 with a light pixel, or a dash when shut), a dark outline */
export function zyperHead(n: number, blink = false, pant = false) {
  const key = `${n}${blink ? "b" : ""}${pant ? "p" : ""}`;
  if (headCache[key]) return headCache[key];
  const VX = -114.6, VY = -125.1, VW = 248.9, VH = 262.6, u = VW / n, hgt = Math.round(VH / u);
  const polys = ZYP.map(([col, a], i) => ({ col, i, pts: pant && i === 14 ? a.map((v, j) => (j % 2 ? v + u : v)) : a }))
    .filter((p) => p.pts.length);
  const inside = (pts: number[], x: number, y: number) => {
    let r = false;
    for (let i = 0, j = pts.length - 2; i < pts.length; j = i, i += 2) {
      const xi = pts[i], yi = pts[i + 1], xj = pts[j], yj = pts[j + 1];
      if (yi > y !== yj > y && x < ((xj - xi) * (y - yi)) / (yj - yi) + xi) r = !r;
    }
    return r;
  };
  const g: (string | null)[][] = [];
  for (let py = 0; py < hgt; py++) {
    const row: (string | null)[] = [];
    for (let px = 0; px < n; px++) {
      const cnt: Record<string, number> = {};
      let cov = 0;
      for (let sy = 0; sy < 4; sy++) for (let sx = 0; sx < 4; sx++) {
        const x = VX + (px + (sx + 0.5) / 4) * u, y = VY + (py + (sy + 0.5) / 4) * u;
        let top: string | null = null;
        for (const p of polys) if (inside(p.pts, x, y)) top = p.col;
        if (top) { cnt[top] = (cnt[top] || 0) + 1; cov++; }
      }
      let col: string | null = null;
      if (cov >= 7) {
        col = Object.keys(cnt).sort((a, b) => cnt[b] - cnt[a])[0];
        if ((cnt["#111310"] || 0) >= 4) col = "#111310";
        else if ((cnt["#d67692"] || 0) >= 5) col = "#d67692";
      }
      row.push(col);
    }
    g.push(row);
  }
  const big = n >= 30;
  [[-27.7, -27.2, -1], [35.3, -16.1, 1]].forEach(([ex, ey, side]) => {
    const cx = (ex - VX) / u + side * 0.7, cy = (ey - VY) / u - 0.6;
    const set = (x: number, y: number, col: string) => { if (g[y] && g[y][x]) g[y][x] = col; };
    if (blink) {
      const y = Math.round(cy), x0 = Math.round(cx - (big ? 1.5 : 1));
      for (let x = x0; x < x0 + (big ? 3 : 2); x++) set(x, y, "#111310");
      if (big) set(x0 + (side < 0 ? 0 : 2), y - 1, "#111310");
    } else {
      const x0 = Math.round(cx - 1), y0 = Math.round(cy - (big ? 1.5 : 1));
      for (let y = y0; y < y0 + (big ? 3 : 2); y++) for (let x = x0; x < x0 + 2; x++) set(x, y, "#111310");
      if (big) set(x0, y0, "#f5f4ee");
    }
  });
  const v = mk(n + 2, hgt + 2), c = v.getContext("2d")!;
  const on = (x: number, y: number) => y >= 0 && y < hgt && x >= 0 && x < n && g[y][x];
  c.fillStyle = "#2b2d2c";
  for (let y = -1; y <= hgt; y++) for (let x = -1; x <= n; x++)
    if (!on(x, y) && (on(x - 1, y) || on(x + 1, y) || on(x, y - 1) || on(x, y + 1))) c.fillRect(x + 1, y + 1, 1, 1);
  for (let y = 0; y < hgt; y++) for (let x = 0; x < n; x++) {
    const col = g[y][x];
    if (col) { c.fillStyle = col; c.fillRect(x + 1, y + 1, 1, 1); }
  }
  return (headCache[key] = v);
}

/* ---------- Zyper whole: src/stickhero.c's Try It hero ---------- */
export const SHW = 48, SHH = 42;
const SHCELL = 3.2, SHSCALE = 0.76;
/** cap, coat, beard, pink, ink, tongue, and the cell round him (src/zypermark.h ZS_RGB) */
const SHRGB = [null, "#525658", "#969998", "#e4e2d8", "#de929e", "#111310", "#d67692", "#2b2d2c"];
type Pt = [number, number];
const SHP: Record<string, Pt[]> = {
  BODY: [[-50, -14], [-46, -27], [22, -30], [36, -18], [32, 2], [-34, 4], [-46, -2]],
  TAIL: [[-4, 2], [-9, -20], [-2, -23], [5, -1]],
  NECK: [[12, -28], [30, -50], [46, -42], [36, -14]],
  LEG_UP: [[-6, -3], [6, -3], [5, 18], [-5, 18]],
  LEG_LO: [[-5, 15], [5, 15], [6, 29], [9, 34], [-6, 34]],
  SKULL: [[-8, -10], [-4, -24], [20, -26], [28, -16], [28, 2], [-6, 4]],
  CAP: [[-4, -24], [20, -26], [28, -16], [26, -11], [12, -9], [-8, -10]],
  MUZZLE: [[22, -10], [46, -9], [50, -2], [48, 3], [22, 4]],
  BEARD: [[16, 2], [48, 2], [46, 14], [40, 24], [33, 18], [27, 27], [19, 16]],
  BROW: [[8, -13], [20, -18], [33, -13], [36, -6], [30, -7], [22, -11], [10, -9]],
  NOSE: [[45, -11], [51, -9], [52, -3], [46, -3]],
  MOUTH: [[28, 4], [44, 4], [37, 10]],
  TONGUE: [[33, 5], [41, 5], [40.5, 15], [37, 17], [33.5, 15]],
  EAR: [[-8, 2], [4, -2], [8, 4], [4, 20], [-4, 22], [-9, 14]],
  EAR_PINK: [[-1, 4], [4, 4], [3, 15], [-1, 17]],
};
type Mat = { a: number; b: number; c: number; d: number; e: number; f: number };
const mMove = (m: Mat, x: number, y: number): Mat => ({ ...m, e: m.e + m.a * x + m.c * y, f: m.f + m.b * x + m.d * y });
const mSize = (m: Mat, sx: number, sy: number): Mat => ({ ...m, a: m.a * sx, b: m.b * sx, c: m.c * sy, d: m.d * sy });
const mTurn = (m: Mat, r: number): Mat => {
  const co = Math.cos(r), si = Math.sin(r);
  return { a: m.a * co + m.c * si, b: m.b * co + m.d * si, c: m.c * co - m.a * si, d: m.d * co - m.b * si, e: m.e, f: m.f };
};
function shShape(g: number[][], m: Mat, pts: Pt[], col: number) {
  const xs = pts.map(([x, y]) => m.a * x + m.c * y + m.e), ys = pts.map(([x, y]) => m.b * x + m.d * y + m.f), n = pts.length;
  const c0 = Math.max(0, Math.floor(Math.min(...xs))), c1 = Math.min(SHW - 1, Math.floor(Math.max(...xs)));
  const r0 = Math.max(0, Math.floor(Math.min(...ys))), r1 = Math.min(SHH - 1, Math.floor(Math.max(...ys)));
  for (let cy = r0; cy <= r1; cy++) for (let cx = c0; cx <= c1; cx++) {
    let inn = 0;
    for (const [qx, qy] of [[0.25, 0.25], [0.75, 0.25], [0.25, 0.75], [0.75, 0.75]]) {
      const px = cx + qx, py = cy + qy;
      let odd = false;
      for (let i = 0, j = n - 1; i < n; j = i++) if (ys[i] > py !== ys[j] > py && px < ((xs[j] - xs[i]) * (py - ys[i])) / (ys[j] - ys[i]) + xs[i]) odd = !odd;
      inn += odd ? 1 : 0;
    }
    if (inn >= 2) g[cy][cx] = col;
  }
}
export type HeroPose = {
  duck?: number; pitch?: number; ear?: number; wag?: number; pant?: number; shut?: boolean; breath?: number;
  /** in the air (jt: how far through the jump, 0 to 1); no scene walks him */
  air?: boolean; jy?: number; jt?: number; squash?: number;
};
/** Zyper from his side, as src/zyperbody.c's zy_body draws Try It's hero (lying down with his back legs
 * back, and zy_outline's cell round him); `now` in seconds (his tail) */
export function zyperHero(pose: HeroPose, now: number) {
  const { duck = 0, pitch = 0, ear = 0, wag = 0, pant = 0, shut = false, breath = 0, air = false, jy = 0, jt = 0.5, squash = 1 } = pose;
  const g = Array.from({ length: SHH }, () => new Array<number>(SHW).fill(0));
  const lie = duck * 1.45;
  let fn = 0, ff = 0, bn = 0, bf = 0;
  if (air) { fn = ff = -0.95; bn = bf = 0.85; }
  // lying down: his front legs reach out before him and his back legs go back behind him, as a dog lies
  fn -= lie; ff -= lie; bn += lie * 0.92; bf += lie * 0.92;
  let hipH = 34 * Math.cos(lie);
  if (duck > 0) for (const tn of [fn, ff, bn, bf]) for (const [x, y] of SHP.LEG_LO) hipH = Math.max(hipH, x * Math.sin(tn) + y * Math.cos(tn) - 2);
  const bob = air ? 0 : Math.sin(((now * 1000) % 2400) / 2400 * 2 * Math.PI) * 0.8 * (1 - duck);
  let m: Mat = { a: 1, b: 0, c: 0, d: 1, e: 0, f: 0 };
  m = mMove(m, SHW / 2, SHH - 1); m = mSize(m, 1 / SHCELL, 1 / SHCELL);
  m = mMove(m, 0, -jy);
  m = mSize(m, SHSCALE, SHSCALE * squash * (1 - breath * 0.03));
  m = mTurn(mMove(m, 0, -hipH + bob), air ? (jt - 0.5) * 0.24 : 0);
  const leg = (hip: number, rad: number, far: boolean) => {
    const k = mTurn(mMove(m, hip, -2), rad);
    shShape(g, k, SHP.LEG_UP, far ? 1 : 2); shShape(g, k, SHP.LEG_LO, far ? 2 : 3);
  };
  leg(30, ff, true); leg(-30, bf, true);
  shShape(g, mTurn(mMove(m, -44, -24), -0.15 + Math.sin(((now * 1000) % 100000) * 0.022) * 0.5 * wag), SHP.TAIL, 2);
  shShape(g, m, SHP.BODY, 2); shShape(g, m, SHP.NECK, 2);
  leg(24, fn, false); leg(-36, bn, false);
  let part = mTurn(mMove(m, 33, -43), -pitch * 0.55 + duck * 0.12);
  part = mSize(part, 1.14, 1.14);
  shShape(g, part, SHP.SKULL, 2); shShape(g, part, SHP.CAP, 1); shShape(g, part, SHP.MUZZLE, 3); shShape(g, part, SHP.BEARD, 3);
  if (pant > 0.05) { shShape(g, part, SHP.MOUTH, 5); shShape(g, part, SHP.TONGUE.map(([x, y]): Pt => [x, 5 + (y - 5) * pant]), 6); }
  shShape(g, part, SHP.BROW, 3);
  if (shut) shShape(g, part, [[12.6, -4.6], [21.4, -4.6], [21.4, -2.2], [12.6, -2.2]], 5);
  else shShape(g, part, Array.from({ length: 12 }, (_, i): Pt => [17 + Math.cos((i / 12) * 2 * Math.PI) * 4.4, -4 + Math.sin((i / 12) * 2 * Math.PI) * 4.4]), 5);
  shShape(g, part, SHP.NOSE, 5);
  part = mTurn(mMove(part, 2, -24), ear * 1.2);
  shShape(g, part, SHP.EAR, 1); shShape(g, part, SHP.EAR_PINK, 4);
  // the cell round him: every empty cell beside a drawn one
  const on = (x: number, y: number) => y >= 0 && y < SHH && x >= 0 && x < SHW && g[y][x] > 0 && g[y][x] !== 7;
  for (let y = 0; y < SHH; y++) for (let x = 0; x < SHW; x++)
    if (!g[y][x] && (on(x - 1, y) || on(x + 1, y) || on(x, y - 1) || on(x, y + 1))) g[y][x] = 7;
  const v = mk(SHW, SHH), c = v.getContext("2d")!;
  for (let y = 0; y < SHH; y++) for (let x = 0; x < SHW; x++) {
    const col = SHRGB[g[y][x]];
    if (col) { c.fillStyle = col; c.fillRect(x, y, 1, 1); }
  }
  return v;
}

/* ---------- cables ---------- */
export type P = [number, number];
export function bezier(pts: [P, P, P, P], n: number): P[] {
  const [a, b, c2, d] = pts, out: P[] = [];
  for (let i = 0; i <= n; i++) {
    const k = i / n, u = 1 - k;
    out.push([u * u * u * a[0] + 3 * u * u * k * b[0] + 3 * u * k * k * c2[0] + k * k * k * d[0],
      u * u * u * a[1] + 3 * u * u * k * b[1] + 3 * u * k * k * c2[1] + k * k * k * d[1]]);
  }
  return out;
}
/** A cable drawn pixel by pixel up to `grow` (0 to 1) of its path */
export function cable(c: Ctx, path: P[], grow: number, col = C.key, hi = C.keyHi) {
  const n = Math.floor(path.length * clamp(grow, 0, 1));
  for (let i = 0; i < n; i++) {
    const [x, y] = path[i];
    c.fillStyle = col; c.fillRect(Math.round(x), Math.round(y), 2, 2);
    c.fillStyle = hi; c.fillRect(Math.round(x), Math.round(y), 1, 1);
  }
}
