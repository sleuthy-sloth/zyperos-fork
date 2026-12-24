/**
 * The handhelds ZyperOS runs on, in pixel art, one art pixel a millimetre, as
 * the R36S and TrimUI launch videos drew theirs: the Brick and the Smart Pro
 * (../trimui/pixel.ts, the TrimUI video's), the R36S and the GKD Pixel 2 (the R36S
 * video's, ../r36s/pixel.ts), and here the others, each from its own
 * src/device/<id>_model.c millimetres (its flat drawing's body, glass,
 * screen, keys and sticks, and its colours): the BatleXP G350, the Powkiddy
 * RGB20S, the TrimUI Brick Pro, the Anbernic RG35XX SP open flat, and the
 * TrimUI Smart Pro S, the Smart Pro's body (smartpros_model.c reads the
 * Smart Pro's measures) in its yellow (the site's model), and the R36S
 * card's kin in their site models' colours. The side keys and the shoulders
 * are left out, a clean outline, as the Brick's; the R36H Pro Max's red
 * shoulders wrap round its corners, as the Smart Pro's, and are drawn.
 *
 * Each comes with its sprite's size and its lit screen's rectangle in it, so
 * a video lays the launcher's own home over the screen (img/hh/home-<id>.png,
 * kit/README.md says how to shoot one). A new handheld: draw it here from its
 * model file, add it to HANDS, shoot its home.
 */
import { pixel2 as p2Sprite, P2, r36s as r36Sprite, SCR as R36SCR, R36_H, R36_W } from "../r36s/pixel";
import { brick, BRICK_H, BRICK_W, BSCR, C, disc, dpad, mk, roundKey, rr, smartpro, SP_H, SP_W, SSCR } from "../trimui/pixel";

export type Rect = { x: number; y: number; w: number; h: number };
export type Hand = { id: string; name: string; sprite: () => HTMLCanvasElement; w: number; h: number; scr: Rect };
type Keys = { cap: string; hi: string; lo: string; mark: string; shadow: string };
type Ctx = CanvasRenderingContext2D;

/** The sprite's margin round the body */
const M = 2;
/** A model's millimetres (from the body's middle, up positive) in the sprite */
const at = (w: number, h: number) => ({ x: (mx: number) => M + w / 2 + mx, y: (my: number) => M + h / 2 - my });

/** The body: its outline, its lower and right edge darker, the face, a light along its top and left */
function body(c: Ctx, w: number, h: number, rt: number, rb: number, hi: string, mid: string, lo: string) {
  rr(c, M, M, Math.round(w), Math.round(h), rt, rb, C.ink);
  rr(c, M + 1, M + 1, Math.round(w) - 2, Math.round(h) - 2, Math.max(0, rt - 1), Math.max(0, rb - 1), lo);
  rr(c, M + 1, M + 1, Math.round(w) - 4, Math.round(h) - 4, Math.max(0, rt - 1), Math.max(0, rb - 1), mid);
  c.fillStyle = hi; c.fillRect(M + rt + 1, M + 1, Math.round(w) - 2 * rt - 2, 1); c.fillRect(M + 1, M + rt + 1, 1, Math.round(h) - 2 * rb - 4);
}
/** The glass round the picture, and the picture's place (C.off: the video lays the home over it) */
function glass(c: Ctx, P: ReturnType<typeof at>, g: number[], s: number[], r: number, col: string): Rect {
  rr(c, Math.round(P.x(g[0] - g[2] / 2)), Math.round(P.y(g[1] + g[3] / 2)), Math.round(g[2]), Math.round(g[3]), r, r, col);
  c.fillStyle = "#2f3235"; c.fillRect(Math.round(P.x(g[0] - g[2] / 2)) + 2, Math.round(P.y(g[1] + g[3] / 2)), Math.round(g[2]) - 4, 1);
  const scr = { x: P.x(s[0] - s[2] / 2), y: P.y(s[1] + s[3] / 2), w: s[2], h: s[3] };
  c.fillStyle = C.off; c.fillRect(Math.round(scr.x), Math.round(scr.y), Math.round(scr.w), Math.round(scr.h));
  return scr;
}
/** A pill key (SELECT, START, FN): outline, cap, a light along its top */
function pill(c: Ctx, cx: number, cy: number, w: number, h: number, k: Keys) {
  const x = Math.round(cx - w / 2), y = Math.round(cy - h / 2), r = Math.floor(h / 2);
  rr(c, x - 1, y - 1, Math.round(w) + 2, Math.round(h) + 2, r + 1, r + 1, C.ink);
  rr(c, x, y, Math.round(w), Math.round(h), r, r, k.cap);
  c.fillStyle = k.hi; c.fillRect(x + r, y, Math.max(1, Math.round(w) - 2 * r), 1);
}
/** A stick in its well: the well, the cap, a light on the cap */
function stick(c: Ctx, cx: number, cy: number, well: number, cap: number, wellCol: string, k: Keys) {
  disc(c, cx, cy, well + 0.6, C.ink);
  disc(c, cx, cy, well, wellCol);
  disc(c, cx, cy, cap + 0.7, C.ink);
  disc(c, cx, cy, cap, k.cap);
  disc(c, cx - 0.8, cy - 0.8, cap - 1.6, k.hi);
  disc(c, cx, cy, cap - 1.8, k.cap);
}
/** Speaker holes: rows of single dots */
function grille(c: Ctx, x: number, y: number, cols: number, rows: number, col: string) {
  c.fillStyle = col;
  for (let j = 0; j < rows; j++) for (let i = 0; i < cols; i++) c.fillRect(Math.round(x + i * 2 + (j % 2)), Math.round(y + j * 2), 1, 1);
}
const cache = new Map<string, HTMLCanvasElement>();
const once = (id: string, w: number, h: number, draw: (c: Ctx) => void) => () => {
  let v = cache.get(id);
  if (!v) { v = mk(Math.ceil(w) + 2 * M, Math.ceil(h) + 2 * M); draw(v.getContext("2d")!); cache.set(id, v); }
  return v;
};

