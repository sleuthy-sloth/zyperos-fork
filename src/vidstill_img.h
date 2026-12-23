/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDSTILL_IMG_H
#define ZYPEROS_VIDSTILL_IMG_H

/* A recording's still (src/vidstill.h) as a surface, with no renderer: for
 * an art worker, a shot, and a pop-up's picture, the one way each of them
 * has to it. NULL for a file with none.
 *
 * What an MP4 says it carries is anyone's word, and a few bytes can say they
 * are a picture that takes all the memory there is. So it is decoded only
 * when it is one of the two kinds a still is, by its first bytes
 * (src/albumfit.h's reader), and no larger than a video's frame: the most
 * MP4 shows (src/mp4frame.h), under what Album reads of a photo. */
#include "albumfit.h"
#include "card2io.h"
#include "mp4frame.h"
#include "vidstill.h"

#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <stdlib.h>

#define VIDSTILL_MAX_PIXELS ((long)MPF_MAX_W * MPF_MAX_H)
_Static_assert(VIDSTILL_MAX_PIXELS <= ALBUMFIT_MAX_PIXELS, "a still is never more than a photo Album reads");
/* A frame's longest side, standing or lying, with room to spare */
#define VIDSTILL_MAX_SIDE 4096

static inline SDL_Surface *vidstill_decode(const void *b, size_t n)
{
	int w = 0, h = 0;
	const albumfit_kind kind = albumfit_size_mem(b, n, &w, &h);
	SDL_RWops *rw;

	if ((kind != ALBUMFIT_PNG && kind != ALBUMFIT_JPEG) || w < 1 || h < 1 || w > VIDSTILL_MAX_SIDE || h > VIDSTILL_MAX_SIDE ||
	    (long)w * h > VIDSTILL_MAX_PIXELS)
		return NULL;
	if (!(rw = SDL_RWFromConstMem(b, (int)n))) return NULL;
	return IMG_LoadTyped_RW(rw, 1, kind == ALBUMFIT_PNG ? "PNG" : "JPG");
}

static inline SDL_Surface *vidstill_load(const char *path)
{
	FILE *f = card2io_fopen(path, "rb");
	SDL_Surface *s = NULL;
	size_t n = 0;
	void *b;

	if (!f) return NULL;
	b = vidstill_bytes(f, &n);
	fclose(f);
	if (b) s = vidstill_decode(b, n);
	free(b);
	return s;
}

#endif
