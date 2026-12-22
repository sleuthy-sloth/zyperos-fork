/* See statekey.h. SHA-256 is FIPS 180-4's, HMAC RFC 2104's. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "statekey.h"

static uint32_t ror(uint32_t v, int n) { return v >> n | v << (32 - n); }

static void block(uint32_t h[8], const uint8_t *b)
{
	static const uint32_t K[64] = {
		0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
		0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
		0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
		0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
		0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
		0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
		0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
	};
	uint32_t w[64], v[8];
	int i;

	for (i = 0; i < 16; i++)
		w[i] = (uint32_t)b[4 * i] << 24 | (uint32_t)b[4 * i + 1] << 16 |
		       (uint32_t)b[4 * i + 2] << 8 | b[4 * i + 3];
	for (; i < 64; i++)
		w[i] = w[i - 16] + w[i - 7] + (ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ w[i - 15] >> 3) +
		       (ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ w[i - 2] >> 10);
	memcpy(v, h, sizeof v);
	for (i = 0; i < 64; i++) {
		uint32_t a = v[7] + (ror(v[4], 6) ^ ror(v[4], 11) ^ ror(v[4], 25)) +
		             ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
		uint32_t c = (ror(v[0], 2) ^ ror(v[0], 13) ^ ror(v[0], 22)) +
		             ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));

		memmove(v + 1, v, 7 * sizeof v[0]);
		v[4] += a;
		v[0] = a + c;
	}
	for (i = 0; i < 8; i++) h[i] += v[i];
}

void sk_sha256_start(sk_sha256 *s)
{
	static const uint32_t H[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
	                               0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };

	memcpy(s->h, H, sizeof H);
	s->n = 0;
}

void sk_sha256_add(sk_sha256 *s, const void *data, size_t n)
{
	const uint8_t *p = data;
	size_t have = s->n % 64, k;

	s->n += n;
	if (have) {
		k = n < 64 - have ? n : 64 - have;
		memcpy(s->b + have, p, k);
		p += k;
		n -= k;
		if (have + k < 64) return;
		block(s->h, s->b);
	}
	for (; n >= 64; n -= 64, p += 64) block(s->h, p);
	if (n) memcpy(s->b, p, n);
}

void sk_sha256_end(sk_sha256 *s, uint8_t out[32])
{
	uint64_t bits = s->n * 8;
	size_t have = s->n % 64;
	int i;

	s->b[have++] = 0x80;
	if (have > 56) {
		memset(s->b + have, 0, 64 - have);
		block(s->h, s->b);
		have = 0;
	}
	memset(s->b + have, 0, 56 - have);
	for (i = 0; i < 8; i++) s->b[56 + i] = (uint8_t)(bits >> (56 - 8 * i));
	block(s->h, s->b);
	for (i = 0; i < 32; i++) out[i] = (uint8_t)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

void sk_mac_start(sk_mac *m, const uint8_t key[SK_KEY])
{
	uint8_t a[64], b[64];
	int i;

	for (i = 0; i < 64; i++) {
		uint8_t k = i < SK_KEY ? key[i] : 0;

		a[i] = k ^ 0x36;
		b[i] = k ^ 0x5c;
	}
	sk_sha256_start(&m->in);
	sk_sha256_add(&m->in, a, 64);
	sk_sha256_start(&m->out);
	sk_sha256_add(&m->out, b, 64);
}

void sk_mac_add(sk_mac *m, const void *p, size_t n) { sk_sha256_add(&m->in, p, n); }

void sk_mac_end(sk_mac *m, uint8_t tag[SK_TAG])
{
	uint8_t d[32];

	sk_sha256_end(&m->in, d);
	sk_sha256_add(&m->out, d, 32);
	sk_sha256_end(&m->out, tag);
}

bool sk_same(const uint8_t a[SK_TAG], const uint8_t b[SK_TAG])
{
	uint8_t d = 0;
	int i;

	for (i = 0; i < SK_TAG; i++) d |= a[i] ^ b[i];
	return d == 0;
}

static bool read_key(const char *path, uint8_t *key, bool whole)
{
	uint8_t more;
	int  f = open(path, O_RDONLY | O_CLOEXEC);
	bool ok = f >= 0 && read(f, key, SK_KEY) == SK_KEY && (!whole || read(f, &more, 1) == 0);

	if (f >= 0) close(f);
	return ok;
}

bool sk_key(const char *path, uint8_t key[SK_KEY])
{
	char tmp[1100];
	bool ok;
	int  f;

	if (!path || !path[0] || (size_t)snprintf(tmp, sizeof tmp, "%s.tmp", path) >= sizeof tmp) return false;
	if (read_key(path, key, true)) return true;
	/* None yet, or not a whole one: a new one, and the states signed with a
	 * lost one are nobody's */
	if (!read_key("/dev/urandom", key, false)) return false;
	f = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
	if (f < 0) return false;
	ok = write(f, key, SK_KEY) == SK_KEY && fsync(f) == 0;
	if (close(f) != 0) ok = false;
	if (ok && rename(tmp, path) == 0) return true;
	unlink(tmp);
	return false;
}
