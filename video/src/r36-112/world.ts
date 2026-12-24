/**
 * The room, frame by frame: a desk at night, the R36S standing on it, a laptop,
 * a window with stars, a lamp, a mug, a wall shelf, and Zyper on the rug. One
 * art pixel is one millimetre of the R36S; the camera (camAt) scales the
 * 216 x 270 room up without smoothing. Every scene adds its small motions here
 * (drawWorld), and the words and the pixel icons over it (drawOver).
 *
 * What the R36S's screen, the laptop's, the Pixel 2's and the phone's show are
 * pictures placed by R36Launch.tsx over the room at the rectangles this file
 * gives (rects): the launcher's own frames, never drawn here.
 */
import { BEAT_R36 } from "./music";
import { CamName, laptopAt, R36, SCENES_R36, SceneR36 } from "./timeline";
import {
  ACCENTS, back, bay, bezier, bitmap, box, C, cable, clamp, Ctx, disc, easeIO, icon, KEYS, LAP, laptop, lerp, mk, OX, OY, P,
  P2, pixel2, R36State, r36s, rnd, rr, SCR, SHH, sparkle, word3, zyperHead, zyperHero,
} from "./pixel";

export const W = 1080, H = 1350;
export const AW = 216, AH = 270;
/** The caption band at the top, in video pixels */
export const BAND = 250;
export const PIX = '"Pixelify Sans", Lexend, sans-serif';

/* ---------- where things stand in the room ---------- */
const DEV = { x: 12, y: 51 };
const LAPPOS = { x: 108, y: 124 };
const P2POS = { x: 116, y: 88 };
const SHELF = { x: 100, y: 79 };
/** the floor (under the desk, high enough that the desk's view sees Zyper whole), and his rug's ground row */
const FLOOR = 222, RUG = FLOOR + 4;
const SOCKET: P = [28, 202];
const WIN = { x: 128, y: 34, w: 56, h: 62 };
/** the R36S's USB-C, under its body */
const PORT: P = [DEV.x + OX + 51.5, DEV.y + OY + 118];
/** Player 2's USB Wi-Fi adapter: its cradle's left foot on the desk, between the R36S and the laptop */
const WIFI = { x: 97, y: 175 };

/* ---------- time ---------- */
/** Each scene's first beat, counted from the start */
const SCENE_BEAT = (() => {
  const out: Record<string, number> = {};
  let b = 0;
  SCENES_R36.forEach((s) => { out[s.id] = b; b += Math.round(s.bars * 4); });
  return out;
})();
/** The global beat of a scene's beat */
export const gbOf = (id: string, beat = 0) => SCENE_BEAT[id] + beat;
export type Now = { frame: number; t: number; gb: number; i: number; sc: SceneR36; b: number };
export const nowAt = (frame: number): Now => {
  const i = R36.sceneAt(frame);
  const sc = SCENES_R36[i];
  return { frame, t: frame / 30, gb: frame / BEAT_R36, i, sc, b: (frame - R36.starts[i]) / BEAT_R36 };
};
/** 0 to 1 over beats a..b of the whole video */
const span = (gb: number, a: number, b: number) => clamp((gb - a) / (b - a), 0, 1);
/** A motion in pixel steps: n held positions */
export const stepped = (k: number, n: number) => Math.round(clamp(k, 0, 1) * n) / n;
/** The beat of a scene where its screen reaches a moment of a take (ms), as layout placed its clips,
 * so a key on the drawn R36S goes down where the launcher's frame shows the press */
const takeB = (id: string, ms: number) => {
  const i = SCENES_R36.findIndex((s) => s.id === id);
  for (const c of R36.clips) {
    if (c.scene !== id || c.kind !== "take" || ms < c.fromMs) continue;
    const at = c.at + ((ms - c.fromMs) / c.rate / 1000) * 30;
    if (at <= c.at + c.len) return (at - R36.starts[i]) / BEAT_R36;
  }
  return Infinity;
};
/** Whether beat b is within `len` beats after a take's moment */
/** The moment of a take (ms) that a scene's screen shows at its beat b, as layout placed its clips (-1: none) */
const takeMs = (id: string, b: number) => {
  const f = R36.starts[SCENES_R36.findIndex((s) => s.id === id)] + b * BEAT_R36;
  for (const c of R36.clips)
    if (c.scene === id && c.kind === "take" && f >= c.at && f < c.at + c.len) return c.fromMs + ((f - c.at) / 30) * 1000 * c.rate;
  return -1;
};
const near = (id: string, b: number, ms: number, len = 0.3) => { const k = takeB(id, ms); return b >= k - 0.15 && b < k - 0.15 + len; };

