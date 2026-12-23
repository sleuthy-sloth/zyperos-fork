/**
 * The YouTube thumbnail of the r/SBCGaming video, 4:5 as the video (1080x1350): the room's wall,
 * a few of the handhelds ZyperOS runs on in pixel art (./hand.ts) on two
 * shelves, each screen on its own home (img/hh/home-<id>.png, the launcher's
 * own), Zyper's head, and a hook of a few words, large enough to read at a
 * phone's thumbnail size. YouTube makes a vertical video under 3 minutes a
 * Short and shows its thumbnail cut to 9:16, so the words stay in the middle
 * 9:16 band (x 160 to 919 of 1080).
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, continueRender, delayRender, Img, staticFile } from "remotion";
import { HANDS } from "../kit/hands";
import { C } from "./pixel";

export const TW = 1080, TH = 1350;
const PIX = '"Pixelify Sans", Lexend, sans-serif';
/** The launcher's own face (res/fonts/menu.ttf), for the small words: the pixel face's c and o look alike small */
const UI = '"ZyMenu", Lexend, sans-serif';
const fonts = delayRender("thumb-fonts");
Promise.all([
  new FontFace("Pixelify Sans", `url(${staticFile("fonts/pixelify-sans-latin.woff2")})`, { weight: "400 700" }).load(),
  new FontFace("ZyMenu", `url(${staticFile("fonts/menu.ttf")})`, { weight: "100 900" }).load(),
]).then((fs) => {
  fs.forEach((f) => (document.fonts as unknown as Set<FontFace>).add(f));
  continueRender(fonts);
});

/** The handhelds: id, scale (video pixels an art pixel), left, the shelf's top */
const ROW1 = ["pixel2", "r36s", "brick", "g350"], FOOT1 = 1054, FOOT2 = 1334, S = 3;
const PUT: { id: string; s: number; x: number; foot: number }[] = (() => {
  const total = ROW1.reduce((a, id) => a + HANDS[id].w * S, 0), gap = (TW - total) / (ROW1.length + 1);
  let x = gap;
  const out = ROW1.map((id) => { const p = { id, s: S, x: Math.round(x), foot: FOOT1 }; x += HANDS[id].w * S + gap; return p; });
  out.push({ id: "smartpro", s: S, x: Math.round((TW - HANDS.smartpro.w * S) / 2), foot: FOOT2 });
  return out;
})();
const rect = (p: (typeof PUT)[number]) => {
  const h = HANDS[p.id];
  return { x: p.x, y: p.foot - h.h * p.s, w: h.w * p.s, h: h.h * p.s };
};

function shelf(c: CanvasRenderingContext2D, x0: number, x1: number, y: number) {
  c.fillStyle = "rgba(0,0,0,.35)"; c.fillRect(x0 + 6, y + 18, x1 - x0, 8);
  c.fillStyle = "#8a5a3b"; c.fillRect(x0, y, x1 - x0, 14);
  c.fillStyle = "#a87250"; c.fillRect(x0, y, x1 - x0, 2);
  c.fillStyle = "#5c3a26"; c.fillRect(x0, y + 12, x1 - x0, 2);
}
/** Words with a hard pixel shadow */
function text(c: CanvasRenderingContext2D, s: string, x: number, y: number, size: number, col: string, sh = 6, centre = false) {
  c.font = `700 ${size}px ${PIX}`;
  c.textAlign = centre ? "center" : "left";
  c.fillStyle = "#000"; c.fillText(s, x + sh, y + sh);
  c.fillStyle = col; c.fillText(s, x, y);
  c.textAlign = "left";
}
/** A pill: lime with dark words, or dark with lime words */
function pill(c: CanvasRenderingContext2D, s: string, x: number, y: number, on: boolean) {
  c.font = `700 28px ${UI}`;
  const w = c.measureText(s).width + 32, h = 50;
  c.fillStyle = "#000"; c.fillRect(x + 5, y + 5, w, h);
  c.fillStyle = on ? C.lime : "#2b303d"; c.fillRect(x, y, w, h);
  if (!on) { c.fillStyle = C.lime; c.fillRect(x, y, w, 3); c.fillRect(x, y + h - 3, w, 3); c.fillRect(x, y, 3, h); c.fillRect(x + w - 3, y, 3, h); }
  c.fillStyle = on ? C.ink : C.lime; c.fillText(s, x + 16, y + 35);
  return w;
}

