/**
 * The full-frame layers over the room (timeline.ts's `layer`), as the
 * r/SBCGaming video's (src/r112/layer.ts): the room's wall with pixel shelves.
 * "lineup", the poster: "ZyperOS 1.1.2" over the R36S family in pixel art
 * (../r112/hand.ts, one art pixel a millimetre, all to one scale), each screen
 * on its own home, each hopping in turn with its name lit. "clones": the clone
 * boards the R36S card has rows for (the 1.1.2 notes), a pill each.
 */
import { Hand } from "../kit/hands";
import { centred as centredKit, put, rowSlots, screenOf, shelf as shelfKit, wall as wallKit, WALL } from "../kit/shelves";
import { C, clamp, Ctx } from "./pixel";
import { R36, SceneR36, SCENES_R36 } from "./timeline";
import { drawBand, H, Now, PIX, stepped, W } from "./world";

export type Pic = { src: string; x: number; y: number; w: number; h: number };
type Slot = { hand: Hand; x: number; y: number; cx: number; foot: number; s: number; lit: boolean };

/** The family, three upright then two landscape, three video pixels an art pixel */
const S = 3;
const ROWS: { ids: string[]; foot: number }[] = [
  { ids: ["r36s", "r36splus", "rgb20s"], foot: 760 },
  { ids: ["r36h", "r46h"], foot: 1150 },
];
const ORDER = ["r36s", "r36splus", "rgb20s", "r36h", "r46h"];
const hop = (id: string, sc: SceneR36, b: number) => {
  if (sc.id !== "open") return { dy: 0, lit: false };
  const k = (b - (0.1 + ORDER.indexOf(id) * 0.6)) / 0.45;
  if (k < 0) return { dy: 0, lit: false };
  if (k >= 1) return { dy: 0, lit: true };
  return { dy: [0, -18, -30, -18, -6, 0][Math.floor(k * 6)], lit: true };
};
function lineup(sc: SceneR36, b: number): Slot[] {
  return ROWS.flatMap((row) => rowSlots(row.ids, row.foot, S, W, (id) => hop(id, sc, b).dy)
    .map((sl) => ({ ...sl, lit: hop(sl.hand.id, sc, b).lit })));
}

/** The clone boards, a pill each, half a beat apart */
const CLONES = ["R36XX", "K36", "R36 Ultra", "Soy Sauce (Y3506)", "G80C and G80CA", "R36S-V12 clones"];
const UI = '"ZyMenu", Lexend, sans-serif';

/** The pictures over the handhelds' screens: each one's own home */
export function layerPics(n: Now): Pic[] {
  const { sc, b } = n;
  if (sc.layer !== "lineup") return [];
  return lineup(sc, b).map((s) => ({ src: `img/hh/home-${s.hand.id}.png`, ...screenOf(s) }));
}

const wall = (c: Ctx) => wallKit(c, W, H);
const shelf = (c: Ctx, y: number) => shelfKit(c, y, 24, W - 24);
const centred = (c: Ctx, text: string, x: number, y: number, size: number, color: string, weight = 700, font = PIX) =>
  centredKit(c, text, x, y, size, color, font, weight);

export function drawLayerBack(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  wall(c);
  if (sc.layer === "lineup") {
    for (const row of ROWS) shelf(c, row.foot);
    for (const s of lineup(sc, b)) put(c, s);
  }
}

export function drawLayerFront(c: Ctx, n: Now) {
  const { sc, b } = n;
  c.clearRect(0, 0, W, H);
  if (!sc.layer) return;
  c.imageSmoothingEnabled = false;
  if (sc.layer === "lineup") {
    for (const s of lineup(sc, b)) centred(c, s.hand.name, s.cx, s.foot + 56, 34, s.lit ? C.lime : C.cream, 700);
    // the poster's words, standing from frame 0
    c.font = `700 104px ${PIX}`; c.fillStyle = "#000"; c.fillText("ZyperOS 1.1.2", 66, 140);
    c.fillStyle = C.cream; c.fillText("ZyperOS 1.1.2", 60, 134);
    c.font = `700 56px ${PIX}`; c.fillStyle = "#000"; c.fillText("for the R36S and its family", 64, 224);
    c.fillStyle = C.lime; c.fillText("for the R36S and its family", 60, 218);
  } else if (sc.layer === "clones") {
    // the pills, in rows, centred, larger than the r/SBCGaming video's
    c.font = `700 46px ${UI}`;
    const pw = CLONES.map((t) => c.measureText(t).width + 56), rows: number[][] = [[0, 1, 2], [3], [4], [5]];
    rows.forEach((row, r) => {
      const tw = row.reduce((a, i) => a + pw[i], 0) + 22 * (row.length - 1);
      let x = (W - tw) / 2;
      row.forEach((i) => {
        const at = 0.3 + i * 0.5, y = 420 + r * 130;
        if (b >= at) {
          const pop = [0.6, 1.12, 1][Math.min(2, Math.floor((b - at) * 10))];
          c.save(); c.translate(x + pw[i] / 2, y + 40); c.scale(pop, pop);
          c.fillStyle = "#000"; c.fillRect(-pw[i] / 2 + 6, -34, pw[i], 80);
          c.fillStyle = "#2b303d"; c.fillRect(-pw[i] / 2, -40, pw[i], 80);
          c.fillStyle = C.lime; c.fillRect(-pw[i] / 2, -40, pw[i], 4); c.fillRect(-pw[i] / 2, 36, pw[i], 4);
          c.fillRect(-pw[i] / 2, -40, 4, 80); c.fillRect(pw[i] / 2 - 4, -40, 4, 80);
          c.font = `700 46px ${UI}`; c.textAlign = "center"; c.fillStyle = C.cream; c.fillText(CLONES[i], 0, 16); c.textAlign = "left";
          c.restore();
        }
        x += pw[i] + 22;
      });
    });
    if (b >= 3.5) centred(c, "and many more boards", W / 2, 1000, 40, C.grey, 600, UI);
  }
  if (sc.label) drawBand(c, n);
  const into = n.frame - R36.starts[n.i];
  if (n.i > 0 && into < 5 && !SCENES_R36[n.i - 1].layer) {
    const blk = 54;
    c.fillStyle = WALL;
    for (let by = 0; by * blk < H; by++) for (let bx = 0; bx * blk < W; bx++)
      if (((bx * 7 + by * 13) % 5) / 5 >= into / 5) c.fillRect(bx * blk, by * blk, blk, blk);
  }
  void clamp; void stepped;
}