/* ---------- the camera ---------- */
type Cam = { sc: number; cx: number; cy: number };
const CAMS: Record<CamName, Cam> = {
  room: { sc: 5, cx: AW / 2, cy: AH / 2 },
  // the whole R36S and the laptop beside it, the R36S's top just under the band
  desk: { sc: 6.2, cx: 97, cy: 10.5 + H / 6.2 / 2 },
  // the screen large under the band, the d-pad and keys peeking below it
  screen: { sc: 12.5, cx: DEV.x + SCR.x + SCR.w / 2, cy: DEV.y + SCR.y - (300 - 0) / 12.5 + H / 12.5 / 2 },
  // the whole R36S, its top under the band
  device: { sc: 9, cx: DEV.x + OX + 40, cy: DEV.y + OY - 262 / 9 + H / 9 / 2 },
};
const KEYFRAMES = (() => {
  const out: { frame: number; cam: CamName }[] = [];
  SCENES_R36.forEach((s, i) => s.cams.forEach(([beat, cam]) => {
    if (!out.length || out[out.length - 1].cam !== cam) out.push({ frame: R36.starts[i] + beat * BEAT_R36, cam });
  }));
  return out;
})();
/** The camera moves in five held steps over 1.2 beats, eased: pixel art's way of moving */
export const camAt = (frame: number) => {
  let k = 0;
  while (k + 1 < KEYFRAMES.length && KEYFRAMES[k + 1].frame <= frame) k++;
  const to = CAMS[KEYFRAMES[k].cam], from = k ? CAMS[KEYFRAMES[k - 1].cam] : to;
  const e = easeIO(stepped((frame - KEYFRAMES[k].frame) / (1.2 * BEAT_R36), 5));
  const sc = lerp(from.sc, to.sc, e), cx = lerp(from.cx, to.cx, e), cy = lerp(from.cy, to.cy, e);
  return { sc, vx: cx - W / sc / 2, vy: cy - H / sc / 2 };
};
export type View = ReturnType<typeof camAt>;
/** A room rectangle in video pixels */
const toVideo = (v: View, x: number, y: number, w: number, h: number) => ({ x: (x - v.vx) * v.sc, y: (y - v.vy) * v.sc, w: w * v.sc, h: h * v.sc });

/* ---------- what is where, as states of the whole video ---------- */
const lapOpen = (gb: number) => (gb < gbOf("wifi", 0.3) || gb >= gbOf("ports") ? 0 : 1 + Math.floor(clamp((gb - gbOf("wifi", 0.3)) / 0.16, 0, 2)));
const pixel2X = (gb: number) => {
  // the Pixel 2 slides onto the desk for Sync, and off as the Wi-Fi adapter's scene starts
  if (gb < gbOf("sync", 0.3) || gb >= gbOf("wifi", 1)) return null;
  const inK = easeIO(stepped(span(gb, gbOf("sync", 0.3), gbOf("sync", 1.3)), 6));
  const outK = easeIO(stepped(span(gb, gbOf("wifi", 0), gbOf("wifi", 0.8)), 5));
  return lerp(AW + 4, P2POS.x, inK) + outK * (AW + 4 - P2POS.x);
};
/** Player 2: the hotspot's code on the R36S, then a friend's phone in from the right to scan it, and joined */
const P2_CODE = () => takeB("player2", 3760), P2_JOIN = () => takeB("player2", 5460);
export const p2Joined = (gb: number) => gb >= gbOf("player2", P2_JOIN()) && gb < gbOf("link");
const phoneX = (gb: number) => {
  const inAt = gbOf("player2", P2_CODE() - 0.6);
  if (gb < inAt || gb >= gbOf("link", 0.6)) return null;
  const inK = back(stepped(span(gb, inAt, inAt + 1.2), 6));
  const outK = easeIO(stepped(span(gb, gbOf("link"), gbOf("link", 0.6)), 4));
  return lerp(AW + 6, 150, inK) + outK * (AW + 6 - 150);
};
const PHONE = { y: 112, w: 24, h: 46, scr: { x: 2, y: 4, w: 20, h: 37 } };
/** The phone buzzes once as it joins */
const phoneBuzz = (gb: number) => {
  const j = gbOf("player2", P2_JOIN());
  return gb >= j - 0.2 && gb < j + 0.15 ? ((Math.floor(gb * 24) % 2) * 2 - 1) : 0;
};
/** The screens' rectangles in the room, for the pictures over it */
export const rects = (gb: number) => {
  const px = pixel2X(gb), fx = phoneX(gb), buzz = phoneBuzz(gb);
  return {
    r36: { x: DEV.x + SCR.x, y: DEV.y + SCR.y, w: SCR.w, h: SCR.h },
    laptop: lapOpen(gb) === 3 ? { x: LAPPOS.x + LAP.scr.x, y: LAPPOS.y + LAP.scr.y, w: LAP.scr.w, h: LAP.scr.h } : null,
    pixel2: px !== null ? { x: px + P2.scr.x, y: P2POS.y + P2.scr.y, w: P2.scr.w, h: P2.scr.h } : null,
    phone: fx !== null ? { x: fx + PHONE.scr.x + buzz, y: PHONE.y + PHONE.scr.y, w: PHONE.scr.w, h: PHONE.scr.h } : null,
  };
};
export const videoRect = (v: View, r: { x: number; y: number; w: number; h: number }) => toVideo(v, r.x, r.y, r.w, r.h);

