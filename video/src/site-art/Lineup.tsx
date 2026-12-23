/**
 * Every handheld ZyperOS Installer offers, in pixel art on one wooden shelf,
 * each on its own home, for zyperos.com: the kit's sprites (../kit/hands.ts,
 * one art pixel a millimetre) at two video pixels each, in the site's order,
 * on a clear ground, with no names (the page writes them).
 *   npx remotion still SiteLineup out/site-art/lineup.png --image-format=png
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, Img, staticFile } from "remotion";
import { put, rowSlots, screenOf, shelf } from "../kit/shelves";

export const LW = 2080, LH = 370;
const S = 2, FOOT = 332;
const IDS = ["brick", "brickpro", "smartpro", "smartpros", "r36s", "pixel2", "rgb20s", "g350", "rg35xxsp"];

export const SiteLineup: React.FC = () => {
  const ref = useRef<HTMLCanvasElement>(null);
  const slots = rowSlots(IDS, FOOT, S, LW);
  useLayoutEffect(() => {
    const c = ref.current!.getContext("2d")!;
    c.clearRect(0, 0, LW, LH);
    c.imageSmoothingEnabled = false;
    shelf(c, FOOT, 8, LW - 8);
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
