/**
 * The room, frame by frame: a desk at night, the TrimUI Brick and the TrimUI
 * Smart Pro standing on it side by side, a laptop, a window with stars, a lamp
 * over the desk, a wall shelf, and Zyper on the rug. One art pixel is one
 * millimetre of the handhelds; the camera (camAt) scales the 360 x 450 room up
 * without smoothing. Every scene adds its small motions here (drawWorld), and
 * the words and the pixel icons over it (drawOver).
 *
 * What the two handhelds' screens, the laptop's and the phone's show are
 * pictures placed by TrimUILaunch.tsx over the room at the rectangles this file
 * gives (rects): the launcher's own frames, never drawn here.
 */
import { BEAT_TU } from "./music";
import { CamName, laptopAt, R112 as TU, SCENES_R as SCENES_TU, SceneR as SceneTU } from "./timeline";
import {
  ACCENTS, back, bay, bezier, BKEYS, BOX, BOY, box, BPORT, brick, BrickState, BSCR, C, cable, clamp, Ctx, disc, easeIO, icon,
  LAP, laptop, lerp, mk, P, rnd, rr, SHH, SKEYS, smartpro, SmartProState, SOX, SOY, sparkle, SSCR, word3, zyperHead, zyperHero,
} from "./pixel";

export const W = 1080, H = 1350;
export const AW = 360, AH = 450;
/** The caption band at the top, in video pixels */
export const BAND = 250;
export const PIX = '"Pixelify Sans", Lexend, sans-serif';

/* ---------- where things stand in the room ---------- */
/** the desk's top (its back edge), and the row the handhelds stand on */
const DESK = 286, STAND = 307;
const BPOS = { x: 85, y: STAND - 110 - BOY };
const SPOS = { x: 168, y: STAND - 80 - SOY };
const LAPPOS = { x: 4, y: STAND + 3 - 50 };
const SHELF = { x: 22, y: 150 };
/** the floor (under the desk), and his rug's ground row */
const FLOOR = 404, RUG = FLOOR + 4;
const SOCKET: P = [34, 356];
const WIN = { x: 270, y: 98, w: 64, h: 66 };
/** the lamp hanging over the desk, between the two handhelds */
const LAMP = { x: 167, y: 150 };
/** the Brick's USB-C, under its body */
const PORT: P = [BPOS.x + BPORT[0], BPOS.y + BPORT[1]];

/* ---------- time ---------- */
const SCENE_BEAT = (() => {
  const out: Record<string, number> = {};
  let b = 0;
  SCENES_TU.forEach((s) => { out[s.id] = b; b += Math.round(s.bars * 4); });
  return out;
})();
/** The global beat of a scene's beat */
/** (a scene this video does not have is never reached: its motions stay off) */
export const gbOf = (id: string, beat = 0) => (SCENE_BEAT[id] ?? Infinity) + beat;
export type Now = { frame: number; t: number; gb: number; i: number; sc: SceneTU; b: number };
export const nowAt = (frame: number): Now => {
  const i = TU.sceneAt(frame);
  const sc = SCENES_TU[i];
  return { frame, t: frame / 30, gb: frame / BEAT_TU, i, sc, b: (frame - TU.starts[i]) / BEAT_TU };
};
/** 0 to 1 over beats a..b of the whole video */
const span = (gb: number, a: number, b: number) => clamp((gb - a) / (b - a), 0, 1);
/** A motion in pixel steps: n held positions */
export const stepped = (k: number, n: number) => Math.round(clamp(k, 0, 1) * n) / n;
/** The beat of a scene where its screen reaches a moment of a take (ms), as layout placed its clips,
 * so a key on a drawn handheld goes down where the launcher's frame shows the press */
const takeB = (id: string, ms: number) => {
  const i = SCENES_TU.findIndex((s) => s.id === id);
  for (const c of TU.clips) {
    if (c.scene !== id || c.kind !== "take" || ms < c.fromMs) continue;
    const at = c.at + ((ms - c.fromMs) / c.rate / 1000) * 30;
    if (at <= c.at + c.len) return (at - TU.starts[i]) / BEAT_TU;
  }
  return Infinity;
};
/** The moment of a take (ms) that a scene's screen shows at its beat b (-1: none) */
const takeMs = (id: string, b: number) => {
  const f = TU.starts[SCENES_TU.findIndex((s) => s.id === id)] + b * BEAT_TU;
  for (const c of TU.clips)
    if (c.scene === id && c.kind === "take" && f >= c.at && f < c.at + c.len) return c.fromMs + ((f - c.at) / 30) * 1000 * c.rate;
  return -1;
};
const near = (id: string, b: number, ms: number, len = 0.3) => { const k = takeB(id, ms); return b >= k - 0.15 && b < k - 0.15 + len; };

/* ---------- the camera ---------- */
type Cam = { sc: number; cx: number; cy: number };
/** A pose with a room rectangle's top `top` art pixels at video row `row`, its middle at x */
const pose = (sc: number, cx: number, top: number, row: number): Cam => ({ sc, cx, cy: top - row / sc + H / sc / 2 });
const BS = { x: BPOS.x + BSCR.x, y: BPOS.y + BSCR.y }, SS = { x: SPOS.x + SSCR.x, y: SPOS.y + SSCR.y };
const CAMS: Record<CamName, Cam> = {
  room: { sc: 3, cx: AW / 2, cy: AH / 2 },
  // both handhelds, the Brick's top just under the band
  desk: pose(3.8, 223, BPOS.y + BOY - 4, BAND),
  // the laptop and the Brick
  lap: pose(6.2, 87, BPOS.y + BOY - 4, BAND),
  // the laptop's screen large under the band (ZyperOS Installer)
  lapscreen: pose(18, LAPPOS.x + LAP.scr.x + LAP.scr.w / 2, LAPPOS.y + LAP.scr.y, 330),
  // a screen large under the band, the keys peeking below it
  bscreen: pose(14, BS.x + BSCR.w / 2, BS.y, 300),
  spscreen: pose(9, SS.x + SSCR.w / 2, SS.y, 300),
  // a handheld whole: the Brick's top under the band; the Smart Pro in the middle of what is under it
  bdev: pose(9, BPOS.x + BOX + 36.6, BPOS.y, BAND + 12),
  spdev: pose(5.5, SPOS.x + SOX + 94, SPOS.y + SOY + 40, 800),
};
const KEYFRAMES = (() => {
  const out: { frame: number; cam: CamName }[] = [];
  SCENES_TU.forEach((s, i) => s.cams.forEach(([beat, cam]) => {
    if (!out.length || out[out.length - 1].cam !== cam) out.push({ frame: TU.starts[i] + beat * BEAT_TU, cam });
  }));
  return out;
})();
/** The camera moves in five held steps over 1.2 beats, eased: pixel art's way of moving */
export const camAt = (frame: number) => {
  let k = 0;
  while (k + 1 < KEYFRAMES.length && KEYFRAMES[k + 1].frame <= frame) k++;
  const to = CAMS[KEYFRAMES[k].cam], from = k ? CAMS[KEYFRAMES[k - 1].cam] : to;
  const e = easeIO(stepped((frame - KEYFRAMES[k].frame) / (1.2 * BEAT_TU), 5));
  const sc = lerp(from.sc, to.sc, e), cx = lerp(from.cx, to.cx, e), cy = lerp(from.cy, to.cy, e);
  return { sc, vx: cx - W / sc / 2, vy: cy - H / sc / 2 };
};
export type View = ReturnType<typeof camAt>;
const toVideo = (v: View, x: number, y: number, w: number, h: number) => ({ x: (x - v.vx) * v.sc, y: (y - v.vy) * v.sc, w: w * v.sc, h: h * v.sc });

