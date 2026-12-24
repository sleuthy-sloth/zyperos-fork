/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_RECORD_H
#define ZYPEROS_RECORD_H

/* A screen recording, the launcher's half (DESIGN.md 11.61): Diatom judges
 * the hold and hands the game to zyrec (diatom/src/rec.h). The launcher says
 * whether this handheld records this system (src/recsys.h) and where the
 * encoder is, makes the pill's words, and says what came of it over the
 * game. */
#include "app.h"

#include <SDL.h>
#include <stdbool.h>
#include <stddef.h>

/* RUN's part of it for a game of `s`, onto `keys` (n bytes, its keys joined
 * by tabs): rec=<the encoder>, rec=off where this handheld does not record
 * that system, or nothing where it records none; and recwhole= where the whole
 * screen can be recorded (src/sysrec_screen.h), which a hold in a game that
 * rec= does not make begins. `shots` is where the game's pictures go and its
 * name, or "" */
void record_run_keys(const system_cfg *s, const char *shots, char *keys, size_t n);
/* Behind the game, as often as the launcher looks: the whole screen's
 * recording, its end said over the game, and Diatom told whether one runs */
void record_tick(void);

/* The words of the pill's first moments, "Hold MENU + L1 to stop", the keys
 * as this handheld's glyphs, as an ARGB8888 surface on the pill's color in
 * the theme that is on, a pixel a unit; the caller's to free. Drawn off the
 * panel, so while a game has it too. */
SDL_Surface *record_words(SDL_Renderer *r);
/* Its second words, for a recording made smaller for a game that has the GPU
 * full (sysrec_fewer), the same way */
SDL_Surface *record_words_half(SDL_Renderer *r);
/* Those to Diatom, whose pill opens again with them */
void record_half_over(void);

/* Both into portkeys's files (PORT_REC_WORDS, PORT_REC_HALF), for a recording that runs
 * over a port or begins there; nothing where the screen is not recorded */
void record_words_port(SDL_Renderer *r);

/* The pill as Diatom draws it, `ms` into a recording, at the top right of
 * the frame being drawn: for a shot. `bar`: as the launcher has it, in its
 * top bar (src/recsign.h). `half`: with its second words */
void record_pill_shot(SDL_Renderer *r, unsigned ms, bool bar, bool half);

/* What Diatom said over the game (main.c's on_hotkey): "rec" as one starts,
 * its words sent; "recwhole", a hold that is the whole screen's; "norec", a hold in a system that is not recorded, whose
 * screenshot comes next; "rec-saved" with the file, "rec-failed" with where
 * it would have been, and both with "-full" after them where the card had no
 * room, the first with "-big" where its file came to the largest there is. True when it was one of them. */
bool record_said(app *a, const char *key, const char *path);
/* Whether the screenshot just said was such a hold's: asked once */
bool record_refused(void);

#endif