export const Thumb112: React.FC = () => {
  const back = useRef<HTMLCanvasElement>(null), front = useRef<HTMLCanvasElement>(null);
  useLayoutEffect(() => {
    const c = back.current!.getContext("2d")!;
    c.imageSmoothingEnabled = false;
    c.fillStyle = "#22262f"; c.fillRect(0, 0, TW, TH);
    c.fillStyle = "#2b303d"; for (let x = 12; x < TW; x += 36) c.fillRect(x, 0, 3, TH);
    // a warm light from above, on the shelves
    for (let i = 0; i < 8; i++) { c.fillStyle = "rgba(242,210,122,.03)"; c.fillRect(i * 20, 640 + i * 10, TW - i * 40, TH - 640 - i * 10); }
    shelf(c, 20, TW - 20, FOOT1);
    shelf(c, 20, TW - 20, FOOT2);
    for (const p of PUT) {
      const h = HANDS[p.id], r = rect(p);
      c.fillStyle = "rgba(0,0,0,.3)"; c.fillRect(r.x + 4 * p.s, p.foot - p.s, (h.w - 6) * p.s, 2 * p.s);
      c.drawImage(h.sprite(), 0, 0, h.w, h.h, r.x, r.y, r.w, r.h);
    }
    const f = front.current!.getContext("2d")!;
    f.imageSmoothingEnabled = false;
    f.clearRect(0, 0, TW, TH);
    // the hook, centred: YouTube shows a vertical video's thumbnail cut to 9:16
    // (a Short), so every word stays inside SAFE
    const mid = TW / 2;
    text(f, "FREE", mid, 400, 230, C.lime, 10, true);
    text(f, "FIRMWARE", mid, 520, 128, C.cream, 8, true);
    f.font = `600 52px ${UI}`; f.textAlign = "center";
    f.fillStyle = "#000"; f.fillText("for your retro handheld", mid + 5, 584);
    f.fillStyle = C.grey; f.fillText("for your retro handheld", mid, 578);
    f.textAlign = "left";
    // what makes people click: three short promises, in one centred row
    const words = ["Open source", "Saves sync", "9 handhelds"];
    f.font = `700 28px ${UI}`;
    const ws = words.map((w) => f.measureText(w).width + 32), all = ws.reduce((a, b) => a + b, 0) + 12 * (words.length - 1);
    let x = mid - all / 2;
    words.forEach((w, k) => { pill(f, w, x, 598, k === 0); x += ws[k] + 12; });
  });
  return (
    <AbsoluteFill style={{ background: "#22262f" }}>
      <canvas ref={back} width={TW} height={TH} style={{ position: "absolute", inset: 0 }} />
      {PUT.map((p) => {
        const h = HANDS[p.id], r = rect(p);
        return (
          <Img key={p.id} src={staticFile(`img/hh/thumb-${p.id}.png`)}
            style={{ position: "absolute", left: r.x + h.scr.x * p.s, top: r.y + h.scr.y * p.s, width: h.scr.w * p.s, height: h.scr.h * p.s }} />
        );
      })}
      <canvas ref={front} width={TW} height={TH} style={{ position: "absolute", inset: 0 }} />
      {/* ZyperOS's own lockup (res/readme/lockup.png): Zyper and the wordmark */}
      <Img src={staticFile("img/lockup.png")} style={{ position: "absolute", left: (TW - 560) / 2, top: 34, width: 560, height: 159 }} />
    </AbsoluteFill>
  );
};
