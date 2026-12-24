/**
 * The ZyperOS video for r/SBCGaming, made at 1.1.2: most people there do not
 * know ZyperOS yet, so it presents it, feature by feature, biggest first, in
 * the launch videos' approved order. The TrimUI launch video's pixel room (the
 * Brick and the Smart Pro on the desk, each screen playing the launcher's own
 * frames), and a full-frame layer over it (./layer.ts, "lineup") with the
 * handhelds it runs on in pixel art (./hand.ts), as the poster and again
 * where the theme comes back. 4:5, the launch videos' long cut of
 * "Interstellar Fleet 1" (./music.ts).
 */
import { layout, Scene, Step } from "../timeline";
import { BEAT_R112 } from "./music";

export type CamName = "room" | "desk" | "lap" | "lapscreen" | "bscreen" | "spscreen" | "bdev" | "spdev";
export type Dev = "brick" | "sp" | "both";
export type Layer = "lineup" | "kin";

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

/* On the long cut's sections (bars from 0): intro 0-3, theme 4-7, lower 8-11,
 * the full band 12-23, a break 24-27, the theme 28-35, the full band 36-47,
 * the theme and the lower part again 48-55, the full band 56-67, the finale
 * 68-71, the end 72-76.5. The devices take the first 2.5 bars (under 5 s), and
 * the systems scene its half bar more, so every cut after it is on a bar line;
 * Sync takes the bar the devices gave. The launch videos' approved order of ZyperOS's
 * biggest features, with Sync after Player 2 and the handhelds it runs on
 * dropping onto their shelves where the theme comes back. */
