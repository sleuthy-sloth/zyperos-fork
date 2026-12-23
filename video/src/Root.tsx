import React from "react";
import { CalculateMetadataFunction, Composition, staticFile, Still } from "remotion";
import { Tour, TourProps } from "./Tour";
import { Poster, PosterProps } from "./Poster";
import { Clip, CLIPS, FPS, TOTAL } from "./timeline";
import { H as REDDIT_H, Reddit, RedditProps, W as REDDIT_W } from "./reddit/Reddit";
import { REDDIT } from "./reddit/timeline";
import { Release106, Release106Props } from "./v106/Release106";
import { PAIR, R106 } from "./v106/timeline";
import { Release110, Release110Props } from "./v110/Release110";
import { PAIR110, R110 } from "./v110/timeline";
import { H as REDDIT110_H, Reddit110, Reddit110Props, W as REDDIT110_W } from "./reddit110/Reddit110";
import { PAIR_R110, REDDIT110 } from "./reddit110/timeline";
import { BrickIntro, BrickIntroProps, H as BRICK_INTRO_H, W as BRICK_INTRO_W } from "./brick-intro/BrickIntro";
import { BRICK_INTRO } from "./brick-intro/timeline";
import { H as R36_H, R36Launch, R36LaunchProps, W as R36_W } from "./r36s/R36Launch";
import { R36 } from "./r36s/timeline";
import { H as TU_H, TrimUILaunch, TrimUILaunchProps, W as TU_W } from "./trimui/TrimUILaunch";
import { TU, TU2 } from "./trimui/timeline";
import { H as R112_H, Reddit112, Reddit112Props, W as R112_W } from "./r112/Reddit112";
import { R112, R112B } from "./r112/timeline";
import { TH as R112_TH, Thumb112, TW as R112_TW } from "./r112/Thumb";
import { H as R36112_H, R36112, R36112Props, W as R36112_W } from "./r36-112/R36112";
import { H as ART_H, SiteArt, W as ART_W } from "./site-art/SiteArt";
import { LH, LW, SiteLineup } from "./site-art/Lineup";
import { H as TU112_H, TU112, TU112Props, W as TU112_W } from "./tu-112/TU112";
import { H as S112_H, Simple112, Simple112Props, W as S112_W } from "./simple-112/Simple112";
import { S112 } from "./simple-112/timeline";
import { R112 as TU_112, R112B as TU_112B } from "./tu-112/timeline";
import { R36 as R36_112 } from "./r36-112/timeline";

/** The footage index (video/footage/takes.py) and the device's screen rect (video/device) */
const load = async () => {
  const [footage, device] = await Promise.all([
    fetch(staticFile("footage/index.json")).then((r) => r.json()),
    fetch(staticFile("device/pixel2-front.json")).then((r) => r.json()),
  ]);
  return { footage, device };
};

/** Every clip inside its take: a scene longer than its footage would show black */
const check = (footage: Record<string, { ms: number }>, clips: Clip[] = CLIPS) => {
  for (const c of clips) {
    if (c.kind !== "take") continue;
    const need = c.fromMs + (c.len / FPS) * 1000 * c.rate;
    const have = footage[c.take]?.ms ?? 0;
    if (need > have + 20) throw new Error(`${c.scene}: ${c.take} needs ${Math.round(need)} ms, has ${have}`);
  }
};

