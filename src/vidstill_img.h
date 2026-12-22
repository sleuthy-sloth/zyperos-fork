/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDSTILL_IMG_H
#define ZYPEROS_VIDSTILL_IMG_H

/* A recording's still (src/vidstill.h) as a surface, with no renderer: for
 * an art worker and for a pop-up's picture. NULL for a file with none. */
#include "card2io.h"
#include "vidstill.h"

#include <SDL.h>
#include <SDL_image.h>
#include <stdio.h>
#include <stdlib.h>

static inline SDL_Surface *vidstill_load(const char *path)
{
	FILE *f = card2io_fopen(path, "rb");
	SDL_Surface *s = NULL;
	SDL_RWops *rw;
	size_t n = 0;
	void *b;

	if (!f) return NULL;
	b = vidstill_bytes(f, &n);
	fclose(f);
	if (b && (rw = SDL_RWFromConstMem(b, (int)n))) s = IMG_Load_RW(rw, 1);
	free(b);
	return s;
}

#endif
