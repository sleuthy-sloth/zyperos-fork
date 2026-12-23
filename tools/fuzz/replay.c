/* SPDX-License-Identifier: GPL-3.0-only */
/* A fuzz target without libFuzzer: every seed as it is, then N fixed changes
 * to each (bytes set, bits turned, pieces cut, doubled and joined to another
 * seed), the same on every run and every computer, so a failure is a bug and
 * never a chance. Any compiler builds it; make fuzz is what looks further.
 *
 *     replay N FILE...
 *
 * The input that ends it is written to <program>.crash. */
#include "fuzz.h"

#define MAX_IN (64 * 1024)

static const uint8_t *g_now;
static size_t g_now_len;
static char g_crash[1024];

#if defined(__SANITIZE_ADDRESS__)
#define HAVE_ASAN 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define HAVE_ASAN 1
#endif
#endif

#ifdef HAVE_ASAN
void __sanitizer_set_death_callback(void (*fn)(void));

static void keep_input(void)
{
	FILE *f = fopen(g_crash, "wb");

	if (!f) return;
	if (g_now_len) fwrite(g_now, 1, g_now_len, f);
	fclose(f);
	fprintf(stderr, "the input is in %s\n", g_crash);
}
#endif

static uint32_t g_rng;

static uint32_t rnd(uint32_t below)
{
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 17;
	g_rng ^= g_rng << 5;
	return below ? g_rng % below : 0;
}

typedef struct { uint8_t *b; size_t n; } seed;

static seed read_seed(const char *path)
{
	seed s = { malloc(MAX_IN), 0 };
	FILE *f = fopen(path, "rb");

	if (!s.b || !f) { fprintf(stderr, "%s: cannot read it\n", path); exit(2); }
	s.n = fread(s.b, 1, MAX_IN, f);
	fclose(f);
	return s;
}

static void run(const uint8_t *b, size_t n)
{
	g_now = b;
	g_now_len = n;
	LLVMFuzzerTestOneInput(b, n);
}

static size_t change(uint8_t *b, size_t n, const seed *other)
{
	static const uint8_t odd[] = { 0, 1, 0x7f, 0x80, 0xff, '%', '/', '.', '"', '\\', '\r', '\n', ' ', '-', '9', '{' };
	size_t at = rnd((uint32_t)n), len;

	switch (rnd(7)) {
	case 0: if (n) b[at] = odd[rnd(sizeof odd)]; break;
	case 1: if (n) b[at] ^= (uint8_t)(1u << rnd(8)); break;
	case 2: if (n) b[at] = (uint8_t)rnd(256); break;
	case 3: return at;                                     /* cut short */
	case 4:                                                /* a piece out */
		len = rnd((uint32_t)(n - at) + 1);
		memmove(b + at, b + at + len, n - at - len);
		return n - len;
	case 5:                                                /* a piece twice */
		len = rnd((uint32_t)(n - at) + 1);
		if (n + len > MAX_IN) break;
		memmove(b + at + len, b + at, n - at);
		return n + len;
	default:                                               /* another's end */
		len = other->n - rnd((uint32_t)other->n + 1);
		if (at + len > MAX_IN) break;
		memcpy(b + at, other->b + other->n - len, len);
		return at + len;
	}
	return n;
}

int main(int argc, char **argv)
{
	static uint8_t buf[MAX_IN];
	long changes, ran = 0;
	int i, nseeds = argc - 2;
	seed *s;

	if (argc < 3) { fprintf(stderr, "usage: %s CHANGES FILE...\n", argv[0]); return 2; }
	snprintf(g_crash, sizeof g_crash, "%s.crash", argv[0]);
	remove(g_crash);
#ifdef HAVE_ASAN
	__sanitizer_set_death_callback(keep_input);
#endif
	changes = strtol(argv[1], NULL, 10);
	s = calloc((size_t)nseeds, sizeof *s);
	if (!s) return 2;
	for (i = 0; i < nseeds; i++) s[i] = read_seed(argv[i + 2]);
	for (i = 0; i < nseeds; i++) {
		long k;

		run(s[i].b, s[i].n);
		ran++;
		g_rng = 2463534242u + (uint32_t)i;
		for (k = 0; k < changes; k++) {
			size_t n = s[i].n;
			uint32_t many = 1 + rnd(4);

			memcpy(buf, s[i].b, n);
			while (many--) n = change(buf, n, &s[rnd((uint32_t)nseeds)]);
			run(buf, n);
			ran++;
		}
	}
	printf("  %s: %ld inputs\n", strrchr(argv[0], '/') ? strrchr(argv[0], '/') + 1 : argv[0], ran);
	for (i = 0; i < nseeds; i++) free(s[i].b);
	free(s);
	return 0;
}