/* ---------- Zyper on the rug ---------- */
const zyperAwake = (gb: number) => (gb >= gbOf("sync", 2) && gb < gbOf("ports")) || gb >= gbOf("end", 0.5);
function drawZyper(c: Ctx, n: Now) {
  const { gb, t } = n;
  const breath = (Math.sin((t / 2.4) * 2 * Math.PI) + 1) / 2;
  if (gb >= gbOf("end", 0.5)) {
    // the end: up, a hop onto the desk, standing by the R36S
    const up = stepped(span(gb, gbOf("end", 0.8), gbOf("end", 1.6)), 4);
    const jump = span(gb, gbOf("end", 2), gbOf("end", 3.4));
    const landed = gb >= gbOf("end", 3.4);
    const x0 = 86, y0 = RUG - (SHH - 1), x1 = 98, y1 = 171 - (SHH - 1);
    let x = x0, y = y0, pose = { duck: 1 - up, pitch: 0.2, ear: 0.2, wag: 1, pant: 1 } as Parameters<typeof zyperHero>[0];
    if (jump > 0 && !landed) {
      const k = stepped(jump, 8);
      x = lerp(x0, x1, k); y = lerp(y0, y1, k) - Math.sin(k * Math.PI) * 30;
      pose = { air: true, jt: k, pitch: 0.4, ear: -0.6, wag: 0.3 };
    } else if (landed) {
      x = x1; y = y1;
      const land = span(gb, gbOf("end", 3.4), gbOf("end", 3.8));
      pose = { pitch: 0.15, ear: 0.2, wag: 1, pant: 0.8 + 0.2 * Math.sin(t * 6 * Math.PI), squash: land < 1 ? 0.9 : 1 };
    }
    if (!landed) { c.fillStyle = "rgba(0,0,0,.24)"; c.fillRect(88, RUG - 1, 44, 2); }
    c.drawImage(zyperHero(pose, t), Math.round(x), Math.round(y));
    return;
  }
  const awake = zyperAwake(gb);
  const hero = zyperHero(awake
    ? { duck: 1, pitch: 0.3, ear: 0.2, wag: 1, pant: 0.75 + 0.25 * Math.sin(t * 6 * Math.PI) }
    : { duck: 1, pitch: -0.3, shut: true, breath }, t);
  c.fillStyle = "rgba(0,0,0,.24)"; c.fillRect(88, RUG - 1, 44, 2);
  c.drawImage(hero, 86, RUG - (SHH - 1));
  if (!awake) {
    c.fillStyle = "#9aa3c7";
    for (let i = 0; i < 3; i++) {
      const k = (t * 0.8 + i / 3) % 1;
      const zx = 126 + i * 4 + Math.round(k * 6), zy = RUG - 22 - Math.round(k * 12);
      c.fillRect(zx, zy, 3, 1); c.fillRect(zx + 2, zy + 1, 1, 1); c.fillRect(zx + 1, zy + 2, 1, 1); c.fillRect(zx, zy + 3, 3, 1);
    }
  }
}

