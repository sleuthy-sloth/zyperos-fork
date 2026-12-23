/**
 * The TrimUI 1.1.2 video, for r/trimui: what ZyperOS 1.1.2 brings to the
 * TrimUI handhelds (the last video for them was 1.1.1's launch, src/trimui).
 * The r/SBCGaming video's room (the Brick and the Smart Pro on the desk, each
 * screen playing the launcher's own frames) and its full-frame layers
 * (./layer.ts): the four TrimUI handhelds ZyperOS runs on, in pixel art (the
 * poster), then the Brick Pro and the Smart Pro S close up, each screen showing
 * its own pages. The handhelds first, then 1.1.2's features for them. 4:5, the
 * R36S 1.1.2 video's short cut of "Interstellar Fleet 1" (./music.ts, 36.5 bars).
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_TU as BEAT_R112 } from "./music";

export type CamName = "room" | "desk" | "lap" | "lapscreen" | "bscreen" | "spscreen" | "bdev" | "spdev";
export type Dev = "brick" | "sp" | "both";
export type Layer = "lineup" | "brickpro" | "smartpros";

export type SceneR = Scene & {
  dev: Dev;
  other?: Step[];
  cams: [number, CamName][];
  laptop?: string | [number, string][];
  icon?: "shelf" | "slots" | "trophy" | "crate" | "folders" | "card" | "lock" | "sd" | "boost" | "battery" | "chip";
  /** a full-frame layer over the room */
  layer?: Layer;
};

export const laptopAt = (sc: SceneR, beat: number): string | undefined => {
  if (typeof sc.laptop !== "object") return sc.laptop;
  let pic = "";
  for (const [b, p] of sc.laptop) if (beat >= b) pic = p;
  return pic || undefined;
};

const fb = (take: string, from: number, to: number): Step => ({ take: `brick-${take}`, from, to, fit: true });
const fs = (take: string, from: number, to: number): Step => ({ take: `sp-${take}`, from, to, fit: true });
const tb = (take: string, from: number): Step => ({ take: `brick-${take}`, from, to: from + 923, rate: 1 });
const ts = (take: string, from: number): Step => ({ take: `sp-${take}`, from, to: from + 923, rate: 1 });
const HOME_B = fb("poster", 2700, 6390), HOME_S = fs("home", 2700, 6390);

/** A take of the TrimUI 1.1.2 video's own (footage/r112-shots.py's tu-*), played over the rest of its scene */
const tu = (take: string, from: number, to: number): Step => ({ take: `tu-${take}`, from, to, fit: true });
const tt = (take: string, from: number): Step => ({ take: `tu-${take}`, from, to: from + 923, rate: 1 });

/* On the short cut's sections (bars from 0): intro 0-3 (the four handhelds,
 * the Brick Pro), theme 4-7 (the Smart Pro S, Sync), lower 8-11 (Sync, LED
 * Lights), the full band 12-23 (the FN Switch, the GPU driver, ports, the
 * battery, Same Buttons, Report a Bug), a break 24-27 (the lock with music on,
 * updating from 1.1.1), the finale 28-31, the end from 32 */
export const SCENES_R: SceneR[] = [
  // Frame 0 is the poster: "ZyperOS 1.1.2" over the four TrimUI handhelds on shelves; they hop one by one, each name lit
  { id: "open", bars: 2, dev: "both", pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S] },
  // Close up, each on its own screen: its drawing in the tutorial, then its LED Lights zones
  { id: "bp", bars: 2, dev: "both", pose: "main", layer: "brickpro", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "Now on the TrimUI Brick Pro", sub: "Two sticks, HOME and its own lights" },
  { id: "sps", bars: 2, dev: "both", pose: "main", layer: "smartpros", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "And the new Smart Pro S", sub: "A new chip, its fan and its lights" },
  // Sync: the Smart Pro finds the Brick, both show the same six digits, paired, up to date
  { id: "sync", bars: 4, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [tu("brick-sync", 0, 7400)],
    other: [tu("sp-sync", 0, 7400)], label: "Sync all of your saves", sub: "Device to device, on the Wi-Fi built in" },
  { id: "led", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [tu("sp-led", 0, 5000)],
    label: "LED Lights, your way", sub: "A color, an effect and a brightness" },
  { id: "fn", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [tu("brick-fn", 0, 5800)],
    label: "Pick the FN Switch's job", sub: "Mute, Fast Forward, Night Mode and more" },
  { id: "gpu", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "chip", screen: [fs("gpu", 2400, 8900)],
    label: "TrimUI's newer GPU driver", sub: "PSP and 3D ports that crashed now run" },
  { id: "ports", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "crate", screen: [fb("ports", 0, 5900)],
    label: "More ports start", sub: "Stardew Valley fits the Brick's screen" },
  { id: "battery", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [tu("brick-battery", 0, 5700)],
    label: "The charge in the battery", sub: "Its percentage and the time left" },
  { id: "same", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [tu("brick-same", 0, 6100)],
    label: "Same Buttons", sub: "Two players, one handheld, in turns" },
  { id: "report", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [tu("sp-report", 0, 5000)],
    label: "Report a bug from the handheld", sub: "Scan the code. Your logs go with it." },
  { id: "lock", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [tu("brick-lock", 0, 4800)],
    label: "POWER locks, the music plays on", sub: "Hold POWER to turn it off" },
  { id: "update", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "lock", screen: [fb("up112", 0, 5900)],
    label: "Update from 1.1.1", sub: "MENU > System Update, over Wi-Fi" },
  // The finale: the room again, both screens running through the features
  { id: "free", bars: 4, dev: "both", pose: "main", cams: [[0, "room"]],
    screen: [tt("brick-sync", 3000), tt("brick-fn", 2000), tb("ports", 3000), tt("brick-battery", 4700),
      tt("brick-same", 3200), tt("brick-lock", 300), tb("up112", 3700), fb("poster", 3000, 4300)],
    other: [ts("home", 3000), tt("sp-sync", 5200), tt("sp-led", 1000), tt("sp-led", 2500), ts("gpu", 4000),
      tt("sp-report", 300), tt("sp-report", 2800), fs("home", 4000, 5300)],
    label: "Free and open source", sub: "Tested with our Discord community" },
  { id: "end", bars: 4.5, dev: "both", pose: "main", cams: [[0, "room"]], screen: [fb("poster", 2700, 9450)], other: [fs("home", 2700, 9450)],
    label: "zyperos.com", sub: "Join us on Discord" },
];

export const R112 = layout(SCENES_R, BEAT_R112);
export const R112B = layout(SCENES_R.map((s) => ({ ...s, screen: s.other ?? [] })), BEAT_R112);
/** Which screen a clip of either layout plays on */
export const clipDev = (scene: string, other: boolean): "brick" | "sp" => {
  const d = SCENES_R.find((s) => s.id === scene)!.dev;
  return other ? (d === "sp" ? "brick" : "sp") : d === "sp" ? "sp" : "brick";
};