/* ---------- what is where, as states of the whole video ---------- */
const lapOpen = (gb: number) => (gb < gbOf("wifi", 0.3) ? 0 : 1 + Math.floor(clamp((gb - gbOf("wifi", 0.3)) / 0.16, 0, 2)));
/** Player 2: the code on the Smart Pro, then a friend's phone in from the right to scan it, and joined */
const P2_CODE = () => takeB("player2", 3760), P2_JOIN = () => takeB("player2", 5460);
export const p2Joined = (gb: number) => gb >= gbOf("player2", P2_JOIN()) && gb < gbOf("sync");
const PHONE = { y: 176, w: 24, h: 46, scr: { x: 2, y: 4, w: 20, h: 37 } };
const phoneX = (gb: number) => {
  const inAt = gbOf("player2", P2_CODE() - 0.6);
  if (gb < inAt || gb >= gbOf("sync", 0.6)) return null;
  const inK = back(stepped(span(gb, inAt, inAt + 1.2), 6));
  const outK = easeIO(stepped(span(gb, gbOf("sync"), gbOf("sync", 0.6)), 4));
  return lerp(AW + 6, 318, inK) + outK * (AW + 6 - 318);
};
const phoneBuzz = (gb: number) => {
  const j = gbOf("player2", P2_JOIN());
  return gb >= j - 0.2 && gb < j + 0.15 ? ((Math.floor(gb * 24) % 2) * 2 - 1) : 0;
};
/** The Brick shakes while Rumble's levels go by (a pixel each way, harder at the higher levels) */
const shake = (n: Now) => {
  if (n.sc.id !== "rumble") return 0;
  const ms = takeMs("rumble", n.b);
  const lvl = ms < 1300 ? 0 : ms < 2000 ? 1 : ms < 2700 ? 2 : 3;
  return lvl && Math.floor(n.t * 30) % (5 - lvl) === 0 ? ((Math.floor(n.t * 60) % 2) * 2 - 1) * (lvl > 2 ? 2 : 1) : 0;
};
/** The screens' rectangles in the room, for the pictures over them */
export const rects = (n: Now) => {
  const { gb } = n, fx = phoneX(gb), buzz = phoneBuzz(gb), sh = shake(n);
  return {
    brick: { x: BS.x + sh, y: BS.y, w: BSCR.w, h: BSCR.h },
    sp: { x: SS.x, y: SS.y, w: SSCR.w, h: SSCR.h },
    laptop: lapOpen(gb) === 3 ? { x: LAPPOS.x + LAP.scr.x, y: LAPPOS.y + LAP.scr.y, w: LAP.scr.w, h: LAP.scr.h } : null,
    phone: fx !== null ? { x: fx + PHONE.scr.x + buzz, y: PHONE.y + PHONE.scr.y, w: PHONE.scr.w, h: PHONE.scr.h } : null,
  };
};
export const videoRect = (v: View, r: { x: number; y: number; w: number; h: number }) => toVideo(v, r.x, r.y, r.w, r.h);

/* ---------- Zyper on the rug ---------- */
/** He is drawn at two room pixels a pixel of his, so he reads in the wider room; ZX his left */
const ZS = 2, ZX = 132;
/** His sprite at ZS, its feet on the rug, `lift` room pixels up */
const putZyper = (c: Ctx, im: HTMLCanvasElement, lift = 0) =>
  c.drawImage(im, ZX, Math.round(RUG - (SHH - 1) * ZS - lift), im.width * ZS, im.height * ZS);
/** Awake from the flash drive through Sync and the Link Cable, and at the end */
const zyperAwake = (gb: number) => (gb >= gbOf("drive", 6) && gb < gbOf("ingame")) || gb >= gbOf("end", 0.5);
function drawZyper(c: Ctx, n: Now) {
  const { gb, t } = n;
  const breath = (Math.sin((t / 2.4) * 2 * Math.PI) + 1) / 2;
  c.fillStyle = "rgba(0,0,0,.24)"; c.fillRect(ZX + 2 * ZS, RUG - 2, 44 * ZS, 3);
  if (gb >= gbOf("end", 0.5)) {
    // the end: up, then two happy hops on the rug
    const up = stepped(span(gb, gbOf("end", 0.8), gbOf("end", 1.6)), 4);
    const hop = (a: number) => span(gb, gbOf("end", a), gbOf("end", a + 1.2));
    const k = hop(2) > 0 && hop(2) < 1 ? hop(2) : hop(3.6) > 0 && hop(3.6) < 1 ? hop(3.6) : 0;
    if (k > 0) {
      const ks = stepped(k, 8);
      putZyper(c, zyperHero({ air: true, jt: ks, pitch: 0.4, ear: -0.6, wag: 0.3 }, t), Math.sin(ks * Math.PI) * 28);
    } else {
      putZyper(c, zyperHero({ duck: 1 - up, pitch: 0.2, ear: 0.2, wag: 1, pant: 0.8 + 0.2 * Math.sin(t * 6 * Math.PI) }, t));
    }
    return;
  }
  const awake = zyperAwake(gb);
  const hero = zyperHero(awake
    ? { duck: 1, pitch: 0.3, ear: 0.2, wag: 1, pant: 0.75 + 0.25 * Math.sin(t * 6 * Math.PI) }
    : { duck: 1, pitch: -0.3, shut: true, breath }, t);
  putZyper(c, hero);
  if (!awake) {
    // the z's rising off him, at his own pixel size
    c.fillStyle = "#9aa3c7";
    const zp = (x: number, y: number, w: number, h: number) => c.fillRect(x, y, w * ZS, h * ZS);
    for (let i = 0; i < 3; i++) {
      const k = (t * 0.8 + i / 3) % 1;
      const zx = ZX + (40 + i * 4 + Math.round(k * 6)) * ZS, zy = RUG - (22 + Math.round(k * 12)) * ZS;
      zp(zx, zy, 3, 1); zp(zx + 2 * ZS, zy + ZS, 1, 1); zp(zx + ZS, zy + 2 * ZS, 1, 1); zp(zx, zy + 3 * ZS, 3, 1);
    }
  }
}

