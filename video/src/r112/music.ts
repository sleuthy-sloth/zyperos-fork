/**
 * The 1.1.2 Reddit video's music (the TrimUI and R36S launch videos' track and cut): "Interstellar Fleet 1" by Zane Little Music,
 * CC0 on OpenGameArt (https://opengameart.org/content/interstellar-fleet-1),
 * credited as CC BY 4.0 asks, since his Bandcamp says CC BY 4.0 (the stricter
 * of the two, as the 1.1 videos did with his Space Cadet). Exactly 130 BPM (measure_track.py: 182 strong onsets on
 * the half beats, 3.8 ms), the first downbeat 0.0268 s into the file, where
 * scripts/prepare-assets.sh's copy starts. 56 bars and a real ending: the last
 * hit is beat 4 of bar 56. Sections (bars from 0): intro 0-3, theme 4-7,
 * lower 8-11, the full band 12-23, a break 24-27, the theme again 28-35, the
 * full band 36-47, the finale 48-55. The video plays the long cut
 * (scripts/prepare-assets.sh): bars 0 to 49, then 30 to the ending, as bar 49
 * repeats bar 29 (bars 28-47 repeat 4-23, and 48-51 repeat 28-31). So bars
 * 48-55 of the cut are the theme and the lower part again, 56-67 the full
 * band, 68-75 the finale, and the last hit is beat 4 of bar 76.
 */
import { BEAT, SONGS } from "../kit/songs";

export const TRACK_R112 = SONGS.interstellarFleet1Long;

/** 13.85 frames at 130 BPM */
export const BEAT_R112 = BEAT(TRACK_R112);
