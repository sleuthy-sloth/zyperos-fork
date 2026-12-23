/**
 * The full-frame layers over the room (timeline.ts's `layer`), on the room's
 * wall: "lineup", the poster, the four TrimUI handhelds ZyperOS runs on in
 * pixel art (../kit/hands.ts, one art pixel a millimetre, all to one scale) on
 * two shelves, each screen on its own home, each hopping in turn with its name
 * lit; "brickpro" and "smartpros", that handheld close up, its screen showing
 * its own pages (its drawing in the tutorial, its LED Lights zones). TU112.tsx
 * lays the pictures from `layerPics` over the screens; the back canvas is
 * drawn under them, the front one over them.
 */
import { Hand } from "../kit/hands";
import { centred as centredKit, put as putKit, rowSlots, screenOf, shelf as shelfKit, wall as wallKit, WALL } from "../kit/shelves";
import { C, clamp, Ctx } from "./pixel";
import { R112, SceneR, SCENES_R } from "./timeline";
import { drawBand, H, Now, PIX, stepped, W } from "./world";

export type Pic = { src: string; x: number; y: number; w: number; h: number };

/* ---------- the four on two shelves, three video pixels an art pixel ---------- */
const S = 3;
const ROWS: { ids: string[]; foot: number }[] = [
  { ids: ["brick", "smartpro"], foot: 640 },
  { ids: ["brickpro", "smartpros"], foot: 1180 },
];
/** The poster: they stand from frame 0, and
 * each hops on its shelf half a beat after the one before, its name lit while it does */
const ORDER = ["brick", "brickpro", "smartpro", "smartpros"];
const hopAt = (id: string) => 0.05 + ORDER.indexOf(id) * 0.4;
const fall = (id: string, sc: SceneR, b: number) => {
  if (sc.id !== "open") return { show: true, dy: 0, lit: false };
  const k = (b - hopAt(id)) / 0.4;
  if (k < 0 || k >= 1) return { show: true, dy: 0, lit: k >= 1 };
  return { show: true, dy: [0, -16, -26, -16, -6, 0][Math.floor(k * 6)], lit: true };
};
type Slot = { hand: Hand; x: number; y: number; cx: number; foot: number; show: boolean; s: number; lit?: boolean };
function lineup(sc: SceneR, b: number): Slot[] {
  return ROWS.flatMap((row) => rowSlots(row.ids, row.foot, S, W, (id) => fall(id, sc, b).dy)
    .map((sl) => ({ ...sl, show: fall(sl.hand.id, sc, b).show, lit: fall(sl.hand.id, sc, b).lit })));
}

/* ---------- one handheld close up ("brickpro", "smartpros"): it drops in, its screen shows its own pages ---------- */
const SOLO: Record<string, { id: string; s: number; foot: number; pics: [number, string][] }> = {
  brickpro: { id: "brickpro", s: 6, foot: 1230,
    pics: [[0, "stills/tu-bp-solo/tour-a.png"], [4, "stills/tu-bp-solo/lights-zones-back.png"]] },
  smartpros: { id: "smartpros", s: 5, foot: 1080,
    pics: [[0, "stills/tu-sps-solo/tour-a.png"], [4, "stills/tu-sps-solo/lights-zones.png"]] },
};
function soloSlot(sc: SceneR, b: number): Slot | null {
  const so = sc.layer ? SOLO[sc.layer] : undefined;
  if (!so) return null;
  const k = stepped(clamp(b / 0.4, 0, 1), 6);
  const dy = [-120, -80, -40, 0, -12, 0, 0][Math.round(k * 6)];
  return { ...rowSlots([so.id], so.foot, so.s, W, () => dy)[0], show: true, lit: true };
}

/** The pictures over the handhelds' screens: each one's own home, or the close-up's pages */
export function layerPics(n: Now): Pic[] {
  const { sc, b } = n;
  const so = soloSlot(sc, b);
  if (so) {
    let pic = "";
    for (const [at, p] of SOLO[sc.layer!].pics) if (b >= at) pic = p;
    return [{ src: pic, ...screenOf(so) }];
  }
  const slots = sc.layer === "lineup" ? lineup(sc, b) : [];
  const pics: Pic[] = slots.filter((s) => s.show).map((s) => ({
    src: `img/hh/home-${s.hand.id}.png`, ...screenOf(s),
  }));
  // the poster's name: ZyperOS's own lockup (res/readme/lockup.png), as the pixel font draws its Z like a 2
  if (sc.id === "open") pics.push({ src: "img/lockup.png", x: 34, y: 30, w: 560, h: 159 });
  return pics;
}

/* ---------- the back: the wall, the shelves, the handhelds ---------- */
const wall = (c: Ctx) => wallKit(c, W, H);
const shelf = (c: Ctx, y: number) => shelfKit(c, y, 24, W - 24);
const put = putKit;

export function drawLayerBack(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  wall(c);
  if (sc.layer === "lineup") {
    for (const row of ROWS) shelf(c, row.foot);
    for (const s of lineup(sc, b)) if (s.show) put(c, s);
  } else {
    const so = soloSlot(sc, b);
    if (so) { shelf(c, so.foot); put(c, so); }
  }
}

/* ---------- the front: the names, the title, the band ---------- */
const UI = '"ZyMenu", Lexend, sans-serif';
const centred = (c: Ctx, text: string, x: number, y: number, size: number, color: string, weight = 700) =>
  centredKit(c, text, x, y, size, color, PIX, weight);

export function drawLayerFront(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  if (sc.layer === "lineup") {
    for (const s of lineup(sc, b)) if (s.show) centred(c, s.hand.name, s.cx, s.foot + 50, s.hand.name.length > 15 ? 25 : 27, s.lit ? C.lime : C.cream, 600);
    if (sc.id === "open") {
      // the poster: the name and what it is, standing from frame 0
      // the version in the launcher's own face beside the lockup, and what it is for, from frame 0
      c.font = `700 96px ${UI}`; c.fillStyle = "#000"; c.fillText("1.1.2", 618, 145);
      c.fillStyle = C.cream; c.fillText("1.1.2", 612, 139);
      c.font = `700 52px ${PIX}`; c.fillStyle = "#000"; c.fillText("for your TrimUI handheld", 64, 249);
      c.fillStyle = C.lime; c.fillText("for your TrimUI handheld", 60, 243);
    }
  }
  const so = soloSlot(sc, b);
  if (so) centred(c, so.hand.name, so.cx, so.foot + 56, 40, C.lime, 700);
  if (sc.label) drawBand(c, n);
  // a pixel dissolve from the room into the layer, over its first five frames
  const into = n.frame - R112.starts[n.i];
  if (n.i > 0 && into < 5 && SCENES_R[n.i - 1].layer !== sc.layer) {
    const blk = 54;
    c.fillStyle = WALL;
    for (let by = 0; by * blk < H; by++) for (let bx = 0; bx * blk < W; bx++)
      if (((bx * 7 + by * 13) % 5) / 5 >= into / 5) c.fillRect(bx * blk, by * blk, blk, blk);
  }
}