/* ---------- the room ---------- */
const STARS = (() => {
  const r = rnd(11);
  return Array.from({ length: 10 }, () => [WIN.x + 2 + Math.floor(r() * (WIN.w - 4)), WIN.y + 2 + Math.floor(r() * (WIN.h * 0.6)), r() * 3]);
})();
/** The lamp: off while the Smart Pro sleeps (resume); the accent light while the Brick's Accent list runs */
const lampState = (gb: number) => {
  const off = gb >= gbOf("resume", takeB("resume", 1900)) && gb < gbOf("resume", takeB("resume", 3717));
  const a0 = takeB("look", 500), a1 = takeB("look", 3470);
  const acc = gb >= gbOf("look", a0) && gb < gbOf("look", a1) ? ACCENTS[Math.min(9, Math.floor(((gb - gbOf("look", a0)) / (a1 - a0)) * 10))] : null;
  return { off, acc };
};
function drawRoom(c: Ctx, n: Now) {
  const { gb, t } = n;
  c.fillStyle = C.wall; c.fillRect(0, 0, AW, DESK);
  c.fillStyle = "#2b303d"; for (let x = 4; x < AW; x += 12) c.fillRect(x, 0, 1, DESK - 2);
  c.fillStyle = "#353b4a"; c.fillRect(0, DESK - 2, AW, 2);
  // the window: night sky in dithered bands, stars (one twinkles each beat), the moon
  const { x: wx, y: wy, w: ww, h: wh } = WIN;
  c.fillStyle = "#4e3322"; c.fillRect(wx - 3, wy - 3, ww + 6, wh + 6);
  for (let y = 0; y < wh; y++) for (let x = 0; x < ww; x++) {
    c.fillStyle = bay(x, y) < y / wh ? "#33406a" : "#1a2140";
    c.fillRect(wx + x, wy + y, 1, 1);
  }
  const lit = Math.floor(gb) % STARS.length;
  STARS.forEach(([x, y], i) => {
    const bright = i === lit && gb % 1 < 0.5;
    c.fillStyle = bright ? "#f5f4ee" : "#7f89b5";
    c.fillRect(x, y, 1, 1);
    if (bright) { c.fillStyle = "#9aa3c7"; c.fillRect(x - 1, y, 1, 1); c.fillRect(x + 1, y, 1, 1); c.fillRect(x, y - 1, 1, 1); c.fillRect(x, y + 1, 1, 1); }
  });
  // the moon crosses the window while the Smart Pro sleeps (the resume scene), and stays there
  const mk2 = stepped(span(gb, gbOf("resume", takeB("resume", 1900)), gbOf("resume", takeB("resume", 3717))), 10);
  const mx = wx + lerp(14, 48, mk2), my = wy + 22;
  disc(c, mx, my, 6, "#efe6c2"); disc(c, mx + 3, my - 2, 5, "#1d2445");
  // a shooting star in the finale
  const ss = span(gb, gbOf("free", 6), gbOf("free", 7));
  if (ss > 0 && ss < 1) {
    const k = stepped(ss, 10), sx = wx + ww - 4 - k * (ww - 8), sy = wy + 6 + k * 24;
    for (let i = 0; i < 6; i++) { c.fillStyle = i ? "#9aa3c7" : "#ffffff"; c.fillRect(Math.round(sx + i * 2), Math.round(sy - i * 0.8), 1, 1); }
  }
  c.fillStyle = "#4e3322"; c.fillRect(wx + ww / 2 - 1, wy, 2, wh); c.fillRect(wx, wy + wh / 2 - 1, ww, 2);
  // the wall shelf, boxes landing on it when your roms folder goes in
  c.fillStyle = "#5c3a26"; c.fillRect(SHELF.x, SHELF.y, 40, 2); c.fillRect(SHELF.x, SHELF.y + 22, 40, 2);
  c.fillStyle = "#3e271a"; [2, 37].forEach((dx) => { c.fillRect(SHELF.x + dx, SHELF.y + 2, 1, 3); c.fillRect(SHELF.x + dx, SHELF.y + 24, 1, 3); });
  const SPINES = ["#c2557a", "#5ec8f2", "#f2c43c", "#8fd488", "#b59bff", "#ff7a70", "#3fd4c0", "#ffa04d", "#74b0ff", "#ffd84d"];
  for (let i = 0; i < 10; i++) box(c, SHELF.x + 2 + (i % 5) * 7, SHELF.y - 8 + Math.floor(i / 5) * 22, SPINES[i]);
  // a mug on the shelf, steaming
  c.fillStyle = C.ink; c.fillRect(SHELF.x + 28, SHELF.y + 12, 8, 10); c.fillStyle = "#c2557a"; c.fillRect(SHELF.x + 29, SHELF.y + 13, 6, 8);
  c.fillStyle = C.ink; c.fillRect(SHELF.x + 36, SHELF.y + 14, 2, 1); c.fillRect(SHELF.x + 37, SHELF.y + 14, 1, 5); c.fillRect(SHELF.x + 36, SHELF.y + 18, 2, 1);
  const f = Math.floor(t * 6);
  c.fillStyle = "#8f97b0";
  for (let i = 0; i < 3; i++) c.fillRect(SHELF.x + 29 + i * 2 + ((f + i) % 2), SHELF.y + 8 - ((f + i * 4) % 10), 1, 2);
  // the desk
  c.fillStyle = "#8a5a3b"; c.fillRect(0, DESK, AW, 28);
  c.fillStyle = "#7a4e33"; for (let y = DESK + 6; y < DESK + 28; y += 7) c.fillRect(0, y, AW, 1);
  c.fillStyle = "#a87250"; c.fillRect(0, DESK, AW, 1);
  c.fillStyle = "#5c3a26"; c.fillRect(0, DESK + 28, AW, 12);
  c.fillStyle = "#3e271a"; c.fillRect(0, DESK + 39, AW, 1);
  c.fillStyle = C.night; c.fillRect(0, DESK + 40, AW, AH - DESK - 40);
  c.fillStyle = "#1e222c"; c.fillRect(14, DESK + 40, AW - 28, FLOOR - DESK - 40);
  c.fillStyle = "#2a1c14"; c.fillRect(6, DESK + 40, 8, AH - DESK - 40); c.fillRect(AW - 14, DESK + 40, 8, AH - DESK - 40);
  c.fillStyle = "#2b2420"; c.fillRect(0, FLOOR, AW, AH - FLOOR);
  c.fillStyle = "#231d1a"; for (let y = FLOOR + 6; y < AH; y += 7) c.fillRect(0, y, AW, 1);
  for (let y = FLOOR, k = 0; y < AH; y += 7, k++) for (let x = (k % 2) * 23; x < AW; x += 46) c.fillRect(x, y, 1, 7);
  c.fillStyle = "#3a302a"; c.fillRect(0, FLOOR, AW, 1);
  // a wall socket under the desk
  c.fillStyle = "#3a3f4e"; c.fillRect(SOCKET[0] - 4, SOCKET[1] - 6, 8, 10); c.fillStyle = "#c9c7bc"; c.fillRect(SOCKET[0] - 3, SOCKET[1] - 5, 6, 8);
  c.fillStyle = C.ink; c.fillRect(SOCKET[0] - 2, SOCKET[1] - 3, 1, 3); c.fillRect(SOCKET[0] + 1, SOCKET[1] - 3, 1, 3);
  // a plant in a pot, on the floor
  const pd = FLOOR - 242, px = 150;
  c.fillStyle = "#6b3f2a"; c.fillRect(172 + px, 228 + pd, 14, 14); c.fillStyle = "#82503a"; c.fillRect(171 + px, 226 + pd, 16, 3);
  c.fillStyle = "#3f6b3a"; [[176, 212, 3, 14], [179, 206, 3, 20], [182, 214, 3, 12], [172, 216, 4, 3], [184, 208, 4, 3], [170, 210, 4, 3]].forEach(([x, y, w, h]) => c.fillRect(x + px, y + pd, w, h));
  c.fillStyle = "#5d8f4f"; [[179, 206, 1, 8], [176, 212, 1, 5], [184, 208, 2, 1]].forEach(([x, y, w, h]) => c.fillRect(x + px, y + pd, w, h));
  // the lamp over the desk: its pool of light on the desk and the wall, its cord, its shade
  const { off, acc } = lampState(gb);
  if (!off) {
    for (let y = LAMP.y + 10; y < DESK + 40; y++) for (let x = LAMP.x - 120; x < LAMP.x + 120; x++) {
      const d = Math.hypot((x - LAMP.x) / 118, (y - DESK - 10) / (y < DESK ? 140 : 34));
      if (d < 1 && bay(x, y) < (1 - d) * (y < DESK ? 0.22 : 0.5)) {
        c.fillStyle = acc ?? (y < DESK ? "#3b3a3a" : y < DESK + 28 ? "#b8834f" : "#7a5034"); c.fillRect(x, y, 1, 1);
      }
    }
  }
  c.fillStyle = "#3a3f4e"; c.fillRect(LAMP.x, 0, 1, LAMP.y);
  rr(c, LAMP.x - 11, LAMP.y, 23, 9, 4, 0, off ? "#6b5a3a" : "#d9a63e");
  c.fillStyle = off ? "#4a4030" : acc ?? "#f2d27a"; c.fillRect(LAMP.x - 9, LAMP.y + 9, 19, 2);
  // the rug
  c.fillStyle = "#4c5a3a"; c.fillRect(ZX - 14, RUG - 10, 124, 14); c.fillStyle = "#5d6e47"; c.fillRect(ZX - 12, RUG - 8, 120, 10);
  c.fillStyle = "#6f8455"; for (let x = ZX - 9; x < ZX + 104; x += 8) c.fillRect(x, RUG - 3, 4, 2);
}

