/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_MP4EXT_H
#define ZYPEROS_MP4EXT_H

/* The file names MP4 takes for sound, by extension: what FFmpeg on the
 * device was measured playing, plus the containers those codecs arrive in.
 * An .mp4 is the same container as an .m4a, often with nothing but sound in
 * it; a video in one plays its sound alone.
 *
 * One list for the launcher's scan (src/mp4lib.c) and the daemon's index
 * (src/mp4d/index.c), so the songs the index holds are the songs the shelf
 * shows. */
#define MP4_AUDIO_EXTS "mp3", "m4a", "m4b", "mp4", "aac", "flac", "ogg", "oga", "opus", "wav"

#endif
