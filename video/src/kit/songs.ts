/**
 * Every song a ZyperOS video has used, measured, in one place, so the next
 * video picks one and lays its scenes on its bars. Each is CC0 or CC BY (the
 * stricter one is credited where an artist gives both), fetched once by
 * scripts/prepare-assets.sh into a cache outside the repository, checked by
 * its SHA-256, and written into public/music/ from its first downbeat, so a
 * video's frame 0 is bar 0. A scene lasts whole bars: BEAT(song) is a beat in
 * frames at 30 fps.
 *
 * Sections are bars from 0 (the song's own, or the cut's). A cut is a longer
 * or shorter version made where a later bar repeats an earlier one
 * (~/.claude/skills/zyperos-release-video/scripts/bar_repeats.py finds them),
 * joined with a 12 ms crossfade on the bar line, so the music never jumps.
 * `gain` is the song's level under the interface sounds, from its measured
 * loudness against the tour's Leap at 0.9.
 */
export type Song = {
  /** in public/music/ */
  file: string;
  title: string;
  artist: string;
  license: "CC0" | "CC BY 4.0";
  page?: string;
  bpm: number;
  /** where bar 0 is in `file`, in seconds */
  startS: number;
  gain: number;
  /** its length in bars, from bar 0 to its last ring */
  bars: number;
  /** its sections: [first bar, name] */
  sections: [number, string][];
  /** how prepare-assets.sh makes `file`, and which videos used it */
  notes: string;
};

export const SONGS: Record<string, Song> = {
  leap: {
    file: "Leap.mp3", title: "Leap", artist: "nene", license: "CC0", bpm: 156, startS: 0.0154, gain: 0.9, bars: 104,
    sections: [[0, "full band"], [16, "break"], [20, "band"], [24, "calm"], [28, "band"], [52, "theme"], [68, "phrase end"]],
    notes: "ZyperOS's own menu music (res/bgm), a 104-bar loop of exactly 160 s. The 1.0.5 tour (src/Tour.tsx).",
  },
  level1: {
    file: "level1-loop.wav", title: "Level 1", artist: "Juhani Junkala", license: "CC0",
    page: "https://opengameart.org/content/5-chiptunes-action", bpm: 181, startS: 0, gain: 0.34, bars: 80,
    sections: [[0, "loop"], [56, "loop again"]],
    notes: "level1.mp3 (sha256 559ad4eb...), from its first downbeat (0.0259 s), its 56-bar loop once and then from the top again. The 1.0.6 Discord video (src/v106).",
  },
  itTakesAHero: {
    file: "it-takes-a-hero.wav", title: "It Takes A Hero", artist: "Zane Little Music", license: "CC BY 4.0",
    page: "https://opengameart.org/content/it-takes-a-hero", bpm: 140, startS: 0, gain: 0.64, bars: 90,
    sections: [[0, "whole"]],
    notes: "it_takes_a_hero.mp3 (sha256 d733e5a4...), from 0.0241 s. The 1.1 Discord video and the Brick introduction (src/v110, src/brick-intro) play its first 70 bars, exactly 2:00.",
  },
  spaceCadet: {
    file: "space-cadet-training-montage.wav", title: "Space Cadet Training Montage", artist: "Zane Little Music", license: "CC BY 4.0",
    page: "https://opengameart.org/content/space-cadet-training-montage", bpm: 130, startS: 0, gain: 0.62, bars: 39.5,
    sections: [[0, "whole"]],
    notes: "space_cadet_training_montage.mp3 (sha256 894d706b...), from 0.0263 s. The 1.1 Reddit cut (src/reddit110).",
  },
  interstellarFleet1: {
    file: "interstellar-fleet-1.wav", title: "Interstellar Fleet 1", artist: "Zane Little Music", license: "CC BY 4.0",
    page: "https://opengameart.org/content/interstellar-fleet-1", bpm: 130, startS: 0, gain: 0.53, bars: 56.5,
    sections: [[0, "intro"], [4, "theme"], [8, "lower"], [12, "full band"], [24, "break"], [28, "theme"], [36, "full band"],
      [48, "finale"], [52, "end"]],
    notes: "interstellar_fleet_1.mp3 (sha256 42cb344c...), from 0.0268 s, to its own ending (the last hit on beat 4 of bar 56). Bars 28-47 repeat 4-23, bar 48 repeats bar 28 and bar 49 repeats bar 29: the cuts below.",
  },
  interstellarFleet1Long: {
    file: "interstellar-fleet-1-long.wav", title: "Interstellar Fleet 1", artist: "Zane Little Music", license: "CC BY 4.0",
    page: "https://opengameart.org/content/interstellar-fleet-1", bpm: 130, startS: 0, gain: 0.53, bars: 76.5,
    sections: [[0, "intro"], [4, "theme"], [8, "lower"], [12, "full band"], [24, "break"], [28, "theme"], [36, "full band"],
      [48, "theme and lower again"], [56, "full band again"], [68, "finale"], [72, "end"]],
    notes: "The long cut, about 2:21: bars 0 to 49, then bar 30 to the ending. The R36S and TrimUI launch videos and the r/SBCGaming video (src/r36s, src/trimui, src/r112).",
  },
  interstellarFleet1Short: {
    file: "interstellar-fleet-1-short.wav", title: "Interstellar Fleet 1", artist: "Zane Little Music", license: "CC BY 4.0",
    page: "https://opengameart.org/content/interstellar-fleet-1", bpm: 130, startS: 0, gain: 0.53, bars: 36.5,
    sections: [[0, "intro"], [4, "theme"], [8, "lower"], [12, "full band"], [24, "break"], [28, "finale"], [32, "end"]],
    notes: "The short cut, about 67 s: bars 0 to 27, then bar 48 to the ending. The R36S 1.1.2 video (src/r36-112).",
  },
};

/** A beat of `song` in frames at 30 fps */
export const BEAT = (song: Song) => (60 * 30) / song.bpm;
