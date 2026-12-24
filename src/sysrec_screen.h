/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SYSREC_SCREEN_H
#define ZYPEROS_SYSREC_SCREEN_H

/* A recording of the whole system, on the launcher's screens (DESIGN.md
 * 11.61): the screenshot's hold starts one and ends the one that runs
 * (src/menukeys_screen.c judges the hold), and what came of it is said on
 * the screen that is up. The recording itself is src/sysrec.h's, and goes on
 * without the launcher. */
#include <stdbool.h>

/* Whether this handheld has it: the card has both programs. Without them the
 * screenshot's hold is its press. */
bool sysrec_can(void);
/* The hold: one starts, or the one that runs ends */
void sysrec_held(void);
/* One runs, or is about to */
bool sysrec_runs(void);
/* How long it has run at the last look, ms: 0 before its first picture */
long sysrec_ms(void);
/* The handheld turns off: it ends now, and is on the card before the card
 * goes (plastron's shutdown waits for what runs from it) */
void sysrec_off(void);
/* Once a poll of the buttons, whatever screen is up: looks a few times a
 * second at the one there is, and says its end */
void sysrec_poll(void);

/* Once a pass of the home: a recording that a dead battery or a crash cut short,
 * a game's too, which Album has made whole (alb_kept), is said to be there */
void sysrec_kept(void);

/* The same two behind a game in Diatom, which has the panel and judges the
 * hold: said over the game. `base` is where the game's screenshots go, with
 * its name ("/mnt/SDCARD/Screenshots/PSP/Wipeout Pure"), and the video with
 * them; NULL for the launcher's own folder. */
void sysrec_held_over(const char *base);
void sysrec_poll_over(void);

#endif