/* ---------- the BatleXP G350: src/device/g350_model.c, 81 x 128, warm grey, dark keys ---------- */
const G350 = { w: 81, h: 128 }, PG = at(G350.w, G350.h);
const GK: Keys = { cap: "#2d2f33", hi: "#4a4d52", lo: "#17181b", mark: "#a9abb0", shadow: "#8d867d" };
const G350_SCR = { x: PG.x(-35), y: PG.y(32 + 26.25), w: 70, h: 52.5 };
const g350 = once("g350", G350.w, G350.h, (c) => {
  body(c, 81, 128, 4, 4, "#d5cec5", "#c5bdb3", "#aea69c");
  // the curved bottom-right corner, Game Boy style
  rr(c, M + 61, M + 108, 20, 20, 0, 12, C.ink); rr(c, M + 61, M + 108, 19, 19, 0, 11, "#aea69c"); rr(c, M + 61, M + 107, 18, 18, 0, 11, "#c5bdb3");
  c.fillStyle = "#11130f"; c.fillRect(M + 79, M + 112, 2, 16); c.fillRect(M + 64, M + 126, 17, 2);
  glass(c, PG, [0, 32, 73.2, 55], [0, 32, 70, 52.5], 2, "#0a0b0d");
  dpad(c, PG.x(-22.7), PG.y(-16.9), 11.4, 3.75, undefined, GK);
  roundKey(c, PG.x(31.2), PG.y(-17), 4, false, "A", GK);
  roundKey(c, PG.x(23), PG.y(-25.2), 4, false, "B", GK);
  roundKey(c, PG.x(23), PG.y(-8.8), 4, false, "X", GK);
  roundKey(c, PG.x(14.8), PG.y(-17), 4, false, "Y", GK);
  roundKey(c, PG.x(0), PG.y(-8.8), 2.75, false, undefined, GK);
  pill(c, PG.x(-6.8), PG.y(-29.9), 8, 3, GK); pill(c, PG.x(6.8), PG.y(-29.9), 8, 3, GK);
  stick(c, PG.x(-21.6), PG.y(-44.8), 11.5, 7.7, "#a69e94", GK);
  stick(c, PG.x(21.6), PG.y(-44.8), 11.5, 7.7, "#a69e94", GK);
  // six slots of the speaker in the curved corner
  c.fillStyle = "#76787d"; for (let i = 0; i < 6; i++) c.fillRect(M + 64 + i * 2, M + 116 - i, 1, 5);
});

