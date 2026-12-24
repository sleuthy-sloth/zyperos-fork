/**
 * Pixel art for zyperos.com from the videos' own drawings (../r112/pixel.ts,
 * ../kit/icons.ts): a sheet of icons, Zyper's head and Zyper asleep, each in
 * a 160 x 160 cell on a transparent ground, one art pixel to 8 video pixels.
 * A mock of the landing page crops the cells: `npx remotion still SiteArt
 * out/site-art/sheet.png --image-format=png`.
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill } from "remotion";
import { icon, zyperHead, zyperHero } from "../r112/pixel";

export const SITE_ART = ["cart", "folder", "note", "card", "crate", "plug", "star", "trophy", "sd", "lock", "chip", "drive", "disc", "shield"];
export const CELL = 160;
export const W = CELL * (SITE_ART.length + 2), H = CELL * 2;

export const SiteArt: React.FC = () => {
  const ref = useRef<HTMLCanvasElement>(null);
  useLayoutEffect(() => {
    const c = ref.current!.getContext("2d")!;
    c.clearRect(0, 0, W, H);
    c.imageSmoothingEnabled = false;
    const put = (im: HTMLCanvasElement, cx: number, cy: number, q: number) =>
      c.drawImage(im, Math.round(cx - (im.width * q) / 2), Math.round(cy - (im.height * q) / 2), im.width * q, im.height * q);
    SITE_ART.forEach((n, i) => put(icon(n), i * CELL + CELL / 2, CELL / 2, 8));
    put(zyperHead(32), SITE_ART.length * CELL + CELL / 2, CELL / 2, 4);
    // Zyper asleep, lying down, eyes shut: the second row, two cells wide
    put(zyperHero({ duck: 1, shut: true, breath: 0.5 }, 0), CELL, CELL + CELL / 2, 5);
  });
  return (
    <AbsoluteFill>
      <canvas ref={ref} width={W} height={H} />
    </AbsoluteFill>
  );
};
