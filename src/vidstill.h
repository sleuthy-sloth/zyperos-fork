/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_VIDSTILL_H
#define ZYPEROS_VIDSTILL_H

/* What a recording says of itself without a frame of it decoded
 * (DESIGN.md 11.68): how long it is, the shape it is shown at, and the
 * picture it carries as a song carries its cover (zyrec puts one of its
 * frames there, src/zyrec/zyrec.c). An MP4 is boxes in boxes, each its
 * length and its name, so the parts are found by stepping over the others:
 * some twenty reads of a few bytes and one of the picture, whatever the
 * file's length. The launcher links no FFmpeg.
 *
 * Pure C, no SDL: src/album.c reads the length as it reads the card,
 * src/vidstill_img.h makes the picture a surface on an art worker, and
 * tools/album-check.c holds this. */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>

/* A file's name, by its end alone */
bool vidstill_named(const char *path);

typedef struct {
	long   ms;             /* its length */
	int    w, h;           /* the picture as it is shown, its pixels' shape counted */
	long   at;             /* the still in the file, and its bytes; 0 for none */
	size_t bytes;
} vidstill;

/* False for a file that is no MP4 with a picture and a length: one cut
 * short, or anything else by that name */
bool vidstill_read(FILE *f, vidstill *v);

/* The still's bytes, malloc'd, a PNG's or a JPEG's; NULL for none */
void *vidstill_bytes(FILE *f, size_t *n);

/* "0:34" */
void vidstill_time(long ms, char *out, size_t n);

#endif