/* ---------- the two handhelds, and what each scene does with their keys ---------- */
function brickState(n: Now): { st: BrickState; lit: string[] } {
  const { sc, b } = n;
  const st: BrickState = {}, lit: string[] = [];
  if (sc.id === "tour") {
    // the key each card of the tour is about, lit while it shows
    const cards: [number, string[]][] = [[2217, ["dpad"]], [3733, ["a"]], [5050, ["menu"]], [7367, ["select"]]];
    for (const [ms, keys] of cards) if (b >= takeB("tour", ms)) { lit.length = 0; lit.push(...keys); }
  }
  // the home along the systems, a press of the d-pad each time the screen moves
  if (sc.id === "systems") for (let i = 0; i < 11; i++) if (near("systems", b, 3300 + 710 * i)) st.dpad = "right";
  if (sc.id === "rumble") lit.push("dpad");
  return { st, lit: sc.id === "rumble" ? [] : lit };
}
function spState(n: Now): { st: SmartProState; lit: string[] } {
  const { sc, b, gb } = n;
  const st: SmartProState = {}, lit: string[] = [];
  if (sc.id === "buttons") {
    if (b >= 0.4 && b < takeB("buttons", 4750)) lit.push("a");
    if (b >= takeB("buttons", 6800) - 0.2) { st.select = true; st.y = true; lit.push("select", "y"); }
  }
  // the in-game menu down to Player 2, A on it, A to turn it on
  if (sc.id === "player2") {
    for (const ms of [500, 720, 940]) if (near("player2", b, ms, 0.2)) st.dpad = "down";
    if (near("player2", b, 1960) || near("player2", b, 3760)) st.a = true;
  }
  // Sticks: the left stick spun round its edge, then pushed as Try It says, lit while it moves
  if (sc.id === "sticks") {
    const ms = takeMs("sticks", b);
    if (ms >= 700 && ms < 2000) {
      const a = ((ms - 700) / 1300) * 4 * Math.PI;
      st.ls = [Math.round(Math.cos(a) * 1.4), Math.round(Math.sin(a) * 1.4)];
    }
    const PUSH: [number, [number, number]][] = [[5200, [1, 0]], [6100, [2, 0]], [7100, [-2, 0]], [8100, [0, -2]], [9200, [0, 2]]];
    for (const [m, p] of PUSH) if (ms >= m) st.ls = p;
    if (st.ls) lit.push("ls");
  }
  // (the light rings stay off: their colours are the gauge's, not drawn from a guess)
  return { st, lit };
}
function ringLit(c: Ctx, x0: number, y0: number, keys: Record<string, [number, number, number]>, lit: string[]) {
  for (const k of lit) {
    const [x, y, r] = keys[k];
    const cx = x0 + x, cy = y0 + y;
    c.fillStyle = C.lime;
    for (let a = 0; a < 48; a++) {
      const ang = (a / 48) * 2 * Math.PI;
      c.fillRect(Math.round(cx + Math.cos(ang) * (r + 1.2)), Math.round(cy + Math.sin(ang) * (r + 1.2)), 1, 1);
    }
  }
}
function drawHandhelds(c: Ctx, n: Now) {
  const b = brickState(n), s = spState(n), sh = shake(n);
  // their shadows on the desk
  c.fillStyle = "rgba(0,0,0,.22)"; c.fillRect(BPOS.x + BOX + 2, STAND - 1, 73, 3); c.fillRect(SPOS.x + SOX + 20, STAND - 1, 150, 3);
  c.drawImage(brick(b.st), BPOS.x + sh, BPOS.y);
  c.drawImage(smartpro(s.st), SPOS.x, SPOS.y);
  ringLit(c, BPOS.x + sh, BPOS.y, BKEYS, b.lit);
  ringLit(c, SPOS.x, SPOS.y, SKEYS, s.lit);
  // rumble: little lines either side of the shaking Brick
  if (sh) {
    c.fillStyle = C.lime;
    [30, 50, 70].forEach((y, i) => {
      c.fillRect(BPOS.x - 4 - (i % 2), BPOS.y + y, 3, 1);
      c.fillRect(BPOS.x + 80 + (i % 2), BPOS.y + y + 6, 3, 1);
    });
  }
  // the remap on the Smart Pro: a pixel arrow from A to its new job, B
  if (n.sc.id === "buttons" && n.b >= 0.8 && n.b < takeB("buttons", 4750)) {
    const [ax, ay] = SKEYS.a, [bx, by] = SKEYS.b, X = SPOS.x, Y = SPOS.y;
    const path = bezier([[X + ax + 3, Y + ay + 5], [X + ax + 6, Y + by + 8], [X + bx + 8, Y + by + 9], [X + bx + 3, Y + by + 5]], 24);
    const k = stepped(span(n.b, 0.8, 1.8), 6);
    c.fillStyle = C.lime;
    path.slice(0, Math.floor(path.length * k)).forEach(([x, y]) => c.fillRect(Math.round(x), Math.round(y), 1, 1));
  }
  // music: notes rise out of the grilles, one a beat (the player on the Smart Pro, the equalizer on the Brick)
  if (n.sc.id === "media" || n.sc.id === "eq") {
    const [L, R, X, Y] = n.sc.id === "media" ? [SKEYS.grilleL, SKEYS.grilleR, SPOS.x, SPOS.y] : [BKEYS.grilleL, BKEYS.grilleR, BPOS.x, BPOS.y];
    for (let i = 0; i < 8; i++) {
      const k = n.b - i;
      if (k < 0 || k > 2.4) continue;
      const [gx, gy] = i % 2 ? R : L;
      const x = X + gx - 4 + Math.round(Math.sin(k * 3 + i) * 4), y = Y + gy - 8 - Math.round(stepped(k / 2.4, 10) * 40);
      c.drawImage(icon("note"), x, y);
    }
  }
}

