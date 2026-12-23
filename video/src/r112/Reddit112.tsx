/**
 * The 1.1.2 video for r/SBCGaming: ZyperOS first, then what 1.1.2 brings.
 * The TrimUI launch video's pixel room (src/trimui), the Brick and the Smart
 * Pro on the desk, each screen playing the launcher's own frames
 * (video/footage/takes.py's brick-* and sp-* takes, and r112-shots.py's for
 * Sync's screens), and a full-frame layer over it (./layer.ts): the
 * handhelds it runs on, in pixel art, on shelves.
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, Audio, continueRender, delayRender, Img, OffthreadVideo, Sequence, staticFile, useCurrentFrame } from "remotion";
import { ease } from "../anim";
import type { Footage } from "../parts";
import { SOUND_CUES } from "../sounds";
import { Clip, FPS } from "../timeline";
import { drawLayerBack, drawLayerFront, layerPics } from "./layer";
import { BEAT_R112 as BEAT, TRACK_R112 as MUSIC } from "./music";
import { clipDev, laptopAt, R112, R112B, SCENES_R } from "./timeline";
import { camAt, drawOver, drawWorld, H, nowAt, p2Joined, rects, room, videoRect, W } from "./world";

export { W, H };
export type Reddit112Props = { footage: Footage; draft?: boolean };

/** Pixelify Sans (the captions) and the launcher's own face, res/fonts/menu.ttf (the clone boards' pills), before the first frame */
const font = delayRender("fonts");
Promise.all([
  new FontFace("Pixelify Sans", `url(${staticFile("fonts/pixelify-sans-latin.woff2")})`, { weight: "400 700" }).load(),
  new FontFace("ZyMenu", `url(${staticFile("fonts/menu.ttf")})`, { weight: "100 900" }).load(),
]).then((fs) => {
  fs.forEach((f) => (document.fonts as unknown as Set<FontFace>).add(f));
  continueRender(font);
});

const ScreenClips: React.FC<{ clips: Clip[]; home?: string }> = ({ clips, home }) => (
  <>
    {home && <Img src={staticFile(home)} style={{ position: "absolute", inset: 0, width: "100%", height: "100%" }} />}
    {clips.map((c, i) => (
      <Sequence key={i} from={c.at} durationInFrames={c.len} layout="none">
        {c.kind === "image" ? (
          <div style={{ position: "absolute", inset: 0, background: "#000" }}>
            <Img src={staticFile(c.src)} style={{ width: "100%", height: "100%", objectFit: "contain", imageRendering: "pixelated" }} />
          </div>
        ) : (
          <OffthreadVideo muted src={staticFile(c.kind === "take" ? `footage/${c.take}.mp4` : c.src)} playbackRate={c.rate}
            startFrom={Math.round((c.fromMs / 1000) * FPS)} style={{ position: "absolute", inset: 0, width: "100%", height: "100%" }} />
        )}
      </Sequence>
    ))}
  </>
);

const box = (r: { x: number; y: number; w: number; h: number }): React.CSSProperties => ({
  position: "absolute", left: r.x, top: r.y, width: r.w, height: r.h, overflow: "hidden", background: "#0c0e0d",
});

export const Reddit112: React.FC<Reddit112Props> = ({ footage }) => {
  const frame = useCurrentFrame();
  const n = nowAt(frame);
  const v = camAt(frame);
  const r = rects(n);
  const worldRef = useRef<HTMLCanvasElement>(null);
  const overRef = useRef<HTMLCanvasElement>(null);
  const backRef = useRef<HTMLCanvasElement>(null);
  const frontRef = useRef<HTMLCanvasElement>(null);

  useLayoutEffect(() => {
    const rc = room(), wc = rc.getContext("2d")!;
    drawWorld(wc, n);
    const c = worldRef.current!.getContext("2d")!;
    c.imageSmoothingEnabled = false;
    c.fillStyle = "#181b22";
    c.fillRect(0, 0, W, H);
    c.drawImage(rc, v.vx, v.vy, W / v.sc, H / v.sc, 0, 0, W, H);
    drawOver(overRef.current!.getContext("2d")!, n, v);
    drawLayerBack(backRef.current!.getContext("2d")!, n);
    drawLayerFront(frontRef.current!.getContext("2d")!, n);
  });

  const have = (c: Clip) => c.kind !== "take" || footage[c.take] !== undefined;
  const on = (dev: "brick" | "sp") => [
    ...R112.clips.filter((c) => clipDev(c.scene, false) === dev),
    ...R112B.clips.filter((c) => clipDev(c.scene, true) === dev),
  ].filter(have);
  const sc = SCENES_R[n.i];
  const page = laptopAt(sc, n.b);
  const cues = SOUND_CUES(footage, { ...R112, clips: R112.clips.filter(have) });
  const layer = sc.layer;
  return (
    <AbsoluteFill style={{ background: "#181b22" }}>
      <canvas ref={worldRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      <div style={box(videoRect(v, r.brick))}>
        <ScreenClips clips={on("brick")} home="img/tu/brick-home.png" />
      </div>
      <div style={box(videoRect(v, r.sp))}>
        <ScreenClips clips={on("sp")} home="img/tu/sp-home.png" />
      </div>
      {r.laptop && page && (
        <div style={box(videoRect(v, r.laptop))}>
          <Img src={staticFile(page)} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      {r.phone && p2Joined(n.gb) && (
        <div style={box(videoRect(v, r.phone))}>
          <Img src={staticFile("img/play-phone.png")} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      <canvas ref={overRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      {/* The layers: always there, shown only in their scenes, so their videos stay mounted */}
      <AbsoluteFill style={{ opacity: layer ? 1 : 0 }}>
        <canvas ref={backRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
        {layerPics(n).map((p, i) => (
          <Img key={`${p.src}-${i}`} src={staticFile(p.src)}
            style={{ position: "absolute", left: p.x, top: p.y, width: p.w, height: p.h }} />
        ))}
        <canvas ref={frontRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      </AbsoluteFill>
      <Audio src={staticFile(`music/${MUSIC.file}`)} startFrom={Math.round(MUSIC.startS * FPS)}
        volume={(f) => MUSIC.gain * (1 - ease(f, R112.total - 2 * BEAT, R112.total))} />
      {cues.map((cue, i) => (
        <Sequence key={`s${i}`} from={cue.frame} durationInFrames={20} layout="none">
          <Audio src={staticFile(`audio/ui/${cue.sound}.wav`)} volume={0.5 * (cue.volume ?? 1)} />
        </Sequence>
      ))}
    </AbsoluteFill>
  );
};
