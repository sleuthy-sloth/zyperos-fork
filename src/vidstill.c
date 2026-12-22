/* SPDX-License-Identifier: GPL-3.0-only */
/* See vidstill.h. */
#include "vidstill.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

/* The most a still can be: a frame of 640x480 as a PNG is a few hundred
 * kilobytes, and nothing the size of a photo belongs here */
#define STILL_MOST (8u * 1024 * 1024)

bool vidstill_named(const char *path)
{
	const size_t n = path ? strlen(path) : 0;

	return n > 4 && !strcasecmp(path + n - 4, ".mp4");
}

static uint32_t be32(const uint8_t *p)
{
	return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static uint64_t be64(const uint8_t *p) { return (uint64_t)be32(p) << 32 | be32(p + 4); }

typedef struct { char name[5]; int64_t at, end; } box;   /* `at`: what is in it */

static bool get(FILE *f, int64_t at, void *to, size_t n)
{
	return fseeko(f, (off_t)at, SEEK_SET) == 0 && fread(to, 1, n, f) == n;
}

/* The box at `*at`, no farther than `end`, and `*at` past it */
static bool next(FILE *f, int64_t *at, int64_t end, box *b)
{
	uint8_t h[16];
	int64_t size, head = 8;

	if (*at + 8 > end || !get(f, *at, h, 8)) return false;
	size = be32(h);
	if (size == 1) {
		if (*at + 16 > end || !get(f, *at, h, 16)) return false;
		size = (int64_t)be64(h + 8);
		head = 16;
	} else if (size == 0) {
		size = end - *at;
	}
	if (size < head || size > end - *at) return false;
	memcpy(b->name, h + 4, 4);
	b->name[4] = '\0';
	b->at = *at + head;
	b->end = *at + size;
	*at = b->end;
	return true;
}

/* The first box named `name` from `at` */
static bool find(FILE *f, int64_t at, int64_t end, const char *name, box *b)
{
	/* A box is eight bytes at least, but a file of nothing else is none */
	for (int k = 0; k < 4096 && next(f, &at, end, b); k++)
		if (!memcmp(b->name, name, 4)) return true;
	return false;
}

bool vidstill_read(FILE *f, vidstill *v)
{
	uint8_t h[96];
	int64_t end, at;
	box moov, b, t;

	memset(v, 0, sizeof *v);
	if (fseeko(f, 0, SEEK_END) != 0 || (end = (int64_t)ftello(f)) <= 0) return false;
	if (!find(f, 0, end, "moov", &moov) || !find(f, moov.at, moov.end, "mvhd", &b)) return false;
	/* Version 1 has its times in 64 bits */
	if (b.end - b.at < 32 || !get(f, b.at, h, 32)) return false;
	{
		const uint32_t scale = be32(h + (h[0] == 1 ? 20 : 12));
		const uint64_t d = h[0] == 1 ? be64(h + 24) : be32(h + 16);

		if (!scale || d / scale > 86400) return false;
		v->ms = (long)(d * 1000 / scale);
	}
	/* The track with a size is the picture's: the sound's says 0 by 0 */
	at = moov.at;
	for (int k = 0; k < 16 && next(f, &at, moov.end, &t); k++) {
		size_t from;

		if (memcmp(t.name, "trak", 4) || !find(f, t.at, t.end, "tkhd", &b) || b.end - b.at < 84) continue;
		if (!get(f, b.at, h, 84)) return false;
		from = h[0] == 1 ? 88 : 76;
		if (from == 88 && (b.end - b.at < 96 || !get(f, b.at, h, 96))) continue;
		if (!be32(h + from) || !be32(h + from + 4)) continue;
		v->w = (int)lround(be32(h + from) / 65536.0);
		v->h = (int)lround(be32(h + from + 4) / 65536.0);
		break;
	}
	if (v->w < 1 || v->h < 1) return false;
	/* moov/udta/meta/ilst/covr/data: a meta has four bytes before its boxes,
	 * a data eight before its bytes */
	if (find(f, moov.at, moov.end, "udta", &b) && find(f, b.at, b.end, "meta", &b) &&
	    find(f, b.at + 4, b.end, "ilst", &b) && find(f, b.at, b.end, "covr", &b) &&
	    find(f, b.at, b.end, "data", &b) && b.end - b.at > 8 && b.end - b.at < STILL_MOST) {
		v->at = (long)(b.at + 8);
		v->bytes = (size_t)(b.end - b.at - 8);
	}
	return true;
}

void *vidstill_bytes(FILE *f, size_t *n)
{
	vidstill v;
	void *p;

	*n = 0;
	if (!vidstill_read(f, &v) || !v.bytes || !(p = malloc(v.bytes))) return NULL;
	if (!get(f, v.at, p, v.bytes)) {
		free(p);
		return NULL;
	}
	*n = v.bytes;
	return p;
}

void vidstill_time(long ms, char *out, size_t n)
{
	const long s = ms < 0 ? 0 : (ms + 500) / 1000;

	if (s < 3600) snprintf(out, n, "%ld:%02ld", s / 60, s % 60);
	else snprintf(out, n, "%ld:%02ld:%02ld", s / 3600, s / 60 % 60, s % 60);
}