/* ---------- the desk's props, by scene ---------- */
/** A Wi-Fi sign: three arcs over (cx, cy), the inner ones first, a bright pulse going out through them */
function wifiSign(c: Ctx, cx: number, cy: number, gb: number, from: number, scale = 1) {
  const pulse = Math.floor(((gb - from) % 1) * 4);
  [3.5, 6.5, 9.5].forEach((r, i) => {
    c.fillStyle = pulse === i ? C.lime : "#6f8a2a";
    for (let d = -140; d <= -40; d += 3) {
      const ang = (d * Math.PI) / 180;
      c.fillRect(Math.round(cx + Math.cos(ang) * r * scale), Math.round(cy + Math.sin(ang) * r * scale), 1, 1);
    }
  });
  c.fillStyle = C.lime; c.fillRect(Math.round(cx), Math.round(cy), 1, 1);
}
function drawDesk(c: Ctx, n: Now) {
  const { gb, t } = n;
  // the laptop
  const open = lapOpen(gb);
  c.drawImage(laptop(open), LAPPOS.x, LAPPOS.y);
  const page = laptopAt(n.sc, n.b);
  if (open === 3 && !page) {
    c.fillStyle = "#22283a"; c.fillRect(LAPPOS.x + LAP.scr.x, LAPPOS.y + LAP.scr.y, LAP.scr.w, LAP.scr.h);
    c.fillStyle = "#2e3650"; for (let y = 0; y < LAP.scr.h; y += 4) c.fillRect(LAPPOS.x + LAP.scr.x, LAPPOS.y + LAP.scr.y + y, LAP.scr.w, 1);
  }
  const bx = BPOS.x + BOX, by = BPOS.y + BOY, sx = SPOS.x + SOX, sy = SPOS.y + SOY;
  // Wi-Fi File Transfer: a Wi-Fi sign over the laptop and one over the Brick, files flying between them
  if (n.sc.id === "wifi" && n.b >= 1.5) {
    wifiSign(c, LAPPOS.x + 37, LAPPOS.y - 6, gb, gbOf("wifi", 1.5));
    wifiSign(c, bx + 36.6, by - 8, gb, gbOf("wifi", 1.75));
    const path = bezier([[LAPPOS.x + 50, LAPPOS.y + 8], [LAPPOS.x + 66, LAPPOS.y - 40], [bx + 10, by - 30], [bx + 30, by + 14]], 60);
    ["cart", "disc", "note", "cart", "disc", "cart", "note", "disc", "cart"].forEach((kind, i) => {
      const k = (n.b - 2.5 - i * 0.5) / 1.2;
      if (k < 0 || k > 1) return;
      const ks = stepped(k, 10), [x, y] = path[Math.min(path.length - 1, Math.floor(ks * (path.length - 1)))];
      const im = icon(kind);
      c.drawImage(im, Math.round(x - im.width / 2), Math.round(y - im.height));
    });
  }
  // Flash Drive: the USB cable from the laptop to the Brick, in for the drive scene, out after it
  const path = bezier([[LAPPOS.x + 73, LAPPOS.y + 45], [LAPPOS.x + 86, STAND + 14], [PORT[0] - 14, STAND + 14], PORT], 50);
  const plugIn = gbOf("drive"), plugOut = gbOf("player2");
  if (gb >= plugIn && gb < plugOut + 0.5) {
    const grow = gb < plugOut ? stepped(span(gb, plugIn, plugIn + 1), 12) : 1 - stepped(span(gb, plugOut, plugOut + 0.5), 6);
    cable(c, gb < plugOut ? path : path.slice().reverse(), grow);
    const sp = gb - (plugIn + 1);
    if (sp >= 0 && sp < 0.3) sparkle(c, PORT[0], PORT[1] + 2, Math.min(3, Math.floor(sp * 14)), 1, C.lime);
  }
  // Player 2: the Smart Pro's own Wi-Fi sign while the code waits and a friend plays
  if (n.sc.id === "player2" && n.b >= P2_CODE() - 0.6) wifiSign(c, sx + 94, sy - 10, gb, gbOf("player2", P2_CODE()));
  // the roms folder, from the laptop into the Brick
  if (n.sc.id === "import" && n.b >= 1 && n.b < 3.2) {
    const k = stepped((n.b - 1) / 2, 10);
    const x = lerp(LAPPOS.x + 30, bx + 36, k), y = lerp(LAPPOS.y + 14, by + 26, k) - Math.sin(k * Math.PI) * 30;
    c.drawImage(icon("folder"), Math.round(x - 5), Math.round(y - 4));
    word3(c, "roms", Math.round(x - 7), Math.round(y + 6), C.cream);
  }
  // Sync over Wi-Fi: a sign over each, a save flying from the Smart Pro to the Brick once they pair
  if (n.sc.id === "sync" && n.b >= 1) {
    wifiSign(c, bx + 36.6, by - 8, gb, gbOf("sync", 1));
    wifiSign(c, sx + 94, sy - 10, gb, gbOf("sync", 1.25));
    const arc = bezier([[sx + 60, sy - 6], [sx + 40, sy - 50], [bx + 80, by - 46], [bx + 50, by - 4]], 60);
    const k = span(gb, gbOf("sync", takeB("sync", 5200)), gbOf("sync", takeB("sync", 5200) + 3));
    if (k > 0 && k < 1) {
      const [x, y] = arc[Math.min(arc.length - 1, Math.floor(stepped(k, 14) * (arc.length - 1)))];
      c.drawImage(icon("cart"), Math.round(x) - 4, Math.round(y) - 8);
    }
  }
  // the Link Cable over Wi-Fi: a sign over each, and a small box flying from the Brick to the Smart Pro and back
  if (n.sc.id === "link" && n.b >= 1) {
    wifiSign(c, bx + 36.6, by - 8, gb, gbOf("link", 1));
    wifiSign(c, sx + 94, sy - 10, gb, gbOf("link", 1.25));
    const arc = bezier([[bx + 50, by - 4], [bx + 80, by - 46], [sx + 50, sy - 50], [sx + 80, sy - 6]], 60);
    const k = span(gb, gbOf("link", 3), gbOf("link", 7.5)), there = k < 0.5 ? k * 2 : 2 - k * 2;
    if (k > 0 && k < 1) {
      const [x, y] = arc[Math.min(arc.length - 1, Math.floor(stepped(there, 14) * (arc.length - 1)))];
      c.fillStyle = C.ink; c.fillRect(Math.round(x) - 3, Math.round(y) - 6, 6, 5);
      c.fillStyle = k < 0.5 ? "#f2c43c" : "#ff94c8"; c.fillRect(Math.round(x) - 2, Math.round(y) - 5, 4, 3);
    }
  }
  // a friend's phone, from the right edge, scanning the code, then buzzing once as it joins
  const fx = phoneX(gb);
  if (fx !== null) {
    const x = Math.round(fx) + phoneBuzz(gb);
    rr(c, x, PHONE.y, PHONE.w, PHONE.h, 4, 4, "#0c0d0c"); rr(c, x + 1, PHONE.y + 1, PHONE.w - 2, PHONE.h - 2, 3, 3, "#1c1e1d");
    const px = x + PHONE.scr.x, py = PHONE.y + PHONE.scr.y;
    c.fillStyle = C.off; c.fillRect(px, py, PHONE.scr.w, PHONE.scr.h);
    if (!p2Joined(gb)) {
      c.fillStyle = C.lime;
      const corner = (x0: number, y0: number, dx: number, dy: number) => {
        c.fillRect(dx > 0 ? x0 : x0 - 2, y0, 3, 1); c.fillRect(x0, dy > 0 ? y0 : y0 - 2, 1, 3);
      };
      corner(px + 3, py + 10, 1, 1); corner(px + 16, py + 10, -1, 1); corner(px + 3, py + 24, 1, -1); corner(px + 16, py + 24, -1, -1);
      c.fillRect(px + 4, py + 11 + Math.floor((t * 8) % 12), 12, 1);
    }
    // the hand holding it, from the right
    c.fillStyle = "#c98f6b"; c.fillRect(x + 14, PHONE.y + 30, 14, 22); c.fillRect(x - 2, PHONE.y + 34, 5, 4); c.fillRect(x - 2, PHONE.y + 39, 5, 4);
    c.fillStyle = "#b07a58"; c.fillRect(x + 14, PHONE.y + 30, 1, 22); c.fillRect(x - 2, PHONE.y + 38, 5, 1);
    if (p2Joined(gb) && gb >= gbOf("player2", P2_JOIN() + 0.2)) {
      c.fillStyle = C.lime; c.fillRect(x + 6, PHONE.y - 9, 11, 7); word3(c, "P2", x + 8, PHONE.y - 8, C.ink);
    }
  }
}