/* ---------- the room ---------- */
const STARS = (() => {
  const r = rnd(11);
  return Array.from({ length: 9 }, () => [WIN.x + 2 + Math.floor(r() * (WIN.w - 4)), WIN.y + 2 + Math.floor(r() * (WIN.h * 0.6)), r() * 3]);
})();
function drawRoom(c: Ctx, n: Now) {
  const { gb, t } = n;
  c.fillStyle = C.wall; c.fillRect(0, 0, AW, 152);
  c.fillStyle = "#2b303d"; for (let x = 4; x < AW; x += 12) c.fillRect(x, 0, 1, 150);
  c.fillStyle = "#353b4a"; c.fillRect(0, 148, AW, 2);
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
  // the moon crosses the window while the R36S sleeps (the resume scene), and stays there
  const mk2 = stepped(span(gb, gbOf("resume", takeB("resume", 1900)), gbOf("resume", takeB("resume", 3717))), 10);
  const mx = wx + lerp(14, 44, mk2), my = wy + 22;
  disc(c, mx, my, 6, "#efe6c2"); disc(c, mx + 3, my - 2, 5, "#1d2445");
  // a shooting star in the finale
  const ss = span(gb, gbOf("free", 6), gbOf("free", 7));
  if (ss > 0 && ss < 1) {
    const k = stepped(ss, 10), sx = wx + ww - 4 - k * (ww - 8), sy = wy + 6 + k * 24;
    for (let i = 0; i < 6; i++) { c.fillStyle = i ? "#9aa3c7" : "#ffffff"; c.fillRect(Math.round(sx + i * 2), Math.round(sy - i * 0.8), 1, 1); }
  }
  c.fillStyle = "#4e3322"; c.fillRect(wx + ww / 2 - 1, wy, 2, wh); c.fillRect(wx, wy + wh / 2 - 1, ww, 2);
  // the wall shelf, boxes landing on it when your roms folder goes in
  c.fillStyle = "#5c3a26"; c.fillRect(SHELF.x, SHELF.y, 24, 2); c.fillRect(SHELF.x, SHELF.y + 20, 24, 2);
  c.fillStyle = "#3e271a"; c.fillRect(SHELF.x + 2, SHELF.y + 2, 1, 3); c.fillRect(SHELF.x + 21, SHELF.y + 2, 1, 3);
  c.fillRect(SHELF.x + 2, SHELF.y + 22, 1, 3); c.fillRect(SHELF.x + 21, SHELF.y + 22, 1, 3);
  const SPINES = ["#c2557a", "#5ec8f2", "#f2c43c", "#8fd488", "#b59bff", "#ff7a70", "#3fd4c0", "#ffa04d"];
  const boxes = Math.floor(clamp((gb - gbOf("import", 3.5)) * 2 + 1, 0, 8));
  for (let i = 0; i < boxes; i++) {
    const hop = i === boxes - 1 && gb < gbOf("import", 8) ? [3, 1, 0][Math.min(2, Math.floor(((gb - gbOf("import", 3.5)) * 2 % 1) * 6))] : 0;
    box(c, SHELF.x + 1 + (i % 4) * 6, SHELF.y - 8 + Math.floor(i / 4) * 20 - hop, SPINES[i]);
  }
  // the desk
  c.fillStyle = "#8a5a3b"; c.fillRect(0, 150, AW, 28);
  c.fillStyle = "#7a4e33"; for (let y = 156; y < 178; y += 7) c.fillRect(0, y, AW, 1);
  c.fillStyle = "#a87250"; c.fillRect(0, 150, AW, 1);
  c.fillStyle = "#5c3a26"; c.fillRect(0, 178, AW, 12);
  c.fillStyle = "#3e271a"; c.fillRect(0, 189, AW, 1);
  c.fillStyle = C.night; c.fillRect(0, 190, AW, AH - 190);
  c.fillStyle = "#1e222c"; c.fillRect(14, 190, AW - 28, FLOOR - 190);
  c.fillStyle = "#2a1c14"; c.fillRect(6, 190, 8, AH - 190); c.fillRect(AW - 14, 190, 8, AH - 190);
  c.fillStyle = "#2b2420"; c.fillRect(0, FLOOR, AW, AH - FLOOR);
  c.fillStyle = "#231d1a"; for (let y = FLOOR + 6; y < AH; y += 7) c.fillRect(0, y, AW, 1);
  for (let y = FLOOR, k = 0; y < AH; y += 7, k++) for (let x = (k % 2) * 23; x < AW; x += 46) c.fillRect(x, y, 1, 7);
  c.fillStyle = "#3a302a"; c.fillRect(0, FLOOR, AW, 1);
  // a wall socket under the desk, for the charger
  c.fillStyle = "#3a3f4e"; c.fillRect(SOCKET[0] - 4, SOCKET[1] - 6, 8, 10); c.fillStyle = "#c9c7bc"; c.fillRect(SOCKET[0] - 3, SOCKET[1] - 5, 6, 8);
  c.fillStyle = C.ink; c.fillRect(SOCKET[0] - 2, SOCKET[1] - 3, 1, 3); c.fillRect(SOCKET[0] + 1, SOCKET[1] - 3, 1, 3);
  // a plant in a pot, on the floor
  const pd = FLOOR - 242;
  c.fillStyle = "#6b3f2a"; c.fillRect(172, 228 + pd, 14, 14); c.fillStyle = "#82503a"; c.fillRect(171, 226 + pd, 16, 3);
  c.fillStyle = "#3f6b3a"; [[176, 212, 3, 14], [179, 206, 3, 20], [182, 214, 3, 12], [172, 216, 4, 3], [184, 208, 4, 3], [170, 210, 4, 3]].forEach(([x, y, w, h]) => c.fillRect(x, y + pd, w, h));
  c.fillStyle = "#5d8f4f"; [[179, 206, 1, 8], [176, 212, 1, 5], [184, 208, 2, 1]].forEach(([x, y, w, h]) => c.fillRect(x, y + pd, w, h));
  // the lamp: off while the R36S sleeps; its light steps through the ten accents in the look scene
  // the lamp off while the R36S is (POWER to "Resuming."), the accent light while its Accent list runs
  const off = gb >= gbOf("resume", takeB("resume", 1900)) && gb < gbOf("resume", takeB("resume", 3717));
  const a0 = takeB("look", 500), a1 = takeB("look", 3470);
  const acc = gb >= gbOf("look", a0) && gb < gbOf("look", a1) ? ACCENTS[Math.min(9, Math.floor(((gb - gbOf("look", a0)) / (a1 - a0)) * 10))] : null;
  if (!off) {
    for (let y = 150; y < 190; y++) for (let x = 120; x < AW; x++) {
      const d = Math.hypot((x - 193) / 70, (y - 150) / 40);
      if (d < 1 && bay(x, y) < (1 - d) * 0.55) { c.fillStyle = acc ?? (y < 178 ? "#b8834f" : "#7a5034"); c.fillRect(x, y, 1, 1); }
    }
  }
  c.fillStyle = "#3a3f4e"; c.fillRect(198, 146, 16, 4); c.fillRect(205, 112, 2, 34); c.fillRect(192, 110, 15, 2);
  c.fillStyle = off ? "#6b5a3a" : "#d9a63e"; c.fillRect(186, 110, 14, 8);
  c.fillStyle = off ? "#4a4030" : acc ?? "#f2d27a"; c.fillRect(187, 117, 12, 2);
  // the mug, steaming
  c.fillStyle = C.ink; c.fillRect(185, 160, 10, 12); c.fillStyle = "#c2557a"; c.fillRect(186, 161, 8, 10);
  c.fillStyle = C.ink; c.fillRect(195, 163, 2, 1); c.fillRect(196, 163, 1, 5); c.fillRect(195, 167, 2, 1);
  const f = Math.floor(t * 6);
  c.fillStyle = "#8f97b0";
  for (let i = 0; i < 3; i++) c.fillRect(187 + i * 3 + ((f + i) % 2), 156 - ((f + i * 4) % 12), 1, 2);
  // the rug
  c.fillStyle = "#4c5a3a"; c.fillRect(74, RUG - 6, 80, 9); c.fillStyle = "#5d6e47"; c.fillRect(76, RUG - 5, 76, 7);
  c.fillStyle = "#6f8455"; for (let x = 78; x < 152; x += 6) c.fillRect(x, RUG - 2, 3, 1);
}

