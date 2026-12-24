/**
 * The handhelds on pixel shelves, as the 1.1.2 videos show them (src/r112's
 * poster and src/r36-112's): the room's night wall, wooden shelf boards, a
 * row of handhelds (./hands.ts) spread evenly on a shelf at one scale, their
 * names under them. A video lays each handheld's own home over its screen
 * from rowSlots' rectangles (Slot.hand.scr times Slot.s).
 */
import { Hand, HANDS } from "./hands";

type Ctx = CanvasRenderingContext2D;
export const WALL = "#22262f";
export type Slot = { hand: Hand; x: number; y: number; cx: number; foot: number; s: number };

/** The room's wall, its stripes */
export function wall(c: Ctx, W: number, H: number) {
  c.fillStyle = WALL; c.fillRect(0, 0, W, H);
  c.fillStyle = "#2b303d"; for (let x = 12; x < W; x += 36) c.fillRect(x, 0, 3, H);
}

/** A wooden shelf board from x0 to x1, its top at y, two brackets under it */
export function shelf(c: Ctx, y: number, x0: number, x1: number) {
  c.fillStyle = "rgba(0,0,0,.3)"; c.fillRect(x0 + 6, y + 18, x1 - x0, 8);
  c.fillStyle = "#8a5a3b"; c.fillRect(x0, y, x1 - x0, 14);
  c.fillStyle = "#a87250"; c.fillRect(x0, y, x1 - x0, 2);
  c.fillStyle = "#5c3a26"; c.fillRect(x0, y + 12, x1 - x0, 2);
  c.fillStyle = "#3e271a"; [x0 + 30, x1 - 42].forEach((x) => c.fillRect(x, y + 14, 12, 16));
}

/** Handhelds spread evenly across a width W, standing on a shelf whose top is at foot, s video pixels an art pixel;
 * dy(id) lifts one (a hop) */
export function rowSlots(ids: string[], foot: number, s: number, W: number, dy: (id: string) => number = () => 0): Slot[] {
  const hands = ids.map((id) => HANDS[id]);
  const total = hands.reduce((a, h) => a + h.w * s, 0), gap = (W - total) / (hands.length + 1);
  let x = gap;
  return hands.map((hand) => {
    const sl = { hand, x: Math.round(x), y: foot - hand.h * s + dy(hand.id), cx: x + (hand.w * s) / 2, foot, s };
    x += hand.w * s + gap;
    return sl;
  });
}

/** A handheld's sprite at its slot, nearest-neighbour, its shadow on the shelf */
export function put(c: Ctx, slot: Slot) {
  const im = slot.hand.sprite();
  c.imageSmoothingEnabled = false;
  c.fillStyle = "rgba(0,0,0,.28)"; c.fillRect(Math.round(slot.x + 4 * slot.s), slot.foot - slot.s, Math.round((slot.hand.w - 6) * slot.s), 2 * slot.s);
  c.drawImage(im, 0, 0, slot.hand.w, slot.hand.h, slot.x, Math.round(slot.y), slot.hand.w * slot.s, slot.hand.h * slot.s);
}

/** Where a slot's screen is, in video pixels, for the home laid over it */
export const screenOf = (sl: Slot) => ({
  x: sl.x + sl.hand.scr.x * sl.s, y: sl.y + sl.hand.scr.y * sl.s, w: sl.hand.scr.w * sl.s, h: sl.hand.scr.h * sl.s,
});

/** Words centred at x, with a hard pixel shadow */
export function centred(c: Ctx, text: string, x: number, y: number, size: number, color: string, font: string, weight = 700) {
  c.font = `${weight} ${size}px ${font}`;
  c.textAlign = "center"; c.fillStyle = "#000"; c.fillText(text, x + 3, y + 3);
  c.fillStyle = color; c.fillText(text, x, y);
  c.textAlign = "left";
}