/* ---------- the Powkiddy RGB20S: src/device/rgb20s_model.c, 83 x 120, black, grey keys ---------- */
const RGB = { w: 83, h: 120 }, PR = at(RGB.w, RGB.h);
const RK: Keys = { cap: "#9c9ea1", hi: "#c4c6c9", lo: "#7c7e81", mark: "#2a2b2e", shadow: "#111214" };
const RGB_SCR = { x: PR.x(-35), y: PR.y(27 + 26.25), w: 70, h: 52.5 };
const rgb20s = once("rgb20s", RGB.w, RGB.h, (c) => {
  body(c, 83, 120, 5, 6, "#3a3b3e", "#2a2b2e", "#1c1d1f");
  glass(c, PR, [0, 27, 79.1, 61.1], [0, 27, 70, 52.5], 2, "#0a0b0d");
  stick(c, PR.x(-25.5), PR.y(-20.7), 7.7, 6, "#161719", RK);
  stick(c, PR.x(25.5), PR.y(-20.7), 7.7, 6, "#161719", RK);
  dpad(c, PR.x(-26.3), PR.y(-44.5), 11.2, 3.6, undefined, RK);
  roundKey(c, PR.x(34.2), PR.y(-44.8), 3.45, false, "A", RK);
  roundKey(c, PR.x(26.1), PR.y(-52.9), 3.45, false, "B", RK);
  roundKey(c, PR.x(26.2), PR.y(-36.4), 3.45, false, "X", RK);
  roundKey(c, PR.x(17.9), PR.y(-44.7), 3.45, false, "Y", RK);
  pill(c, PR.x(0), PR.y(-41.8), 10, 5, RK);
  roundKey(c, PR.x(-7.5), PR.y(-32.3), 3.6, false, undefined, RK);
  roundKey(c, PR.x(7.5), PR.y(-32.3), 3.6, false, undefined, RK);
  grille(c, PR.x(-6), PR.y(-52), 6, 3, "#111214");
});

/* ---------- the TrimUI Brick Pro: src/device/brickpro_model.c, 86 x 130, white ---------- */
const BP = { w: 86, h: 130 }, PB = at(BP.w, BP.h);
const BPK: Keys = { cap: "#8e8c8d", hi: "#b2b0b1", lo: "#6e6c6d", mark: "#eeeeea", shadow: "#b6b5b1" };
const BP_SCR = { x: PB.x(-40.15), y: PB.y(31.2 + 30.1), w: 80.3, h: 60.2 };
const brickpro = once("brickpro", BP.w, BP.h, (c) => {
  body(c, 86, 130, 2, 7, "#deddd9", "#d5d4d0", "#c7c6c2");
  glass(c, PB, [0, 31.2, 84, 65.9], [0, 31.2, 80.3, 60.2], 1, "#141414");
  dpad(c, PB.x(-25.7), PB.y(-17.3), 10.3, 3.9, undefined, BPK);
  roundKey(c, PB.x(33.25), PB.y(-17), 3.95, false, "A", BPK);
  roundKey(c, PB.x(25.8), PB.y(-24.45), 3.95, false, "B", BPK);
  roundKey(c, PB.x(25.8), PB.y(-9.55), 3.95, false, "X", BPK);
  roundKey(c, PB.x(18.35), PB.y(-17), 3.95, false, "Y", BPK);
  pill(c, PB.x(-6.05), PB.y(-8.3), 7, 3, BPK); pill(c, PB.x(6.05), PB.y(-8.3), 7, 3, BPK);
  stick(c, PB.x(-17.9), PB.y(-39.9), 7.3, 5.6, "#c2c1bd", BPK);
  stick(c, PB.x(17.9), PB.y(-39.9), 7.3, 5.6, "#c2c1bd", BPK);
  [-9.95, 0, 9.95].forEach((x) => roundKey(c, PB.x(x), PB.y(-56.75), 2.55, false, undefined, BPK));
  grille(c, PB.x(-36), PB.y(-52), 4, 3, "#9a9995"); grille(c, PB.x(29), PB.y(-52), 4, 3, "#9a9995");
});

