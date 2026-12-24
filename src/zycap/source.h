/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYCAP_SOURCE_H
#define ZYCAP_SOURCE_H

/* Where the picture and the sound come from: the handheld's panel and codec
 * (handheld.c), or the check's own (tools/zycap-fake.c). The picture is one
 * thread's, the sound another's. */
#include "../capshare.h"
#include "ear.h"

/* What a picture is or would be now: its size, format and shape, with nothing
 * read of what it shows. False for a dark panel. */
bool source_is(bool half, cap_slot *is);

/* The picture that shows now, good until source_done, or NULL; how long the
 * GPU was waited for (0 for one read by the CPU). `is` as source_is has it. */
const uint8_t *source_look(bool half, cap_slot *is, double *waited);
void           source_done(void);

/* Everything the picture took, let go of */
void source_close(void);

/* The codec's ring, for as long as it is asked: false for no sound to be had.
 * source_feed keeps it running while nobody else plays. */
bool source_sound(ear_codec *c, unsigned *rate);
void source_feed(void);
void source_mute(void);

/* The source's own arguments (--cpu), true for one of them; and what it is
 * using, for the log */
bool        source_arg(const char *arg);
const char *source_name(void);

#endif
