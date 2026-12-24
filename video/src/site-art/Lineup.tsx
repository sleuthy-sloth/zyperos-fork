/**
 * Every handheld ZyperOS Installer offers, in pixel art on two wooden
 * shelves, the upright ones over the wide ones, each on its own home, for
 * zyperos.com: the kit's sprites (../kit/hands.ts, one art pixel a
 * millimetre) at two video pixels each, in the site's order on each shelf, on
 * a clear ground, with no names (the page writes them). site/tip.css cuts
 * five of them out by their place here.
 *   npx remotion still SiteLineup out/site-art/lineup.png --image-format=png
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, Img, staticFile } from "remotion";
import { put, rowSlots, screenOf, shelf } from "../kit/shelves";

export const LW = 2080, LH = 600;
const S = 2;
const SHELVES = [
  { foot: 332, ids: ["brick", "brickpro", "r36s", "r36splus", "pixel2", "rgb20s", "g350", "rg35xxsp"] },
  { foot: 562, ids: ["smartpro", "smartpros", "r36h", "r46h", "r36hpromax"] },
];
/** Every handheld's place in the picture */
export const lineup = () => SHELVES.flatMap(({ foot, ids }) => rowSlots(ids, foot, S, LW));

export const SiteLineup: React.FC = () => {
  const ref = useRef<HTMLCanvasElement>(null);
  const slots = lineup();
  useLayoutEffect(() => {
    const c = ref.current!.getContext("2d")!;
    c.clearRect(0, 0, LW, LH);
    c.imageSmoothingEnabled = false;
    for (const { foot } of SHELVES) shelf(c, foot, 8, LW - 8);
    for (const s of slots) put(c, s);
  });
  return (
    <AbsoluteFill>
      <canvas ref={ref} width={LW} height={LH} style={{ position: "absolute", inset: 0 }} />
      {slots.map((s) => {
        const r = screenOf(s);
        return <Img key={s.hand.id} src={staticFile(`img/hh/home-${s.hand.id}.png`)}
          style={{ position: "absolute", left: r.x, top: r.y, width: r.w, height: r.h }} />;
      })}
    </AbsoluteFill>
  );
};