/* ---------- the Anbernic RG35XX SP, open flat: src/device/rg35xxsp_model.c, 89 x 160.4, silver ---------- */
const SP35 = { w: 89, h: 160.4 }, PS = at(SP35.w, SP35.h);
const SK: Keys = { cap: "#9fa3a8", hi: "#c4c8cc", lo: "#84888d", mark: "#3a3d42", shadow: "#a8acb1" };
const SP35_SCR = { x: PS.x(-35), y: PS.y(44 + 26.25), w: 70, h: 52.5 };
const rg35xxsp = once("rg35xxsp", SP35.w, SP35.h, (c) => {
  // the lid above the hinge, the base under it: two bodies, a seam and the hinge between
  body(c, 89, 160, 3, 4, "#e2e4e7", "#d0d3d7", "#b8bcc1");
  c.fillStyle = C.ink; c.fillRect(M, Math.round(PS.y(0)), 89, 1);
  c.fillStyle = "#b8bcc1"; c.fillRect(M + 1, Math.round(PS.y(0)) - 2, 87, 2);
  rr(c, M + 8, Math.round(PS.y(0)) - 3, 73, 6, 2, 2, C.ink); rr(c, M + 9, Math.round(PS.y(0)) - 2, 71, 4, 1, 1, "#c2c5ca");
  glass(c, PS, [0, 44, 78.6, 59.9], [0, 44, 70, 52.5], 1, "#0a0b0d");
  dpad(c, PS.x(-20.7), PS.y(-33.6), 11.3, 4.1, undefined, SK);
  roundKey(c, PS.x(29.3), PS.y(-33.6), 4.4, false, "A", SK);
  roundKey(c, PS.x(21.2), PS.y(-41.7), 4.4, false, "B", SK);
  roundKey(c, PS.x(21.2), PS.y(-25.5), 4.4, false, "X", SK);
  roundKey(c, PS.x(13.1), PS.y(-33.6), 4.4, false, "Y", SK);
  roundKey(c, PS.x(0), PS.y(-16), 2.8, false, undefined, SK);
  roundKey(c, PS.x(-7.8), PS.y(-71.3), 3.1, false, undefined, SK);
  roundKey(c, PS.x(7.8), PS.y(-71.3), 3.1, false, undefined, SK);
  grille(c, PS.x(26), PS.y(-60), 5, 4, "#8f9398");
});

/* ---------- the TrimUI Smart Pro S: the Smart Pro's sprite in the S's yellow ---------- */
const YEL: Record<string, string> = { "#f1f0ea": "#e7b976", "#d6d4c9": "#c99a58", "#ffffff": "#f3d29e", "#c9c7bc": "#b88a4c" };
const smartpros = () => {
  let v = cache.get("smartpros");
  if (v) return v;
  const src = smartpro();
  v = mk(src.width, src.height);
  const c = v.getContext("2d")!;
  c.drawImage(src, 0, 0);
  const img = c.getImageData(0, 0, v.width, v.height), d = img.data;
  const hex = (i: number) => "#" + [d[i], d[i + 1], d[i + 2]].map((x) => x.toString(16).padStart(2, "0")).join("");
  for (let i = 0; i < d.length; i += 4) {
    const to = YEL[hex(i)];
    if (to && d[i + 3]) { d[i] = parseInt(to.slice(1, 3), 16); d[i + 1] = parseInt(to.slice(3, 5), 16); d[i + 2] = parseInt(to.slice(5, 7), 16); }
  }
  c.putImageData(img, 0, 0);
  cache.set("smartpros", v);
  return v;
};


/* ---------- the R36S card's kin, in their site models' colours: src/device/<id>_model.c ---------- */
const WK: Keys = { cap: "#2a2b2e", hi: "#4a4c50", lo: "#141517", mark: "#c9cbd0", shadow: "#b9b9b4" };
const WHITE = ["#f4f4f1", "#e5e5e1", "#d0d0cb"] as const;
const GREEN = ["#5cc09b", "#2c9a75", "#1f785a"] as const, GRK: Keys = { ...WK, shadow: "#1b6a50" };
const AMBER = ["#f6cc74", "#e2a63c", "#b98425"] as const, AMK: Keys = { ...WK, shadow: "#a87620" };
const RED: Keys = { cap: "#cc2f30", hi: "#ee6a5e", lo: "#8e1a1f", mark: "#ffb9a8", shadow: "#bfc0c6" };
/** The letters' own colours on dark keys, and on the red ones */
const ABXY = { A: "#ff6f64", B: "#f2cf4a", X: "#6fa8f4", Y: "#8fd45a" };
const ABXY_RED = { A: "#ffd0c4", B: "#ffd76a", X: "#c3ccff", Y: "#f4ee8c" };
/** A B X Y about their middle, d from it, each letter in its colour */
const face = (c: Ctx, x: number, y: number, d: number, r: number, k: Keys, col: typeof ABXY) =>
  ([["A", 1, 0], ["B", 0, 1], ["X", 0, -1], ["Y", -1, 0]] as const).forEach(([g, ax, ay]) =>
    roundKey(c, x + ax * d, y + ay * d, r, false, g, { ...k, mark: col[g] }));