/* ---------- the R36S and what each scene does with its keys ---------- */
function r36State(n: Now): { st: R36State; lit: string[] } {
  const { sc, b, gb } = n;
  const st: R36State = {}, lit: string[] = [];
  // Y on the cable page, just before the drive shows
  if (sc.id === "drive" && near("drive", b, 1300)) st.y = true;
  if (sc.id === "tour") {
    // the key each card of the tour is about, lit while it shows
    const cards: [number, string[]][] = [[2217, ["dpad", "ls"]], [3733, ["a"]], [5050, ["fn"]], [7367, ["select"]]];
    for (const [ms, keys] of cards) if (b >= takeB("tour", ms)) { lit.length = 0; lit.push(...keys); }
  }
  if (sc.id === "buttons") {
    if (b >= 0.4 && b < takeB("buttons", 4750)) lit.push("a");
    // the new hotkey caught: SELECT and Y held
    if (b >= takeB("buttons", 6800) - 0.2) { st.select = true; st.y = true; lit.push("select", "y"); }
  }
  // the volume rocker, a press for each boost cell
  if (sc.id === "media" && [5450, 5917, 6283, 6650, 7267].some((ms) => near("media", b, ms, 0.25))) st.vol = true;
  // the home along the systems, a press of the d-pad each time the screen moves
  if (sc.id === "systems") for (let i = 0; i < 11; i++) if (near("systems", b, 3300 + 710 * i)) st.dpad = "right";
  // the in-game menu down to Player 2, A on it, A to turn it on
  if (sc.id === "player2") {
    for (const ms of [500, 720, 940]) if (near("player2", b, ms, 0.2)) st.dpad = "down";
    if (near("player2", b, 1960) || near("player2", b, 3060)) st.a = true;
  }
  // Sticks: the left stick spun round its edge, let go, then pushed as Try It says (40% right, then
  // right, left, up and down all the way), lit while it moves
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
  void gb;
  return { st, lit };
}
function drawR36(c: Ctx, n: Now) {
  const { st, lit } = r36State(n);
  c.drawImage(r36s(st), DEV.x, DEV.y);
  for (const k of lit) {
    const [x, y, r] = KEYS[k];
    const cx = DEV.x + x, cy = DEV.y + y;
    c.fillStyle = C.lime;
    for (let a = 0; a < 48; a++) {
      const ang = (a / 48) * 2 * Math.PI;
      c.fillRect(Math.round(cx + Math.cos(ang) * (r + 1.2)), Math.round(cy + Math.sin(ang) * (r + 1.2)), 1, 1);
    }
  }
  // the remap: a pixel arrow from A to its new job, B
  if (n.sc.id === "buttons" && n.b >= 0.8 && n.b < takeB("buttons", 4750)) {
    const [ax, ay] = KEYS.a, [bx, by] = KEYS.b;
    const path = bezier([[DEV.x + ax + 3, DEV.y + ay + 5], [DEV.x + ax + 6, DEV.y + by + 8], [DEV.x + bx + 8, DEV.y + by + 9], [DEV.x + bx + 3, DEV.y + by + 5]], 24);
    const k = stepped(span(n.b, 0.8, 1.8), 6);
    c.fillStyle = C.lime;
    path.slice(0, Math.floor(path.length * k)).forEach(([x, y]) => c.fillRect(Math.round(x), Math.round(y), 1, 1));
  }
  // music: notes rise out of the speaker grille, one a beat (the player, the equalizer)
  if (n.sc.id === "media" || n.sc.id === "eq") {
    for (let i = 0; i < 8; i++) {
      const k = n.b - i;
      if (k < 0 || k > 2.4) continue;
      const [gx, gy] = KEYS.grille;
      const x = DEV.x + gx - 4 + Math.round(Math.sin(k * 3 + i) * 4), y = DEV.y + gy - 6 - Math.round(stepped(k / 2.4, 10) * 30);
      c.drawImage(icon("note"), x, y);
    }
  }
}

