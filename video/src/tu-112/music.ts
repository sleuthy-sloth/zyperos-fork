/**
 * The TrimUI 1.1.2 video's music: "Interstellar Fleet 1" by Zane Little Music
 * (CC0 on OpenGameArt, credited as CC BY 4.0 asks), the TrimUI launch video's
 * track, in the R36S 1.1.2 video's short cut (../kit/songs.ts): 36.5 bars,
 * about 67 s. Intro 0-3, theme 4-7, lower 8-11, the full band 12-23, a break
 * 24-27, the finale 28-31, the end from 32, the last hit on beat 4 of bar 36.
 */
import { BEAT, SONGS } from "../kit/songs";

export const TRACK_TU = SONGS.interstellarFleet1Short;

/** 13.85 frames at 130 BPM */
export const BEAT_TU = BEAT(TRACK_TU);