/** The whole room for a frame, at one art pixel a pixel (360 x 450) */
export function drawWorld(c: Ctx, n: Now) {
  c.imageSmoothingEnabled = false;
  drawRoom(c, n);
  drawHandhelds(c, n);
  drawDesk(c, n);
  drawZyper(c, n);
}

/* ---------- over the pictures: the screens' dissolve and glare, the words, the icons ---------- */
/** Words that drop in, half a beat apart, in four held steps */
export function words(c: Ctx, text: string, x: number, y: number, size: number, color: string, t0: number, t: number, max: number, weight = 700, shadow?: string) {
  c.font = `${weight} ${size}px ${PIX}`;
  c.textBaseline = "alphabetic";
  const gap = size * 0.28, line = size * 1.1;
  let cx = x, cy = y;
  text.split(" ").forEach((wd, i) => {
    const ww = c.measureText(wd).width;
    if (cx > x && cx + ww > x + max) { cx = x; cy += line; }
    const k = t - (t0 + (i * BEAT_TU) / 2 / 30);
    if (k >= 0) {
      const dy = [-30, -12, 4, 0][Math.min(3, Math.floor(k * 14))];
      if (shadow) { c.fillStyle = shadow; c.fillText(wd, cx + 5, cy + dy + 5); }
      c.fillStyle = color; c.fillText(wd, cx, cy + dy);
    }
    cx += ww + gap;
  });
  return cy;
}
function measureLines(c: Ctx, text: string, size: number, max: number, weight = 700) {
  c.font = `${weight} ${size}px ${PIX}`;
  const gap = size * 0.28;
  let cx = 0, lines = 1;
  text.split(" ").forEach((wd) => {
    const ww = c.measureText(wd).width;
    if (cx > 0 && cx + ww > max) { cx = 0; lines++; }
    cx += ww + gap;
  });
  return lines;
}
export const q6 = (c: Ctx, im: HTMLCanvasElement, x: number, y: number, q = 6, s = 1) => {
  c.imageSmoothingEnabled = false;
  c.drawImage(im, Math.round(x - (im.width * q * s) / 2), Math.round(y - (im.height * q * s) / 2), im.width * q * s, im.height * q * s);
};
/** The pixel drawings at the caption's right, where the room is out of sight */
function bandIcon(c: Ctx, kind: NonNullable<SceneTU["icon"]>, b: number, t: number) {
  const X = 965, Y = 125, q = 6;
  const pop = (at: number) => [0, 0.6, 1.25, 1][Math.min(3, Math.max(0, Math.floor((b - at) * 12)))] * (b >= at ? 1 : 0);
  c.imageSmoothingEnabled = false;
  if (kind === "shelf") {
    c.fillStyle = "#8a5a3b"; c.fillRect(X - 84, Y - 6, 168, 12); c.fillRect(X - 84, Y + 66, 168, 12);
    const SP = ["#c2557a", "#5ec8f2", "#f2c43c", "#8fd488", "#b59bff", "#ff7a70", "#3fd4c0", "#ffa04d"];
    for (let i = 0; i < 8; i++) {
      if (b < 1 + i * 0.5) continue;
      const k = Math.min(1, (b - 1 - i * 0.5) * 6), drop = Math.round((1 - k) * 3) * q;
      const x = X - 78 + (i % 4) * 40, y = Y - 54 + Math.floor(i / 4) * 72 - drop;
      c.fillStyle = C.ink; c.fillRect(x, y, 30, 48); c.fillStyle = SP[i]; c.fillRect(x + q, y + q, 18, 36);
      c.fillStyle = "rgba(255,255,255,.35)"; c.fillRect(x + q, y + q, q, 36);
    }
  } else if (kind === "slots") {
    for (let i = 0; i < 6; i++) {
      const x = X - 90 + i * 32, y = Y - 14;
      const full = b >= 1 + i * 0.5 && !(i === 5 && b >= 5.5 && b < 6.5);
      c.fillStyle = C.ink; c.fillRect(x - 3, y - 3, 30, 30);
      c.fillStyle = full ? C.lime : "#3a3d3c"; c.fillRect(x, y, 24, 24);
      if (i === 5 && b >= 5.5 && b < 6.5) { c.fillStyle = C.lime; const k = Math.floor((b - 5.5) * 8); c.fillRect(x, y + 24 - k * 3, 24, k * 3); }
    }
    if (b >= 5.5) { c.font = `700 26px ${PIX}`; c.fillStyle = C.grey; c.fillText("Undo", X - 36, Y + 52); }
  } else if (kind === "trophy") {
    const s = pop(1);
    if (s > 0) q6(c, icon("trophy"), X, Y, 5, s);
    if (b >= 1.3) [[-70, -50], [70, -40], [-60, 50], [66, 56]].forEach(([dx, dy], i) => sparkle(c, X + dx, Y + dy, Math.floor(((b - 1.3) * 6 + i) % 5), 6, i % 2 ? C.lime : C.cream));
  } else if (kind === "crate") {
    const open = b >= 2 ? Math.min(3, Math.floor((b - 2) * 10)) : 0;
    q6(c, icon("crate"), X, Y + 20, q);
    c.fillStyle = "#8a5a3b"; c.fillRect(X - 38, Y - 12 - open * 12, 76, 10);
    if (open >= 3) q6(c, icon("star"), X, Y - 30 - Math.min(4, Math.floor((b - 2.3) * 8)) * 6, q, 1);
  } else if (kind === "folders") {
    for (let i = 0; i < 3; i++) {
      if (b < 1 + i) continue;
      const drop = Math.round((1 - Math.min(1, (b - 1 - i) * 5)) * 6) * q;
      q6(c, icon("folder"), X + (i - 1) * 8, Y + 48 - i * 40 - drop, q);
    }
  } else if (kind === "card") {
    q6(c, icon("card"), X - 60, Y, q);
    const parts = ["#bef23c", "#74b0ff", "#ff94c8", "#ffd84d", "#d3d5cf"];
    c.fillStyle = C.ink; c.fillRect(X - 14, Y - 15, 112, 30);
    let x = X - 10;
    parts.forEach((col, i) => {
      if (b < 1 + i * 0.75) return;
      const w = [30, 22, 18, 14, 10][i];
      c.fillStyle = col; c.fillRect(x, Y - 11, w, 22); x += w;
    });
  } else if (kind === "lock") {
    // the padlock pops in and settles
    const s = pop(1);
    if (s > 0) q6(c, icon("lock"), X, Y - (b < 1.6 ? 6 : 0), 5, s);
  } else if (kind === "sd") {
    const s = pop(1);
    if (s > 0) q6(c, icon("sd"), X, Y, 5, s);
  } else if (kind === "boost") {
    for (let i = 0; i < 4; i++) {
      const x = X - 70 + i * 36, h = 24 + i * 22, y = Y + 50 - h;
      c.fillStyle = C.ink; c.fillRect(x - 3, y - 3, 30, h + 6);
      c.fillStyle = b >= 2 + i ? C.lime : "#3a3d3c"; c.fillRect(x, y, 24, h);
    }
  } else if (kind === "chip") {
    // a graphics chip: its legs, then its die lighting up core by core
    q6(c, icon("chip"), X, Y, 9);
    const cores = Math.min(4, Math.max(0, Math.floor((b - 1) * 2)));
    c.fillStyle = C.lime;
    for (let i = 0; i < cores; i++) c.fillRect(X - 20 + (i % 2) * 22, Y - 20 + Math.floor(i / 2) * 22, 18, 18);
  } else if (kind === "battery") {
    c.fillStyle = C.cream; c.fillRect(X - 70, Y - 34, 132, 68); c.fillRect(X + 62, Y - 14, 10, 28);
    c.fillStyle = C.night; c.fillRect(X - 64, Y - 28, 120, 56);
    const cells = Math.floor(((t * 30) / BEAT_TU) % 5);
    c.fillStyle = C.lime; for (let i = 0; i < cells; i++) c.fillRect(X - 58 + i * 28, Y - 22, 22, 44);
  }
}