/* ---------- the desk's props, by scene ---------- */
/** A USB Wi-Fi adapter standing in its cradle, its antenna up: (x, y) is the cradle's left foot */
function wifiAdapter(c: Ctx, x: number, y: number, led: boolean) {
  // the cradle: a low dark block, lit along its top
  c.fillStyle = C.ink; c.fillRect(x, y - 3, 11, 3);
  c.fillStyle = "#3a3e44"; c.fillRect(x + 1, y - 3, 9, 1);
  // the adapter standing in it: an outlined dark body, a lit edge, a ridge, its light
  c.fillStyle = C.ink; c.fillRect(x + 2, y - 17, 7, 14);
  c.fillStyle = "#2c3038"; c.fillRect(x + 3, y - 16, 5, 13);
  c.fillStyle = "#474c56"; c.fillRect(x + 3, y - 16, 1, 13); c.fillRect(x + 3, y - 16, 5, 1);
  // the lamp's light along its right side
  c.fillStyle = "#7d8494"; c.fillRect(x + 8, y - 16, 1, 13);
  c.fillStyle = "#1d2026"; c.fillRect(x + 4, y - 12, 3, 1);
  c.fillStyle = led ? C.lime : "#4a5530"; c.fillRect(x + 5, y - 7, 1, 1);
  if (led) { c.fillStyle = "rgba(190,242,60,.35)"; c.fillRect(x + 4, y - 8, 3, 3); c.fillStyle = C.lime; c.fillRect(x + 5, y - 7, 1, 1); }
  // its hinge, then the antenna, a little lighter down its left side
  c.fillStyle = "#8c9099"; c.fillRect(x + 4, y - 19, 3, 2);
  c.fillStyle = "#5d6169"; c.fillRect(x + 4, y - 18, 3, 1);
  c.fillStyle = C.ink; c.fillRect(x + 4, y - 35, 3, 16); c.fillRect(x + 5, y - 36, 1, 1);
  c.fillStyle = "#3d4048"; c.fillRect(x + 5, y - 34, 1, 15);
  c.fillStyle = "#9aa0ad"; c.fillRect(x + 6, y - 34, 1, 15); c.fillRect(x + 5, y - 35, 1, 1);
}
function drawDesk(c: Ctx, n: Now) {
  const { gb, t } = n;
  // the laptop
  const open = lapOpen(gb);
  c.drawImage(laptop(open), LAPPOS.x, LAPPOS.y);
  const page = laptopAt(n.sc, n.b);
  if (open === 3 && !page) {
    // a quiet desktop
    c.fillStyle = "#22283a"; c.fillRect(LAPPOS.x + LAP.scr.x, LAPPOS.y + LAP.scr.y, LAP.scr.w, LAP.scr.h);
    c.fillStyle = "#2e3650"; for (let y = 0; y < LAP.scr.h; y += 4) c.fillRect(LAPPOS.x + LAP.scr.x, LAPPOS.y + LAP.scr.y + y, LAP.scr.w, 1);
  }
  // the USB cable from the laptop to the R36S, in from the USB scene, out as Player 2 starts
  const path = bezier([[LAPPOS.x + 1, LAPPOS.y + 45], [LAPPOS.x - 14, 192], [82, 192], PORT], 60);
  const plugIn = gbOf("usb", 1), plugOut = gbOf("player2");
  if (gb >= plugIn && gb < plugOut + 0.5) {
    const grow = gb < plugOut ? stepped(span(gb, plugIn, plugIn + 1), 12) : 1 - stepped(span(gb, plugOut, plugOut + 0.5), 6);
    cable(c, gb < plugOut ? path : path.slice().reverse(), grow);
    // a two-frame spark as it goes in
    const sp = gb - (plugIn + 1);
    if (sp >= 0 && sp < 0.3) sparkle(c, PORT[0], PORT[1] + 2, Math.min(3, Math.floor(sp * 14)), 1, C.lime);
  }
  // files hop along it, laptop to R36S
  if (n.sc.id === "usb" && n.b >= 2.5) {
    ["cart", "disc", "note", "cart", "disc", "cart", "note", "disc", "cart"].forEach((kind, i) => {
      const k = (n.b - 2.5 - i * 0.5) / 1.2;
      if (k < 0 || k > 1) return;
      const ks = stepped(k, 10), [x, y] = path[Math.min(path.length - 1, Math.floor(ks * (path.length - 1)))];
      const im = icon(kind), up = Math.round(Math.abs(Math.sin(ks * Math.PI * 3)) * 4);
      c.drawImage(im, Math.round(x - im.width / 2), Math.round(y - im.height - up));
    });
  }
  // Player 2: a USB Wi-Fi adapter (the R36S has no Wi-Fi of its own), standing in its cradle on the
  // desk between the R36S and the laptop, on a short cable to the R36S's port. It drops in as the USB
  // cable goes, its light blinks from A on Player 2, and Wi-Fi waves rise from its antenna while the
  // hotspot is up; at the Link Cable its cable comes out and it hops away.
  const wifiIn = gbOf("sync", 0.5), wifiOut = gbOf("ports");
  if (gb >= wifiIn && gb < wifiOut + 0.9) {
    const { x, y } = WIFI;
    const lead = bezier([[x, y - 2], [x - 9, y + 1], [PORT[0] + 3, 177], PORT], 34);
    const drop = gb < wifiOut ? -Math.round((1 - stepped(span(gb, wifiIn, wifiIn + 0.5), 6)) ** 2 * 44)
      : -Math.round(stepped(span(gb, wifiOut + 0.4, wifiOut + 0.9), 6) ** 2 * 70);
    const grow = gb < wifiOut ? stepped(span(gb, wifiIn + 0.5, wifiIn + 1), 10) : 1 - stepped(span(gb, wifiOut, wifiOut + 0.4), 6);
    cable(c, lead, grow);
    const sp = gb - (wifiIn + 1);
    if (sp >= 0 && sp < 0.3) sparkle(c, PORT[0], PORT[1] + 2, Math.min(3, Math.floor(sp * 14)), 1, C.lime);
    const on = gbOf("player2", takeB("player2", 3060)), up = gbOf("player2", takeB("player2", 3760));
    wifiAdapter(c, x, y + drop, gb >= on && gb < wifiOut && Math.floor(gb * 4) % 2 === 0);
    // the waves: a Wi-Fi sign on the antenna's tip, its inner arc blinking while the hotspot starts;
    // once it is up, all three, and a bright pulse going out through them each beat
    if (gb >= on && gb < wifiOut) {
      const cx = x + 5, cy = y - 35;
      const pulse = Math.floor(((gb - up) % 1) * 4);
      [3.5, 6.5, 9.5].forEach((r, i) => {
        const col = gb < up ? (i === 0 && Math.floor(gb * 2) % 2 === 0 ? C.lime : null) : pulse === i ? C.lime : "#6f8a2a";
        if (!col) return;
        c.fillStyle = col;
        for (let d = -140; d <= -40; d += 3) {
          const ang = (d * Math.PI) / 180;
          c.fillRect(Math.round(cx + Math.cos(ang) * r), Math.round(cy + Math.sin(ang) * r), 1, 1);
        }
      });
    }
  }
  // the roms folder, from the laptop into the R36S
  if (n.sc.id === "import" && n.b >= 1 && n.b < 3.2) {
    const k = stepped((n.b - 1) / 2, 10);
    const x = lerp(LAPPOS.x + 30, DEV.x + 40, k), y = lerp(LAPPOS.y + 14, DEV.y + 30, k) - Math.sin(k * Math.PI) * 26;
    c.drawImage(icon("folder"), Math.round(x - 5), Math.round(y - 4));
    word3(c, "roms", Math.round(x - 7), Math.round(y + 6), C.cream);
  }
  // the GKD Pixel 2, in for the Link Cable, and the cable between them
  const px = pixel2X(gb);
  if (px !== null) {
    if (gb >= gbOf("link", 1.5) && gb < gbOf("resume")) {
      const end: P = [Math.round(px) + 32, P2POS.y + 83];
      const path = bezier([PORT, [PORT[0] + 4, 184], [end[0] - 10, 186], end], 60);
      cable(c, path, stepped(span(gb, gbOf("link", 1.5), gbOf("link", 3)), 20));
      // a small box goes along it and back
      const k = span(gb, gbOf("link", 3.5), gbOf("link", 7.5)), there = k < 0.5 ? k * 2 : 2 - k * 2;
      if (k > 0 && k < 1) {
        const [x, y] = path[Math.min(path.length - 1, Math.floor(stepped(there, 12) * (path.length - 1)))];
        c.fillStyle = C.ink; c.fillRect(Math.round(x) - 3, Math.round(y) - 6, 6, 5);
        c.fillStyle = k < 0.5 ? "#f2c43c" : "#ff94c8"; c.fillRect(Math.round(x) - 2, Math.round(y) - 5, 4, 3);
      }
    }
    c.drawImage(pixel2(), Math.round(px), P2POS.y);
  }
  // a friend's phone, from the right edge, scanning the code, then buzzing once as it joins
  const fx = phoneX(gb);
  if (fx !== null) {
    const x = Math.round(fx) + phoneBuzz(gb);
    rr(c, x, PHONE.y, PHONE.w, PHONE.h, 4, 4, "#0c0d0c"); rr(c, x + 1, PHONE.y + 1, PHONE.w - 2, PHONE.h - 2, 3, 3, "#1c1e1d");
    const sx = x + PHONE.scr.x, sy = PHONE.y + PHONE.scr.y;
    c.fillStyle = C.off; c.fillRect(sx, sy, PHONE.scr.w, PHONE.scr.h);
    if (!p2Joined(gb)) {
      // the camera's frame round the code, a line sweeping it
      c.fillStyle = C.lime;
      const corner = (x0: number, y0: number, dx: number, dy: number) => {
        c.fillRect(dx > 0 ? x0 : x0 - 2, y0, 3, 1); c.fillRect(x0, dy > 0 ? y0 : y0 - 2, 1, 3);
      };
      corner(sx + 3, sy + 10, 1, 1); corner(sx + 16, sy + 10, -1, 1); corner(sx + 3, sy + 24, 1, -1); corner(sx + 16, sy + 24, -1, -1);
      c.fillRect(sx + 4, sy + 11 + Math.floor((t * 8) % 12), 12, 1);
    }
    // the hand holding it, from below right
    c.fillStyle = "#c98f6b"; c.fillRect(x + 14, PHONE.y + 30, 14, 22); c.fillRect(x - 2, PHONE.y + 34, 5, 4); c.fillRect(x - 2, PHONE.y + 39, 5, 4);
    c.fillStyle = "#b07a58"; c.fillRect(x + 14, PHONE.y + 30, 1, 22); c.fillRect(x - 2, PHONE.y + 38, 5, 1);
    if (p2Joined(gb) && gb >= gbOf("player2", P2_JOIN() + 0.2)) {
      c.fillStyle = C.lime; c.fillRect(x + 6, PHONE.y - 9, 11, 7); word3(c, "P2", x + 8, PHONE.y - 8, C.ink);
    }
  }
  void t;
}