const tourMeta: CalculateMetadataFunction<TourProps> = async () => {
  const props = await load();
  check(props.footage);
  return { props };
};
const redditMeta: CalculateMetadataFunction<RedditProps> = async () => {
  const props = await load();
  check(props.footage, REDDIT.clips);
  return { props };
};
/** 1.0.6's: the Brick beside the Pixel 2, and every clip of both handhelds inside its take */
const release106Meta: CalculateMetadataFunction<Release106Props> = async () => {
  const props = await load();
  const brick = await fetch(staticFile("device/brick-front.json")).then((r) => r.json());
  check(props.footage, [...R106.clips, ...PAIR.pixel2.clips, ...PAIR.brick.clips]);
  return { props: { ...props, brick } };
};
/** 1.1's: the same pair, and every clip of both handhelds inside its take */
const release110Meta: CalculateMetadataFunction<Release110Props> = async () => {
  const props = await load();
  const brick = await fetch(staticFile("device/brick-front.json")).then((r) => r.json());
  check(props.footage, [...R110.clips, ...PAIR110.pixel2.clips, ...PAIR110.brick.clips]);
  return { props: { ...props, brick } };
};
const reddit110Meta: CalculateMetadataFunction<Reddit110Props> = async () => {
  const props = await load();
  const brick = await fetch(staticFile("device/brick-front.json")).then((r) => r.json());
  check(props.footage, [...REDDIT110.clips, ...PAIR_R110.pixel2.clips, ...PAIR_R110.brick.clips]);
  return { props: { ...props, brick } };
};
/** The Brick introduction's: the Brick alone, every clip inside its take */
const brickIntroMeta: CalculateMetadataFunction<BrickIntroProps> = async () => {
  const props = await load();
  const brick = await fetch(staticFile("device/brick-front.json")).then((r) => r.json());
  check(props.footage, BRICK_INTRO.clips);
  return { props: { footage: props.footage, brick } };
};
/** The R36S launch video's: the R36S alone (drawn in pixel art), every clip inside its take */
const r36Meta: CalculateMetadataFunction<R36LaunchProps> = async () => {
  const props = await load();
  check(props.footage, R36.clips);
  return { props: { footage: props.footage } };
};
/** The TrimUI launch video's: the Brick and the Smart Pro (drawn in pixel art), every clip inside its take
 * (draft: no check, for style frames before the footage is all there) */
const tuMeta: CalculateMetadataFunction<TrimUILaunchProps> = async ({ props: given }) => {
  const props = await load();
  const clips = [...TU.clips, ...TU2.clips];
  if (!given.draft) check(props.footage, clips);
  return { props: { footage: props.footage, draft: given.draft } };
};
/** The 1.1.2 Reddit video's: the TrimUI room, the R36S large, every clip inside its take */
const r112Meta: CalculateMetadataFunction<Reddit112Props> = async ({ props: given }) => {
  const props = await load();
  if (!given.draft) check(props.footage, [...R112.clips, ...R112B.clips]);
  return { props: { footage: props.footage, draft: given.draft } };
};
/** The plain cut of the r/SBCGaming video: every clip inside its take */
const s112Meta: CalculateMetadataFunction<Simple112Props> = async ({ props: given }) => {
  const props = await load();
  if (!given.draft) check(props.footage, S112.clips);
  return { props: { footage: props.footage, draft: given.draft } };
};
/** The TrimUI 1.1.2 video's: the TrimUI room, the four on shelves and two close up, every clip inside its take */
const tu112Meta: CalculateMetadataFunction<TU112Props> = async ({ props: given }) => {
  const props = await load();
  if (!given.draft) check(props.footage, [...TU_112.clips, ...TU_112B.clips]);
  return { props: { footage: props.footage, draft: given.draft } };
};
/** The R36S 1.1.2 video's: the R36S room and the family layer, every clip inside its take */
const r36112Meta: CalculateMetadataFunction<R36112Props> = async () => {
  const props = await load();
  check(props.footage, R36_112.clips);
  return { props: { footage: props.footage } };
};
const posterMeta: CalculateMetadataFunction<PosterProps> = async ({ props }) => ({ props: { ...props, ...(await load()) } });

const empty = { footage: {}, device: { image: "", width: 2000, height: 2400, screen: { x: 0, y: 0, w: 1, h: 1 } } };

