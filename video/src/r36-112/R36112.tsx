/**
 * The R36S 1.1.2 video, for r/R36S: the R36S launch video's pixel room
 * (./world.ts), the R36S's screen playing the launcher's own frames, and the
 * full-frame layers over it (./layer.ts): the R36S family on shelves in pixel
 * art, then the clone boards.
 */
import React, { useLayoutEffect, useRef } from "react";
import { AbsoluteFill, Audio, continueRender, delayRender, Img, OffthreadVideo, Sequence, staticFile, useCurrentFrame } from "remotion";
import { ease } from "../anim";
import type { Footage } from "../parts";
import { SOUND_CUES } from "../sounds";
import { Clip, FPS } from "../timeline";
import { BEAT_R36 as BEAT, TRACK_R36 as MUSIC } from "./music";
import { drawLayerBack, drawLayerFront, layerPics } from "./layer";
import { laptopAt, R36, SCENES_R36 } from "./timeline";
import { camAt, drawOver, drawWorld, H, nowAt, p2Joined, rects, room, videoRect, W } from "./world";

export { W, H };
export type R36112Props = { footage: Footage };

/** Pixelify Sans, the captions' pixel font (OFL), before the first frame */
const font = delayRender("fonts");
Promise.all([
  new FontFace("Pixelify Sans", `url(${staticFile("fonts/pixelify-sans-latin.woff2")})`, { weight: "400 700" }).load(),
  new FontFace("ZyMenu", `url(${staticFile("fonts/menu.ttf")})`, { weight: "100 900" }).load(),
]).then((fs) => {
  fs.forEach((f) => (document.fonts as unknown as Set<FontFace>).add(f));
  continueRender(font);
});

/** The R36S's screen: the clips of the scenes, each filling it */
const ScreenClips: React.FC<{ clips: Clip[] }> = ({ clips }) => (
  <>
    {clips.map((c, i) => (
      <Sequence key={i} from={c.at} durationInFrames={c.len} layout="none">
        {c.kind === "image" ? (
          <Img src={staticFile(c.src)} style={{ position: "absolute", inset: 0, width: "100%", height: "100%" }} />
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

export const R36112: React.FC<R36112Props> = ({ footage }) => {
  const frame = useCurrentFrame();
  const n = nowAt(frame);
  const v = camAt(frame);
  const r = rects(n.gb);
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

  const sc = SCENES_R36[n.i];
  const page = laptopAt(sc, n.b);
  // the Pixel 2's screen: the scene's picture, or the one before it while it slides off
  const p2pic = sc.p2pic ?? SCENES_R36.slice(0, n.i).reverse().find((x) => x.p2pic)?.p2pic ?? "img/pokemon-red.png";
  const cues = SOUND_CUES(footage, R36);
  return (
    <AbsoluteFill style={{ background: "#181b22" }}>
      <canvas ref={worldRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      <div style={box(videoRect(v, r.r36))}>
        <ScreenClips clips={R36.clips} />
      </div>
      {r.laptop && page && (
        <div style={box(videoRect(v, r.laptop))}>
          <Img src={staticFile(page)} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      {r.pixel2 && (
        <div style={box(videoRect(v, r.pixel2))}>
          <Img src={staticFile(p2pic)} style={{ width: "100%", height: "100%", objectFit: "cover" }} />
        </div>
      )}
      {r.phone && p2Joined(n.gb) && (
        <div style={box(videoRect(v, r.phone))}>
          <Img src={staticFile("img/play-phone.png")} style={{ width: "100%", height: "100%", objectFit: "cover", objectPosition: "top" }} />
        </div>
      )}
      <canvas ref={overRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      {/* The layers, shown only in their scenes */}
      <AbsoluteFill style={{ opacity: sc.layer ? 1 : 0 }}>
        <canvas ref={backRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
        {layerPics(n).map((p, i) => (
          <Img key={`${p.src}-${i}`} src={staticFile(p.src)} style={{ position: "absolute", left: p.x, top: p.y, width: p.w, height: p.h }} />
        ))}
        <canvas ref={frontRef} width={W} height={H} style={{ position: "absolute", inset: 0 }} />
      </AbsoluteFill>
      <Audio src={staticFile(`music/${MUSIC.file}`)} startFrom={Math.round(MUSIC.startS * FPS)}
        volume={(f) => MUSIC.gain * (1 - ease(f, R36.total - 2 * BEAT, R36.total))} />
      {cues.map((cue, i) => (
        <Sequence key={`s${i}`} from={cue.frame} durationInFrames={20} layout="none">
          <Audio src={staticFile(`audio/ui/${cue.sound}.wav`)} volume={0.5 * (cue.volume ?? 1)} />
        </Sequence>
      ))}
    </AbsoluteFill>
  );
};