/* the R36S Plus: r36splus_model.c, 84.1 x 137, its square 720x720 screen */
const RP = { w: 84.1, h: 137 }, PP = at(RP.w, RP.h);
const RP_SCR = { x: PP.x(-35.9), y: PP.y(25.8 + 35.9), w: 71.8, h: 71.8 };
const r36splus = once("r36splus", RP.w, RP.h, (c) => {
  body(c, 84, 137, 4, 5, ...AMBER);
  glass(c, PP, [0, 25.8, 78.3, 80.5], [0, 25.8, 71.8, 71.8], 2, "#0a0b0d");
  dpad(c, PP.x(-26.1), PP.y(-27.8), 10.75, 3.75, undefined, AMK);
  face(c, PP.x(26.2), PP.y(-28.2), 7.9, 3.6, AMK, ABXY);
  [[0, -40.1], [-7.3, -47.9], [7.3, -47.9]].forEach(([x, y]) => roundKey(c, PP.x(x), PP.y(y), 3.0, false, undefined, AMK));
  stick(c, PP.x(-26.4), PP.y(-52.4), 11, 7.5, "#c08c2c", RED);
  stick(c, PP.x(26.4), PP.y(-52.4), 11, 7.5, "#c08c2c", RED);
});

/* the R36H: r36h_model.c, 144.9 x 71.8, landscape, the left stick up and the d-pad down */
const RH = { w: 144.9, h: 71.8 }, PH = at(RH.w, RH.h);
const RH_SCR = { x: PH.x(-35), y: PH.y(26.25), w: 70, h: 52.5 };
const r36h = once("r36h", RH.w, RH.h, (c) => {
  body(c, 145, 72, 8, 8, ...GREEN);
  glass(c, PH, [0, 0, 74.5, 58.8], [0, 0, 70, 52.5], 2, "#0a0b0d");
  stick(c, PH.x(-56), PH.y(10.2), 11, 6.8, "#227f60", GRK);
  dpad(c, PH.x(-56), PH.y(-16.1), 10.9, 3.5, undefined, GRK);
  face(c, PH.x(56), PH.y(10.2), 7.9, 3.5, GRK, ABXY);
  stick(c, PH.x(56), PH.y(-16.1), 11, 6.8, "#227f60", GRK);
  pill(c, PH.x(-47.3), PH.y(26.6), 6, 3, GRK); pill(c, PH.x(47.3), PH.y(26.6), 6, 3, GRK);
});

/* the R46H: r46h_model.c, 162 x 78.5, landscape, its 4-inch screen */
const R4 = { w: 162, h: 78.5 }, P4 = at(R4.w, R4.h);
const R4_SCR = { x: P4.x(-40.65), y: P4.y(3.3 + 30.5), w: 81.3, h: 61 };
const r46h = once("r46h", R4.w, R4.h, (c) => {
  body(c, 162, 78, 12, 12, ...WHITE);
  glass(c, P4, [0, 3.3, 87.8, 70.5], [0, 3.3, 81.3, 61], 2, "#0a0b0d");
  dpad(c, P4.x(-63.5), P4.y(12.6), 11.5, 3.5, undefined, WK);
  face(c, P4.x(63.5), P4.y(12.6), 8.2, 3.3, WK, ABXY);
  roundKey(c, P4.x(-55.2), P4.y(30.6), 3, false, undefined, WK); roundKey(c, P4.x(55.2), P4.y(30.6), 3, false, undefined, WK);
  stick(c, P4.x(-63.5), P4.y(-15.4), 12, 7.5, "#c6c6c1", WK);
  stick(c, P4.x(63.5), P4.y(-15.4), 12, 7.5, "#c6c6c1", WK);
});

