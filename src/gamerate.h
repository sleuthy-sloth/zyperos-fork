/* SPDX-License-Identifier: GPL-3.0-only */
/* Where a PSP game on Frame Rate's Auto starts: up to 60 pictures a second,
 * or an even 30 (RUN framerate=30). Diatom moves a game between the two as
 * it plays (diatom/src/autorate.h) and says so with a RATE line; the game
 * starts where it was the last time, so one that needs the 30 has it from
 * its first picture.
 *
 *     rate.<TAG>.<file>   the library: "30" or "60", what Diatom last said
 *
 * A game never played starts at 30 where the handheld names it
 * (device/profile.h, rate30), else at up to 60. Rename and Delete Game move
 * and remove the key with the game's file (src/gamern.c, src/gamedel.c). */
#ifndef ZYPEROS_GAMERATE_H
#define ZYPEROS_GAMERATE_H

/* 30 or 60. `rate30`: words of games' names, "god of war|...", or NULL */
int gamerate_start(const char *tag, const char *file, const char *rate30);

/* Diatom said RATE: kept for the game */
void gamerate_note(const char *tag, const char *file, int fps);

#endif