/** The whole room for a frame, at one art pixel a pixel (216 x 270) */
export function drawWorld(c: Ctx, n: Now) {
  c.imageSmoothingEnabled = false;
  drawRoom(c, n);
  drawR36(c, n);
  drawDesk(c, n);
  drawZyper(c, n);
}

/* ---------- over the pictures: the screen's dissolve and glare, the words, the icons ---------- */
/** Words that drop in, half a beat apart, in four held steps */
export function words(c: Ctx, text: string, x: number, y: number, size: number, color: string, t0: number, t: number, max: number, weight = 700, shadow?: string) {
  c.font = `${weight} ${size}px ${PIX}`;
  c.textBaseline = "alphabetic";
  const gap = size * 0.28, line = size * 1.1;
  let cx = x, cy = y;
  text.split(" ").forEach((wd, i) => {
    const ww = c.measureText(wd).width;
    if (cx > x && cx + ww > x + max) { cx = x; cy += line; }
    const k = t - (t0 + (i * BEAT_R36) / 2 / 30);
    if (k >= 0) {
      const dy = [-30, -12, 4, 0][Math.min(3, Math.floor(k * 14))];
      if (shadow) { c.fillStyle = shadow; c.fillText(wd, cx + 5, cy + dy + 5); }
      c.fillStyle = color; c.fillText(wd, cx, cy + dy);
    }
    cx += ww + gap;
  });
  return cy;
}
/** Where a text would wrap, without drawing it: its last line's baseline */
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
const q6 = (c: Ctx, im: HTMLCanvasElement, x: number, y: number, q = 6, s = 1) => {
  c.imageSmoothingEnabled = false;
  c.drawImage(im, Math.round(x - (im.width * q * s) / 2), Math.round(y - (im.height * q * s) / 2), im.width * q * s, im.height * q * s);
};
/** The pixel drawings at the caption's right, where the room is out of sight */
function bandIcon(c: Ctx, kind: NonNullable<SceneR36["icon"]>, b: number, t: number) {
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
    // six save slots fill; the last one turns back for Undo Load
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
    if (s > 0) q6(c, icon("trophy"), X, Y, q, s);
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
    const s = pop(1);
    if (s > 0) q6(c, icon("lock"), X, Y, 5, s);
  } else if (kind === "sd") {
    const s = pop(1);
    if (s > 0) q6(c, icon("sd"), X, Y, 5, s);
  } else if (kind === "shield") {
    q6(c, icon("shield"), X, Y, 9);
    if (b >= 2) { const s = [2, 1.4, 1][Math.min(2, Math.floor((b - 2) * 10))]; q6(c, icon("tick"), X, Y - 4, 8, s); }
  } else if (kind === "boost") {
    for (let i = 0; i < 4; i++) {
      const x = X - 70 + i * 36, h = 24 + i * 22, y = Y + 50 - h;
      c.fillStyle = C.ink; c.fillRect(x - 3, y - 3, 30, h + 6);
      c.fillStyle = b >= 2 + i ? C.lime : "#3a3d3c"; c.fillRect(x, y, 24, h);
    }
  } else if (kind === "battery") {
    c.fillStyle = C.cream; c.fillRect(X - 70, Y - 34, 132, 68); c.fillRect(X + 62, Y - 14, 10, 28);
    c.fillStyle = C.night; c.fillRect(X - 64, Y - 28, 120, 56);
    const cells = Math.floor(((t * 30) / BEAT_R36) % 5);
    c.fillStyle = C.lime; for (let i = 0; i < cells; i++) c.fillRect(X - 58 + i * 28, Y - 22, 22, 44);
  }
}