export const Root: React.FC = () => (
  <>
    <Composition id="ZyperOSTour" component={Tour} durationInFrames={TOTAL} fps={FPS} width={1920} height={1080}
      defaultProps={empty as TourProps} calculateMetadata={tourMeta} />
    {/* The site's poster, and the README's, which carries a play button */}
    <Still id="Poster" component={Poster} width={1920} height={1080}
      defaultProps={{ ...empty, play: false } as PosterProps} calculateMetadata={posterMeta} />
    <Still id="PosterPlay" component={Poster} width={1920} height={1080}
      defaultProps={{ ...empty, play: true } as PosterProps} calculateMetadata={posterMeta} />
    {/* 1.0.5's new features alone, 4:5 for a phone's feed (src/reddit) */}
    <Composition id="Reddit105" component={Reddit} durationInFrames={REDDIT.total} fps={FPS} width={REDDIT_W} height={REDDIT_H}
      defaultProps={empty as RedditProps} calculateMetadata={redditMeta} />
    {/* 1.0.6's new features and the TrimUI Brick, for the ZyperOS Discord (src/v106) */}
    <Composition id="Release106" component={Release106} durationInFrames={R106.total} fps={FPS} width={1920} height={1080}
      defaultProps={{ ...empty, brick: empty.device } as Release106Props} calculateMetadata={release106Meta} />
    {/* 1.1's new features on both handhelds, for the ZyperOS Discord (src/v110) */}
    <Composition id="Release110" component={Release110} durationInFrames={R110.total} fps={FPS} width={1920} height={1080}
      defaultProps={{ ...empty, brick: empty.device } as Release110Props} calculateMetadata={release110Meta} />
    {/* Everything new since 1.0.5, 4:5 for a phone's feed (src/reddit110) */}
    <Composition id="Reddit110" component={Reddit110} durationInFrames={REDDIT110.total} fps={FPS} width={REDDIT110_W}
      height={REDDIT110_H} defaultProps={{ ...empty, brick: empty.device } as Reddit110Props} calculateMetadata={reddit110Meta} />
    {/* ZyperOS on the TrimUI Brick, an introduction for r/trimui, 4:5 (src/brick-intro) */}
    <Composition id="BrickIntro" component={BrickIntro} durationInFrames={BRICK_INTRO.total} fps={FPS} width={BRICK_INTRO_W}
      height={BRICK_INTRO_H} defaultProps={{ footage: {}, brick: empty.device } as BrickIntroProps} calculateMetadata={brickIntroMeta} />
    {/* ZyperOS introduced to R36S owners, a pixel room at night, 4:5 for r/R36S (src/r36s) */}
    <Composition id="R36Launch" component={R36Launch} durationInFrames={R36.total} fps={FPS} width={R36_W}
      height={R36_H} defaultProps={{ footage: {} } as R36LaunchProps} calculateMetadata={r36Meta} />
    {/* ZyperOS on the TrimUI Brick and Smart Pro, the same pixel room, wider, 4:5 for r/trimui (src/trimui) */}
    <Composition id="TrimUILaunch" component={TrimUILaunch} durationInFrames={TU.total} fps={FPS} width={TU_W}
      height={TU_H} defaultProps={{ footage: {} } as TrimUILaunchProps} calculateMetadata={tuMeta} />
    {/* ZyperOS and 1.1.2, for r/SBCGaming: the TrimUI room and the handhelds on shelves, 4:5 (src/r112) */}
    <Composition id="Reddit112" component={Reddit112} durationInFrames={R112.total} fps={FPS} width={R112_W}
      height={R112_H} defaultProps={{ footage: {} } as Reddit112Props} calculateMetadata={r112Meta} />
    {/* Its YouTube thumbnail, 1280x720 */}
    <Still id="Thumb112" component={Thumb112} width={R112_TW} height={R112_TH} />
    {/* ZyperOS 1.1.2 for the R36S and its family, for r/R36S: the R36S room, 4:5 (src/r36-112) */}
    <Composition id="R36112" component={R36112} durationInFrames={R36_112.total} fps={FPS} width={R36112_W}
      height={R36112_H} defaultProps={{ footage: {} } as R36112Props} calculateMetadata={r36112Meta} />
    <Composition id="TU112" component={TU112} durationInFrames={TU_112.total} fps={FPS} width={TU112_W}
      height={TU112_H} defaultProps={{ footage: {} } as TU112Props} calculateMetadata={tu112Meta} />
    <Composition id="Simple112" component={Simple112} durationInFrames={S112.total} fps={FPS} width={S112_W}
      height={S112_H} defaultProps={{ footage: {} } as Simple112Props} calculateMetadata={s112Meta} />
    <Composition id="SiteArt" component={SiteArt} durationInFrames={1} fps={FPS} width={ART_W} height={ART_H} />
    <Composition id="SiteLineup" component={SiteLineup} durationInFrames={1} fps={FPS} width={LW} height={LH} />
  </>
);
