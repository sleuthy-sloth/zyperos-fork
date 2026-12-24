/* SPDX-License-Identifier: GPL-3.0-only */
/* The start of a Diatom state's core part (src/statepeek.h) */
#include <stdio.h>
#include <string.h>

#include "statepeek.h"

/* diatom/src/statefile.h: "DIATOMST", version, payload, core name (64),
 * core version (32), then in version 2 the codec and the stored length */
#define SF_V1     112u
#define SF_V2     120u
#define SF_NAME   16u
#define SF_LZ4    1u
#define PEEK_MAX  4096u

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

/* The first `want` bytes an LZ4 block makes (lz4's block format: a token,
 * its literals, a two-byte offset back and a match, again), from the
 * block's first `n` bytes; how many it made */
static size_t lz4_prefix(const uint8_t *in, size_t n, uint8_t *out, size_t want)
{
	size_t i = 0, o = 0;

	while (i < n && o < want) {
		unsigned tok = in[i++], b;
		size_t lit = tok >> 4, m, off;

		if (lit == 15)
			do {
				if (i >= n) return o;
				b = in[i++];
				lit += b;
			} while (b == 255);
		for (; lit; lit--) {
			if (i >= n) return o;
			if (o < want) out[o] = in[i];
			o++;
			i++;
			if (o >= want) return want;
		}
		if (i + 2 > n) return o;
		off = (size_t)in[i] | (size_t)in[i + 1] << 8;
		i += 2;
		if (!off || off > o) return o;
		m = (tok & 15u) + 4;
		if ((tok & 15u) == 15)
			do {
				if (i >= n) return o;
				b = in[i++];
				m += b;
			} while (b == 255);
		for (; m && o < want; m--, o++) out[o] = out[o - off];
	}
	return o < want ? o : want;
}

size_t sp_peek(const char *path, uint8_t *out, size_t want, char *core, size_t core_n)
{
	uint8_t file[SF_V2 + PEEK_MAX];
	size_t got, at, made;
	uint32_t version, codec = 0;
	FILE *f;

	if (!path || !out || !want || want > PEEK_MAX || !(f = fopen(path, "rb"))) return 0;
	got = fread(file, 1, sizeof file, f);
	fclose(f);
	if (got < SF_V1 || memcmp(file, "DIATOMST", 8)) return 0;
	version = le32(file + 8);
	if (version == 1) at = SF_V1;
	else if (version == 2 && got >= SF_V2) {
		at = SF_V2;
		codec = le32(file + 112);
	} else
		return 0;
	if (codec == SF_LZ4) made = lz4_prefix(file + at, got - at, out, want);
	else if (codec == 0) {
		made = got - at < want ? got - at : want;
		memcpy(out, file + at, made);
	} else
		return 0;
	if (core && core_n) {
		size_t k;

		for (k = 0; k + 1 < core_n && k < 64 && file[SF_NAME + k]; k++) core[k] = (char)file[SF_NAME + k];
		core[k] = '\0';
	}
	return made;
}