export function drawOver(c: Ctx, n: Now, v: View) {
  c.clearRect(0, 0, W, H);
  const { sc, b, t } = n;
  const R = rects(n);
  // the screen of the scene's handheld: a block dissolve from black at each new scene, and a glare at the punch in
  const s = videoRect(v, sc.dev === "sp" ? R.sp : R.brick);
  const into = n.frame - TU.starts[n.i];
  if (n.i > 0 && into < 5) {
    const p = into / 5;
    const scr = sc.dev === "both" ? [videoRect(v, R.brick), videoRect(v, R.sp)] : [s];
    for (const q of scr) {
      const blk = q.w / 14;
      c.fillStyle = C.off;
      for (let by = 0; by * blk < q.h; by++) for (let bx = 0; bx * blk < q.w; bx++)
        if (bay(bx, by) >= p) c.fillRect(q.x + bx * blk, q.y + by * blk, Math.ceil(blk), Math.ceil(blk));
    }
  }
  const glareK = sc.id === "looks" ? stepped(span(b, 0.5, 1.6), 10) : sc.id === "systems" ? stepped(span(b, 1.2, 2), 8) : 0;
  if (glareK > 0 && glareK < 1) {
    c.save(); c.beginPath(); c.rect(s.x, s.y, s.w, s.h); c.clip();
    const gx = s.x - s.w * 0.4 + glareK * s.w * 1.6;
    c.fillStyle = "rgba(255,255,255,.14)";
    c.beginPath(); c.moveTo(gx, s.y); c.lineTo(gx + 90, s.y); c.lineTo(gx - s.h * 0.5 + 90, s.y + s.h); c.lineTo(gx - s.h * 0.5, s.y + s.h); c.fill();
    c.restore();
  }

  // the laptop: a drive appears on it (flash drive)
  if (R.laptop && sc.id === "drive" && b >= 0.6) {
    const L = videoRect(v, R.laptop);
    const pk = Math.floor((b - 0.6) * 12), s2 = [0, 0.6, 1.25, 1][Math.min(pk, 3)];
    q6(c, icon("drive"), L.x + L.w * 0.8, L.y + L.h * 0.45, Math.max(2, Math.round(v.sc / 2)), s2);
  }  if (sc.layer) return;
  drawBand(c, n);
}

