/**
 * The plain cut (./timeline.ts): the launcher's recording on a light ground,
 * full width, and its scene's caption below, in the launcher's own face.
 * Cuts on the scene lines; the caption fades in over 4 frames.
 */
import React from "react";
import { AbsoluteFill, Audio, continueRender, delayRender, Img, OffthreadVideo, Sequence, staticFile, useCurrentFrame } from "remotion";
import { ease } from "../anim";
import type { Footage } from "../parts";
import { SOUND_CUES } from "../sounds";
import { Clip, FPS } from "../timeline";
import { BEAT_R112 as BEAT, TRACK_R112 as MUSIC } from "../r112/music";
import { S112 } from "./timeline";

export const W = 1080, H = 1350;
export type Simple112Props = { footage: Footage; draft?: boolean };

const font = delayRender("fonts");
new FontFace("ZyMenu", `url(${staticFile("fonts/menu.ttf")})`, { weight: "100 900" }).load().then((f) => {
  (document.fonts as unknown as Set<FontFace>).add(f);
  continueRender(font);
});

const GROUND = "#ecebe4", INK = "#22252a", DIM = "#5d6168";
const SW = 1000, SX = (W - SW) / 2, MID = 590;

const aspect = (c: Clip) =>
  c.kind === "take" ? (c.take.startsWith("sp-") ? 1624 / 912 : 4 / 3) : c.kind === "image" ? 1440 / 900 : 4 / 3;

const Shot: React.FC<{ c: Clip }> = ({ c }) => {
  const h = Math.round(SW / aspect(c));
  const style: React.CSSProperties = { position: "absolute", left: SX, top: MID - h / 2, width: SW, height: h,
    borderRadius: 18, overflow: "hidden", boxShadow: "0 10px 40px rgba(0,0,0,0.18)", background: "#000" };
  return (
    <div style={style}>
      {c.kind === "image" ? (
        <Img src={staticFile(c.src)} style={{ width: "100%", height: "100%", objectFit: "cover" }} />
      ) : (
        <OffthreadVideo muted src={staticFile(c.kind === "take" ? `footage/${c.take}.mp4` : c.src)} playbackRate={c.rate}
          startFrom={Math.round((c.fromMs / 1000) * FPS)} style={{ width: "100%", height: "100%" }} />
      )}
    </div>
  );
};

export const Simple112: React.FC<Simple112Props> = ({ footage }) => {
  const frame = useCurrentFrame();
  const have = (c: Clip) => c.kind !== "take" || footage[c.take] !== undefined;
  const clips = S112.clips.filter(have);
  const i = S112.sceneAt(frame);
  const sc = S112.scenes[i];
  const fade = i === 0 ? 1 : ease(frame, S112.starts[i], S112.starts[i] + 4);
  const cues = SOUND_CUES(footage, { ...S112, clips });
  return (
    <AbsoluteFill style={{ background: GROUND, fontFamily: "ZyMenu" }}>
      <Img src={staticFile("img/lockup-light.png")} style={{ position: "absolute", left: (W - 330) / 2, top: 48, width: 330, height: 94 }} />
      {clips.map((c, k) => (
        <Sequence key={k} from={c.at} durationInFrames={c.len} layout="none">
          <Shot c={c} />
        </Sequence>
      ))}
      <div style={{ position: "absolute", left: 60, right: 60, top: 1030, textAlign: "center", opacity: fade }}>
        <div style={{ fontSize: 66, fontWeight: 600, color: INK, lineHeight: 1.15 }}>{sc.label}</div>
        {sc.sub && <div style={{ marginTop: 22, fontSize: 42, fontWeight: 400, color: DIM, lineHeight: 1.2 }}>{sc.sub}</div>}
      </div>
      <Audio src={staticFile(`music/${MUSIC.file}`)} startFrom={Math.round(MUSIC.startS * FPS)}
        volume={(f) => MUSIC.gain * (1 - ease(f, S112.total - 2 * BEAT, S112.total))} />
      {cues.map((cue, k) => (
        <Sequence key={`s${k}`} from={cue.frame} durationInFrames={20} layout="none">
          <Audio src={staticFile(`audio/ui/${cue.sound}.wav`)} volume={0.5 * (cue.volume ?? 1)} />
        </Sequence>
      ))}
    </AbsoluteFill>
  );
};
