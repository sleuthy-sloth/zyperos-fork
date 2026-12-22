/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_SHA1_H
#define ZYPEROS_SHA1_H

/* SHA-1 (FIPS 180-4), plain and small: Player 2's WebSocket handshake asks
 * for it (src/p2d/ws.c), and Immich names a file by it, so a picture its
 * server has is never sent again (src/immichd.c). Not used for anything that
 * needs to be secure, and no crypto library linked for it. */
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* The whole of `data` at once */
void sha1(const void *data, size_t n, uint8_t out[20]);

/* Or a piece at a time, for a file read as it goes */
typedef struct {
	uint32_t h[5];
	uint64_t n;            /* the bytes so far */
	uint8_t  part[64];     /* the last of them, less than a block */
} sha1_ctx;
void sha1_begin(sha1_ctx *c);
void sha1_add(sha1_ctx *c, const void *data, size_t n);
void sha1_end(sha1_ctx *c, uint8_t out[20]);

/* As 40 lowercase hex digits and a NUL */
void sha1_hex(const uint8_t d[20], char out[41]);

#endif