/** The caption band: the title word by word, its line, a pixel icon, 1.1.2's tag; the end's credits */
export function drawBand(c: Ctx, n: Now) {
  const { sc, b, t } = n;
  if (sc.label) {
    c.fillStyle = "rgba(17,19,16,.88)"; c.fillRect(0, 0, W, BAND);
    c.fillStyle = C.lime; for (let x = 0; x < W; x += 12) c.fillRect(x, BAND, 6, 6);
    const max = sc.icon ? 790 : 960, t0 = n.t - b * (BEAT_TU / 30) + (0.25 * BEAT_TU) / 30;
    const lines = measureLines(c, sc.label, 62, max);
    const yb = words(c, sc.label, 60, lines > 1 ? 104 : 118, 62, C.cream, t0, t, max, 700, "#000");
    if (sc.sub) words(c, sc.sub, 60, yb + (lines > 1 ? 54 : 64), 34, C.grey, t0 + (2 * BEAT_TU) / 30, t, sc.icon ? 790 : 960, 500);
    if (sc.icon) bandIcon(c, sc.icon, b, t);
    if (sc.id === "end" && b >= 1) {
      const s2 = [0.6, 1.15, 1][Math.min(2, Math.floor((b - 1) * 10))];
      q6(c, zyperHead(32, (t % 2.6) > 2.45, Math.floor(t * 4) % 2 === 1), 940, 125, 5, s2);
    }
  }
  if (sc.id === "end") {
    c.font = `500 26px ${PIX}`; c.fillStyle = "#8f8a80";
    const a = clamp((b - 2) / 1, 0, 1);
    c.globalAlpha = stepped(a, 4);
    c.fillText("Music: Zane Little Music, Interstellar Fleet 1 (CC BY 4.0)", 60, 1282);
    c.fillText("Games and box art shown belong to their owners.", 60, 1318);
    c.globalAlpha = 1;
  }
}

/** A canvas the size of the room, reused frame to frame */
let roomCanvas: HTMLCanvasElement | null = null;
export const room = () => (roomCanvas ??= mk(AW, AH));