export const SCENES_R: SceneR[] = [
  // Frame 0 is the poster: ZyperOS over the nine handhelds on their shelves; they hop one by one, each name lit
  { id: "open", bars: 1, dev: "both", pose: "main", layer: "lineup", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S] },
  // The R36S family drops onto a shelf, then the clone boards it has rows for
  { id: "kin", bars: 1.5, dev: "both", pose: "main", layer: "kin", cams: [[0, "room"]], screen: [HOME_B], other: [HOME_S],
    label: "More of the R36S family", sub: "R36S Plus, R36H, R46H, R36XX, plus clones" },
  { id: "systems", bars: 2.5, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("systems", 3200, 9100)],
    label: "45 systems, in pixel art", sub: "Each one its own custom console" },
  { id: "gpu", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "chip", screen: [fs("gpu", 2400, 8900)],
    label: "N64, Dreamcast, PSP, Saturn", sub: "On the handhelds built to run them" },
  { id: "shelf", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "shelf",
    screen: [{ take: "brick-shelf", from: 2600, to: 6000, rate: 2 }, fb("snap", 1800, 5400)],
    label: "Real box art on every shelf", sub: "And video snaps as you browse" },
  // The laptop opens; files fly to the Brick over Wi-Fi
  { id: "wifi", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], laptop: "img/portal.png", screen: [fb("wifi", 0, 6200)],
    label: "Ditch the card reader", sub: "Add games from a browser, on Wi-Fi" },
  // The cable goes in; a drive on the laptop; the camera steps back and Zyper wakes
  { id: "drive", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"], [5.5, "room"]], laptop: "img/portal.png",
    screen: [fb("drive", 0, 5450)], label: "Or plug in as a flash drive", sub: "Eject, and you are right back in" },
  { id: "player2", bars: 4, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("p2", 300, 7600)],
    label: "Multiplayer on a phone", sub: "NES on Wi-Fi. No app, no account." },
  // Sync: the Smart Pro finds the Brick, both show the same six digits, paired, up to date
  { id: "sync", bars: 5, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("sync", 0, 7400)],
    other: [fs("sync", 0, 7400)], label: "Sync all of your saves", sub: "Device to device. No cloud needed." },
  { id: "link", bars: 2, dev: "both", pose: "main", cams: [[0, "desk"]], screen: [fb("link", 1160, 6900)],
    other: [{ image: "img/pokemon-red.png" }],
    label: "Link two handhelds", sub: "Trade and battle in Game Boy games" },
  { id: "resume", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("resume", 0, 6000)],
    label: "Power off mid-game. Power on, jump right back in." },
  { id: "ingame", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "slots", screen: [fb("ingame", 970, 5800)],
    label: "Six save slots & Undo Load", sub: "Plus fast-forward and turbo, too" },
  { id: "cheevos", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], icon: "trophy", screen: [fs("cheevos", 0, 6150)],
    label: "RetroAchievements", sub: "Full support, even when offline" },
  // ZyperOS starts from its own card: the boot, then the home
  { id: "owncard", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], icon: "sd",
    screen: [{ video: "boot/zyperos-fly.mp4", from: 0, to: 3000 }, fb("poster", 2700, 3600)],
    label: "Runs from its own card", sub: "Your stock system stays untouched" },
  // ZyperOS Installer's own pages (its browser demo at twice the scale), the laptop's screen large
  { id: "installer", bars: 2, dev: "brick", pose: "main", cams: [[0, "lapscreen"]],
    laptop: [[0, "img/installer-action.png"], [4, "img/installer-board.png"]], screen: [HOME_B],
    label: "Install in minutes", sub: "Desktop or mobile ZyperOS Installer" },
  // A roms folder flies from the laptop into the Brick; its games on their shelves
  { id: "import", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], screen: [fb("import", 7000, 12810)],
    label: "Switching firmwares?", sub: "Copy your ROMs folder just as is" },
  { id: "tour", bars: 2, dev: "brick", pose: "main", cams: [[0, "bdev"]], screen: [fb("tour", 2217, 8683)],
    label: "Zyper maps every button", sub: "Your exact handheld, shown on screen" },
  { id: "ports", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "crate", screen: [fb("ports", 0, 5900)],
    label: "One-click PortMaster", sub: "Then they play just like any game" },
  { id: "looks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("looks", 5000, 10080)],
    label: "Borders & screen colors", sub: "Preview each one before you pick it" },
  { id: "look", bars: 2, dev: "brick", pose: "main", cams: [[0, "lap"]], screen: [fb("look", 300, 7700)],
    label: "Light, dark, ten accents", sub: "Available now in ten languages" },
  { id: "buttons", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], screen: [fs("buttons", 0, 7300)],
    label: "Remap any button", sub: "Hotkeys too, shown right on screen" },
  { id: "pico8", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("p8", 2700, 9600)],
    label: "Native PICO-8 support", sub: "Run Splore and all your own carts" },
  { id: "homes", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("homegrid", 2500, 9400)],
    label: "Spotlight, Gallery, Grid", sub: "Pick the home screen you want" },
  { id: "collections", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "folders", screen: [fb("collections", 2600, 9000)],
    label: "Custom game collections", sub: "Any game, any system, in one list" },
  { id: "recents", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("recents", 0, 5350)],
    label: "Recents with screenshots", sub: "See where you stopped in each game" },
  { id: "saver", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("saver", 300, 4033)],
    label: "Video snap screensaver", sub: "Plays previews after a minute idle" },
  { id: "shots", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("shots", 2500, 9400)],
    label: "Your screenshots, on the home", sub: "Newest first, on the whole screen" },
  { id: "media", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]], icon: "boost", screen: [fs("media", 1500, 8800)],
    label: "Music & video, in style", sub: "Cassette, vinyl, and volume boost" },
  // The left stick spun round, then Try It: Zyper walks, runs, jumps
  { id: "sticks", bars: 2, dev: "sp", pose: "main", cams: [[0, "spdev"]],
    screen: [{ take: "sp-sticks", from: 700, to: 2900, rate: 1.5 }, fs("sticks", 5100, 9300)],
    label: "Calibrate both sticks", sub: "Then try them out with Zyper" },
  { id: "cheats", bars: 2, dev: "sp", pose: "main", cams: [[0, "spscreen"]], screen: [fs("cheats", 0, 3900)],
    label: "Cheats, game by game", sub: "Libretro's list, or load your own" },
  { id: "downloads", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], screen: [fb("downloads", 0, 5150)],
    label: "All downloads in one spot", sub: "Covers, videos, names, and cheats" },
  { id: "update", bars: 2, dev: "brick", pose: "main", cams: [[0, "bscreen"]], icon: "lock", screen: [fb("up112", 0, 5900)],
    label: "System Update, on Wi-Fi", sub: "Signed updates, with easy rollback" },
  // The finale: the room again, both screens running through the features
  { id: "free", bars: 4, dev: "both", pose: "main", cams: [[0, "room"]],
    screen: [tb("poster", 3000), tb("shelf", 9000), tb("snap", 2500), tb("wifi", 3500), tb("link", 4800),
      tb("sync", 4000), tb("ports", 3000), fb("collections", 5540, 6800)],
    other: [ts("home", 3000), ts("gpu", 4000), ts("p2", 6000), ts("media", 1450), ts("homegrid", 6000),
      ts("looks", 7500), ts("saver", 1500), fs("sticks", 6000, 7300)],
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