export function drawOver(c: Ctx, n: Now, v: View) {
  c.clearRect(0, 0, W, H);
  const { sc, b, gb } = n;
  // the screen: a block dissolve from black at each new scene, and a glare at the punch in
  const s = videoRect(v, rects(gb).r36);
  const into = n.frame - R36.starts[n.i];
  if (n.i > 0 && into < 5) {
    const p = into / 5, blk = s.w / 14;
    c.fillStyle = C.off;
    for (let by = 0; by * blk < s.h; by++) for (let bx = 0; bx * blk < s.w; bx++)
      if (bay(bx, by) >= p) c.fillRect(s.x + bx * blk, s.y + by * blk, Math.ceil(blk), Math.ceil(blk));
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
  const lr = rects(gb).laptop;
  if (lr) {
    const L = videoRect(v, lr);
    if (sc.id === "drive" && b >= 0.6) {
      const pk = Math.floor((b - 0.6) * 12), s2 = [0, 0.6, 1.25, 1][Math.min(pk, 3)];
      q6(c, icon("drive"), L.x + L.w * 0.8, L.y + L.h * 0.3, v.sc, s2);
    }
  }
  // the full-frame layers draw their own band (./layer.ts)
  if (sc.layer) return;
  drawBand(c, n);
}

/** The caption band, its words dropping in, a pixel icon at its right; the end's credits */
export function drawBand(c: Ctx, n: Now) {
  const { sc, b, t } = n;
  if (sc.label) {
    c.fillStyle = "rgba(17,19,16,.88)"; c.fillRect(0, 0, W, BAND);
    c.fillStyle = C.lime; for (let x = 0; x < W; x += 12) c.fillRect(x, BAND, 6, 6);
    const max = sc.icon ? 790 : 960, t0 = n.t - b * (BEAT_R36 / 30) + (0.25 * BEAT_R36) / 30;
    const lines = measureLines(c, sc.label, 62, max);
    const yb = words(c, sc.label, 60, lines > 1 ? 104 : 118, 62, C.cream, t0, t, max, 700, "#000");
    if (sc.sub) words(c, sc.sub, 60, yb + (lines > 1 ? 54 : 64), 34, C.grey, t0 + (2 * BEAT_R36) / 30, t, max, 500);
    if (sc.icon) bandIcon(c, sc.icon, b, t);
    // the end card: Zyper's head by the name, popping in on the first beat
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
void bitmap; void rr;
