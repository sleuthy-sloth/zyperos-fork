/**
 * The R36S 1.1.2 video, for r/R36S: what ZyperOS 1.1.2 brings to the R36S and
 * its family (the last video for them was 1.1.1's launch, src/r36s). The R36S
 * launch video's pixel room (./world.ts, the R36S on the desk, the launcher's
 * own frames on its screen: r112-shots.py's r36-* takes and takes.py's), and a
 * full-frame layer over it (./layer.ts): the R36S family on shelves in pixel
 * art (the poster), then the clone boards the R36S card has rows for. The
 * devices first, as the R36 community asked; then 1.1.2's features for them.
 * 4:5, a shorter cut of "Interstellar Fleet 1" (./music.ts, 36.5 bars).
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_R36 } from "./music";

/** Where the camera looks: the whole room; the desk (the R36S and the laptop);
 * the R36S's screen large; the whole R36S large, for its keys and sticks */
export type CamName = "room" | "desk" | "screen" | "device";
export type Layer = "lineup" | "clones";

export type SceneR36 = Scene & {
  cams: [number, CamName][];
  laptop?: string | [number, string][];
  icon?: "shelf" | "slots" | "trophy" | "crate" | "folders" | "card" | "shield" | "boost" | "battery" | "lock" | "sd";
  /** a full-frame layer over the room */
  layer?: Layer;
  /** the Pixel 2's screen, while it is on the desk: a picture */
  p2pic?: string;
};

export const laptopAt = (sc: SceneR36, beat: number): string | undefined => {
  if (typeof sc.laptop !== "object") return sc.laptop;
  let pic = "";
  for (const [b, p] of sc.laptop) if (beat >= b) pic = p;
  return pic || undefined;
};

const fit = (take: string, from: number, to: number): Step => ({ take: `r36-${take}`, from, to, fit: true });
const two = (take: string, from: number): Step => ({ take: `r36-${take}`, from, to: from + 923, rate: 1 });
const HOME = fit("home", 2700, 6390);

/* On the short cut's sections (bars from 0): intro 0-3 (the family and the
 * clone boards), theme 4-7 (the second card, Sync), lower 8-11 (Sync with the
 * Pixel 2, USB Wi-Fi adapters), the full band 12-23 (ports, the light, the
 * battery, the MENU button, Report a Bug, Same Buttons), a break 24-27 (the
 * lock with music on, updating from 1.1.1), the finale 28-31, the end from 32 */
export const SCENES_R36: SceneR36[] = [
  // Frame 0 is the poster: "ZyperOS 1.1.2" over the R36S family on shelves; they hop one by one, each name lit
  { id: "open", bars: 2, pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME] },
  // The clone boards the R36S card has rows for
  { id: "clones", bars: 2, pose: "main", layer: "clones", cams: [[0, "room"]], screen: [HOME],
    label: "And the clone boards", sub: "Pick your board in ZyperOS Installer" },
  { id: "card2", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "sd", screen: [fit("card2", 0, 6700)],
    label: "A second card for games", sub: "TF2's games join your shelves, as they are" },
  // Sync: the Pixel 2 slides onto the desk, the adapter in its cradle, the same six digits on both
  { id: "sync", bars: 4, pose: "main", cams: [[0, "desk"]], screen: [fit("sync", 0, 7400)], p2pic: "img/r36-112/p2-sync.png",
    label: "Sync all of your saves", sub: "With your other handhelds. No cloud needed." },
  { id: "wifi", bars: 2, pose: "main", cams: [[0, "desk"]], laptop: "img/portal.png", screen: [fit("hare", 0, 6200)],
    label: "Nearly any USB Wi-Fi adapter", sub: "Even the ones that start as a CD drive" },
  { id: "ports", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "crate", screen: [fit("ports", 0, 5900)],
    label: "Many more ports start", sub: "32-bit, desktop OpenGL and .NET ones" },
  { id: "led", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("led", 0, 4000)],
    label: "Pick your light's color", sub: "Green as it ships, or red at rest" },
  { id: "battery", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("battery", 0, 5700)],
    label: "The charge in the battery", sub: "Percentage, Time Left, and a true 100%" },
  { id: "menubutton", bars: 2, pose: "main", cams: [[0, "device"]], screen: [fit("menubutton", 0, 5300)],
    label: "Pick your MENU button", sub: "FN, R3, L3 or hold SELECT" },
  { id: "report", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("report", 0, 5000)],
    label: "Report a bug from the handheld", sub: "Scan the code. Your logs go with it." },
  { id: "same", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("same", 0, 6100)],
    label: "Same Buttons", sub: "Two players, one handheld, in turns" },
  { id: "lock", bars: 2, pose: "main", cams: [[0, "screen"]], screen: [fit("lock", 0, 4800)],
    label: "POWER locks, the music plays on", sub: "Hold POWER to turn it off" },
  { id: "update", bars: 2, pose: "main", cams: [[0, "screen"]], icon: "lock", screen: [fit("up112", 0, 5900)],
    label: "Update from 1.1.1", sub: "Over Wi-Fi, or over Flash Drive with none" },
  // The finale: the room again, the screen running through the features
  { id: "free", bars: 4, pose: "main", cams: [[0, "room"]],
    screen: [two("card2", 3200), two("sync", 3000), two("hare", 3500), two("ports", 3000), two("battery", 4700),
      two("menubutton", 3600), two("report", 300), fit("up112", 3700, 4800)],
    label: "Free and open source", sub: "Tested with our Discord community" },
  { id: "end", bars: 4.5, pose: "main", cams: [[0, "room"]], screen: [fit("home", 2700, 9450)],
    label: "zyperos.com", sub: "Join us on Discord" },
];

export const R36 = layout(SCENES_R36, BEAT_R36);
