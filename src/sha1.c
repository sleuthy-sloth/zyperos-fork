/* SPDX-License-Identifier: GPL-3.0-only */
/* SHA-1. See src/sha1.h. */
#include "sha1.h"

#include <string.h>

static uint32_t rol(uint32_t v, int s) { return (v << s) | (v >> (32 - s)); }

static void block(uint32_t h[5], const uint8_t *p)
{
	uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];

	for (int i = 0; i < 16; i++)
		w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 |
		       (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
	for (int i = 16; i < 80; i++) w[i] = rol(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
	for (int i = 0; i < 80; i++) {
		uint32_t f, k, t;

		if (i < 20)      { f = (b & c) | (~b & d);          k = 0x5a827999u; }
		else if (i < 40) { f = b ^ c ^ d;                   k = 0x6ed9eba1u; }
		else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8f1bbcdcu; }
		else             { f = b ^ c ^ d;                   k = 0xca62c1d6u; }
		t = rol(a, 5) + f + e + k + w[i];
		e = d; d = c; c = rol(b, 30); b = a; a = t;
	}
	h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
}

void sha1_begin(sha1_ctx *c)
{
	static const uint32_t H[5] = { 0x67452301u, 0xefcdab89u, 0x98badcfeu, 0x10325476u, 0xc3d2e1f0u };

	memcpy(c->h, H, sizeof c->h);
	c->n = 0;
}

void sha1_add(sha1_ctx *c, const void *data, size_t n)
{
	const uint8_t *p = data;
	size_t have = (size_t)(c->n % 64);

	c->n += n;
	if (have) {
		size_t take = 64 - have < n ? 64 - have : n;

		memcpy(c->part + have, p, take);
		p += take;
		n -= take;
		if (have + take < 64) return;
		block(c->h, c->part);
	}
	for (; n >= 64; p += 64, n -= 64) block(c->h, p);
	if (n) memcpy(c->part, p, n);
}

void sha1_end(sha1_ctx *c, uint8_t out[20])
{
	size_t rest = (size_t)(c->n % 64), tl = rest < 56 ? 64 : 128;
	uint64_t bits = c->n * 8;
	uint8_t tail[128];

	/* The last bytes, a 0x80, zeros, then the length in bits: one or two blocks. */
	memcpy(tail, c->part, rest);
	tail[rest] = 0x80;
	memset(tail + rest + 1, 0, tl - rest - 1);
	for (int i = 0; i < 8; i++) tail[tl - 1 - i] = (uint8_t)(bits >> (8 * i));
	block(c->h, tail);
	if (tl == 128) block(c->h, tail + 64);
	for (int i = 0; i < 20; i++) out[i] = (uint8_t)(c->h[i / 4] >> (24 - 8 * (i % 4)));
}

void sha1(const void *data, size_t n, uint8_t out[20])
{
	sha1_ctx c;

	sha1_begin(&c);
	sha1_add(&c, data, n);
	sha1_end(&c, out);
}

void sha1_hex(const uint8_t d[20], char out[41])
{
	static const char HEX[] = "0123456789abcdef";

	for (int i = 0; i < 20; i++) {
		out[i * 2] = HEX[d[i] >> 4];
		out[i * 2 + 1] = HEX[d[i] & 15];
	}
	out[40] = 0;
}
