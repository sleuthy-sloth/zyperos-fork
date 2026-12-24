/**
 * A plain cut of the r/SBCGaming video (src/r112): the same scenes, takes,
 * captions and music, with no room, no pixel art and no camera moves. Each
 * scene is the launcher's own recording, full width, with its caption
 * below. The poster (frame 0) is the home, the name above it.
 */
import { layout, Step } from "../timeline";
import { BEAT_R112 } from "../r112/music";
import { SCENES_R } from "../r112/timeline";
import type { SceneR } from "../r112/timeline";

const HOME: Step = { take: "brick-poster", from: 2700, to: 6390, fit: true };

/** The scenes that drew the room or its layers get a recording of their own */
const swap: Record<string, Partial<SceneR>> = {
  open: { screen: [HOME], label: "Meet ZyperOS", sub: "Free firmware for retro handhelds" },
  kin: { screen: [{ take: "r36-home", from: 2700, to: 6390, fit: true }] },
  installer: { screen: [{ image: "img/installer-action.png", beats: 4 }, { image: "img/installer-board.png" }] },
};

export const SCENES_S: SceneR[] = SCENES_R.map((s) => ({ ...s, ...(swap[s.id] ?? {}) }));
export const S112 = layout(SCENES_S, BEAT_R112);
