/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_DEVICE_H
#define ZYPEROS_DEVICE_H

#include "platform.h"

/* The seam inside the platform layer, between the parts every device shares
 * (platform.c, resident.c) and the one device being built (src/device/<name>.c,
 * chosen by DEVICE= at build time). Nothing outside the platform layer
 * includes this: the rest of ZyperOS sees platform.h only.
 *
 * A device file defines everything platform.h declares that touches hardware -
 * video, input, levels, the backlight, LEDs, the battery, where things live on
 * the card - plus the functions below; each declaration's mark says whether
 * it must (required), may (optional, with platform_default.c's answer
 * otherwise) or must not (shared), as platform.h says. Kept this short on
 * purpose: each line here is something a second device has to answer. */

/* Drain the power key's queue and say whether a press was in it. Called while
 * a child or a game owns the screen, so it must not block. */
bool device_power_pressed(void);   /* required */

/* A game just handed input back. Forget whatever was remembered about the
 * hardware while something else was driving: the headphone jack, a mute
 * switch. */
void device_levels_forget(void);   /* optional: nothing */

/* The display, around a game. Release is called just before Diatom is told to
 * present (RUN, and the wait that follows a RESUME), take once it has handed
 * the screen back (PAUSED, EXIT, or the game gone). Nothing on a device where
 * both can draw to one framebuffer by turns, which is the Brick; passing DRM
 * master on one that drives its display through KMS. */
void device_display_release(void);   /* optional: nothing */
void device_display_take(void);   /* optional: nothing */

/* Waits up to `ms` for the frame presented last to be on the panel; false
 * when it is not there by then. Asked only while something captures the
 * system and a secret has just left the screen (src/private.h). Where a
 * present waits for the panel itself there is nothing more to wait for. */
bool device_frame_landed(int ms);   /* optional: true */

/* How long the launcher may wait for Diatom's next line while a game runs, ms
 * the launcher would wait. A device whose panel Diatom draws on returns them;
 * the host's desk mode, which shows the game's frames in its own window
 * (src/device/desk.h), shows the newest one here, takes the keys, and asks
 * for a few ms only. */
unsigned device_game_wait(unsigned ms);   /* optional: ms */

/* Shared by the portable half, for the device file. */
/* A button's edge */
void plat_set_btn(in_state *st, in_button b, bool down);   /* shared: platform.c */
/* The one engine (src/inengine.h), which every device file gives what its
 * handheld reports, from the profile in force: */
/* An EV_KEY (1 down, 0 up, 2 a repeat); false for a code the profile has no
 * button for */
bool plat_in_key(in_state *st, int code, int value);   /* shared: platform.c */
/* A button from a keyboard or desk mode */
void plat_key(in_state *st, in_button b, bool down);   /* shared: platform.c */
/* A stick's axis: whether the profile reads `code`, its range and flat as
 * the kernel says them, where it is, and each report's end */
bool plat_in_wants_axis(int code);   /* shared: platform.c */
void plat_in_axis(int code, int value, int min, int max, int flat);   /* shared: platform.c */
void plat_in_abs(int code, int value);   /* shared: platform.c */
void plat_in_sync(in_state *st);   /* shared: platform.c */
/* At each poll's start, every device: a tap of the last poll ends */
void plat_in_begin(in_state *st);   /* shared: platform.c */
/* L2 and R2 together, on a handheld whose lights show the battery
 * (battery_chord): what flashes them */
void plat_in_battery(void (*fn)(void));   /* shared: platform.c */
/* Everything held forgotten: a flush, whose let-gos are never read */
void plat_menu_forget(void);   /* shared: platform.c */
/* At each poll's end, every device: a chord taken is carried out */
void plat_menu_after(in_state *st);   /* shared: platform.c */
/* A video picture that a device keeps out of the texture its frame is drawn
 * in and puts under it only on the panel (plat_video_under: the Pixel 2's,
 * the Smart Pro's), as plat_video_under was given it */
typedef struct {
	SDL_Texture *tex;   /* NULL: the ground alone */
	SDL_Rect     src;   /* the part of tex to draw; w 0 for all of it */
	SDL_Rect     dst;   /* in screen coordinates */
	SDL_Color    bg;    /* the frame everywhere else */
} plat_under;
/* At each present's start, every device, before the bar over it: the frame
 * read back for a screenshot when one is asked (plat_grab_next). `under` is
 * the video the device puts under this frame on the panel, NULL where the
 * frame holds all of it (the picture drawn into it, or no video): the frame
 * read back goes over it as the panel shows it. Nothing more is drawn while
 * no grab is asked. */
void plat_grab_frame(SDL_Renderer *r, const plat_under *under);   /* shared: platform.c */
/* SIGTERM arrived */
bool plat_terminating(void);   /* shared: platform.c */
/* The last game ended on power */
void plat_set_power_pressed(bool on);   /* shared: platform.c */
/* One line to a running game, on the connection already open; connects for
 * nothing. */
bool plat_resident_tell(const char *fmt, ...);   /* shared: resident.c */

#endif
