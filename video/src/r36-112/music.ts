/**
 * The R36S 1.1.2 video's music: "Interstellar Fleet 1" by Zane Little Music
 * (CC0 on OpenGameArt, https://opengameart.org/content/interstellar-fleet-1,
 * credited as CC BY 4.0 asks), the R36S launch video's track, in a shorter
 * cut: bars 0 to 27, then bar 48 to the song's own ending, as bars 28-47
 * repeat bars 4-23 and bar 48 repeats bar 28 (scripts/prepare-assets.sh,
 * a 12 ms crossfade on the bar line). 36.5 bars, about 67 s: intro 0-3,
 * theme 4-7, lower 8-11, the full band 12-23, a break 24-27, the finale
 * 28-31, the end from 32, the last hit on beat 4 of bar 36.
 */
import { BEAT, SONGS } from "../kit/songs";

export const TRACK_R36 = SONGS.interstellarFleet1Short;

/** 13.85 frames at 130 BPM */
export const BEAT_R36 = BEAT(TRACK_R36);