/* the R36H Pro Max: r36hpromax_measures.h, 172 x 79.8, landscape, white with red keys, its 4.2-inch screen */
const RX = { w: 172, h: 79.8 }, PX = at(RX.w, RX.h);
const RX_SCR = { x: PX.x(-42.65), y: PX.y(1.7 + 32), w: 85.3, h: 64 };
const r36hpromax = once("r36hpromax", RX.w, RX.h, (c) => {
  // L1 and R1, a millimetre proud of the edge, from the flat top round the wide corners (54.2 to 81.6 out)
  [-1, 1].forEach((side) => {
    const band = (a: number, b: number, out: number, col: string) => {
      const x0 = Math.round(PX.x(side < 0 ? -b : a));
      c.save(); c.beginPath(); c.rect(x0, 0, Math.round(b - a), M + 40); c.clip();
      rr(c, M - out, M - out, 172 + 2 * out, 80 + 2 * out, 27 + out, 21 + out, col);
      c.restore();
    };
    band(53.2, 82.6, 2, C.ink); band(54.2, 81.6, 1, RED.cap);
  });
  body(c, 172, 80, 27, 21, "#fbfbfc", "#ececf0", "#cfd0d7");
  glass(c, PX, [0, 1.7, 90.6, 70.1], [0, 1.7, 85.3, 64], 2, "#0a0b0d");
  dpad(c, PX.x(-64.1), PX.y(11.8), 11.4, 3.65, undefined, RED);
  disc(c, PX.x(-64.1), PX.y(11.8), 1.6, RED.lo);
  face(c, PX.x(64), PX.y(11.8), 8.2, 3.75, RED, ABXY_RED);
  roundKey(c, PX.x(-57.6), PX.y(29.3), 3.1, false, undefined, RED); roundKey(c, PX.x(57.6), PX.y(29.3), 3.1, false, undefined, RED);
  stick(c, PX.x(-64.1), PX.y(-15.2), 11.1, 7.7, "#d3d5dc", RED);
  stick(c, PX.x(64), PX.y(-15.2), 11.1, 7.7, "#d3d5dc", RED);
  // the speakers' five slots a side, leaning to the middle at their feet, and the light
  c.fillStyle = "#3a3b40";
  [-1, 1].forEach((side) => { for (let i = -2; i <= 2; i++) {
    const x = Math.round(PX.x(side * 60.4)) + i * 3, y = Math.round(PX.y(-32.5)) - 2;
    c.fillRect(x + (side > 0 ? 1 : 0), y, 1, 2); c.fillRect(x + (side > 0 ? 0 : 1), y + 2, 1, 2);
  } });
  c.fillStyle = "#6a2a28"; c.fillRect(Math.round(PX.x(49.1)), Math.round(PX.y(-2)), 1, 1);
});

export const HANDS: Record<string, Hand> = {
  pixel2: { id: "pixel2", name: "GKD Pixel 2", sprite: p2Sprite, w: P2.w, h: P2.h, scr: P2.scr },
  r36s: { id: "r36s", name: "R36S", sprite: () => r36Sprite(), w: R36_W, h: R36_H, scr: R36SCR },
  rgb20s: { id: "rgb20s", name: "Powkiddy RGB20S", sprite: rgb20s, w: RGB.w + 2 * M, h: RGB.h + 2 * M, scr: RGB_SCR },
  g350: { id: "g350", name: "BatleXP G350", sprite: g350, w: G350.w + 2 * M, h: G350.h + 2 * M, scr: G350_SCR },
  brick: { id: "brick", name: "TrimUI Brick", sprite: () => brick(), w: BRICK_W, h: BRICK_H, scr: BSCR },
  brickpro: { id: "brickpro", name: "TrimUI Brick Pro", sprite: brickpro, w: BP.w + 2 * M, h: BP.h + 2 * M, scr: BP_SCR },
  rg35xxsp: { id: "rg35xxsp", name: "Anbernic RG35XX SP", sprite: rg35xxsp, w: SP35.w + 2 * M, h: Math.ceil(SP35.h) + 2 * M, scr: SP35_SCR },
  smartpro: { id: "smartpro", name: "TrimUI Smart Pro", sprite: () => smartpro(), w: SP_W, h: SP_H, scr: SSCR },
  smartpros: { id: "smartpros", name: "TrimUI Smart Pro S", sprite: smartpros, w: SP_W, h: SP_H, scr: SSCR },
  r36splus: { id: "r36splus", name: "R36S Plus", sprite: r36splus, w: Math.ceil(RP.w) + 2 * M, h: RP.h + 2 * M, scr: RP_SCR },
  r36h: { id: "r36h", name: "R36H", sprite: r36h, w: Math.ceil(RH.w) + 2 * M, h: Math.ceil(RH.h) + 2 * M, scr: RH_SCR },
  r46h: { id: "r46h", name: "R46H", sprite: r46h, w: R4.w + 2 * M, h: Math.ceil(R4.h) + 2 * M, scr: R4_SCR },
  r36hpromax: { id: "r36hpromax", name: "R36H Pro Max", sprite: r36hpromax, w: RX.w + 2 * M, h: Math.ceil(RX.h) + 2 * M, scr: RX_SCR },
};
