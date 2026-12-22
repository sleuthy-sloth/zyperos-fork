/* make check-procfile: a process state's file (src/procfile.h).
 *
 * A folder of images and records written as one state and read back byte for
 * byte, empty files and ones over a piece's size too; the header a reader of
 * the core's name knows, and the save mark last; and a file cut short at any
 * length, damaged, or with a name that would leave the folder refused. Under
 * AddressSanitizer where the compiler has it. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "procfile.h"

static int failures;
#define CHECK(c, what) do { if (c) printf("  ok   %s\n", what); \
	else { printf("  FAIL %s\n", what); failures++; } } while (0)

static uint32_t rng = 12345;
static uint8_t rnd(void) { rng = rng * 1103515245u + 12345u; return (uint8_t)(rng >> 16); }

static void put(const char *path, const void *p, size_t n)
{
	FILE *f = fopen(path, "wb");

	if (f) { fwrite(p, 1, n, f); fclose(f); }
}

static uint8_t *get(const char *path, size_t *n)
{
	FILE *f = fopen(path, "rb");
	uint8_t *b;

	*n = 0;
	if (!f) return NULL;
	fseek(f, 0, SEEK_END);
	*n = (size_t)ftell(f);
	rewind(f);
	b = malloc(*n + 1);
	if (fread(b, 1, *n, f) != *n) *n = 0;
	fclose(f);
	return b;
}

static int count(const char *dir)
{
	DIR *d = opendir(dir);
	int n = 0;

	if (!d) return -1;
	while (readdir(d)) n++;
	closedir(d);
	return n - 2;
}

static bool same(const char *a, const char *b)
{
	size_t n, m;
	uint8_t *x = get(a, &n), *y = get(b, &m);
	bool ok = x && y && n == m && !memcmp(x, y, n);

	free(x);
	free(y);
	return ok;
}

static const uint8_t KEY[SK_KEY] = "one card's key, thirty-two bytes";
static const uint8_t OTHER[SK_KEY] = "another card's, thirty-two bytes";

static bool hex_is(const uint8_t d[32], const char *want)
{
	char s[65];
	int i;

	for (i = 0; i < 32; i++) snprintf(s + 2 * i, 3, "%02x", d[i]);
	return !strcmp(s, want);
}

/* FIPS 180-4's and RFC 4231's own examples, and the bytes given in parts */
static void hashes(void)
{
	static const char *const LONG = "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
	uint8_t d[32], a[1000], k[SK_KEY] = { 0 };
	sk_sha256 s;
	sk_mac m;
	int i;

	sk_sha256_start(&s); sk_sha256_add(&s, "abc", 3); sk_sha256_end(&s, d);
	CHECK(hex_is(d, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"), "SHA-256 of abc");
	sk_sha256_start(&s);
	for (i = 0; i < 56; i++) sk_sha256_add(&s, LONG + i, 1);
	sk_sha256_end(&s, d);
	CHECK(hex_is(d, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"),
	      "and of the two-block example, a byte at a time");
	memset(a, 'a', sizeof a);
	sk_sha256_start(&s);
	for (i = 0; i < 1000; i++) sk_sha256_add(&s, a, 1000);
	sk_sha256_end(&s, d);
	CHECK(hex_is(d, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"), "and of a million a");
	memset(k, 0x0b, 20);   /* RFC 4231's first: a short key is padded with zeros */
	sk_mac_start(&m, k); sk_mac_add(&m, "Hi There", 8); sk_mac_end(&m, d);
	CHECK(hex_is(d, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"), "HMAC-SHA256 of Hi There");
}

int main(void)
{
	static const char *const NAMES[] = { "core-1.img", "pages-1.img", "empty.img", "links",
	                                     "record.0123abcd05SAVE.rms", "record.log" };
	static const size_t SIZES[] = { 4000, (3u << 20) + 17, 0, 1u << 20, 300, 1 };
	enum { NFILES = sizeof NAMES / sizeof NAMES[0] };
	char dir[] = "/tmp/procfile-XXXXXX", a[300], b[300], st[300], bad[300], p[600], q[600], w[128];
	uint8_t mark[SF_SAVEMARK], *f, *big = calloc(1, 4u << 20);
	size_t raw, len, i, want = 0;
	char name[64], version[32];
	bool ok = true;

	if (!mkdtemp(dir) || !big) return 1;
	hashes();
	snprintf(a, sizeof a, "%s/a", dir);
	snprintf(b, sizeof b, "%s/b", dir);
	snprintf(st, sizeof st, "%s/s", dir);
	snprintf(bad, sizeof bad, "%s/bad", dir);
	for (i = 0; i < SF_SAVEMARK; i++) mark[i] = (uint8_t)(i + 1);
	CHECK(pf_folder_new(a) && pf_folder_new(b), "two folders made");
	for (i = 0; i < 1u << 17; i++) big[i * 16] = rnd();           /* packs */
	for (i = 0; i < 1u << 20; i++) big[(2u << 20) + i] = rnd();   /* does not */
	for (i = 0; i < NFILES; i++) {
		snprintf(p, sizeof p, "%s/%s", a, NAMES[i]);
		put(p, big, SIZES[i]);
		want += SIZES[i];
	}
	snprintf(p, sizeof p, "%s/old.img", b);
	put(p, big, 10);

	CHECK(pf_write(st, a, "Test Core", "1.2.3", mark, KEY, &raw) && raw == want, "written, every byte counted");
	f = get(st, &len);
	CHECK(f && len > SF_HEADER && !memcmp(f, "DIATOMST\3\0\0\0", 12) && !strcmp((char *)f + 16, "Test Core"),
	      "version 3, the core named where it always was");
	CHECK(f && !memcmp(f + len - SF_SAVEMARK, mark, SF_SAVEMARK), "the save mark last");
	CHECK(f && len < want, "packed");
	{
		sf_state s;

		CHECK(sf_unpack(f, len, &s) == SF_NOT_STATE, "no state to a reader of versions 1 and 2");
	}
	CHECK(pf_folder_new(b) && count(b) == 0, "a folder with files in it made empty");
	CHECK(pf_read(st, b, KEY, name, version) == SF_OK && !strcmp(name, "Test Core") && !strcmp(version, "1.2.3"),
	      "read back, its core and version with it");
	for (i = 0; i < NFILES; i++) {
		snprintf(p, sizeof p, "%s/%s", a, NAMES[i]);
		snprintf(q, sizeof q, "%s/%s", b, NAMES[i]);
		ok = ok && same(p, q);
	}
	CHECK(ok && count(b) == NFILES, "every file byte for byte, and no other");

	pf_folder_new(b);
	CHECK(pf_read(st, b, OTHER, name, version) == SF_FOREIGN, "one signed with another card's key is refused");

	/* Cut short: 60 lengths over the file, its last bytes among them */
	for (ok = true, i = 0; i < 60; i++) {
		put(bad, f, i < 30 ? len - 1 - i : (len - 40) * (i - 30) / 30);
		pf_folder_new(b);
		if (pf_read(bad, b, KEY, name, version) == SF_OK) ok = false;
	}
	CHECK(ok, "one cut short is refused, wherever it was cut");
	/* Damaged */
	for (ok = true, i = 0; i < 60; i++) {
		uint8_t was = f[SF_HEADER + i];

		f[SF_HEADER + i] = rnd();
		put(bad, f, len);
		pf_folder_new(b);
		if (f[SF_HEADER + i] != was && pf_read(bad, b, KEY, name, version) == SF_OK) ok = false;
		f[SF_HEADER + i] = was;
	}
	for (i = 1; i <= SF_SAVEMARK + SK_TAG; i++) {
		f[len - i] ^= 1;
		put(bad, f, len);
		pf_folder_new(b);
		if (pf_read(bad, b, KEY, name, version) != SF_FOREIGN) ok = false;
		f[len - i] ^= 1;
	}
	CHECK(ok, "one with a byte changed is refused, its end's too");
	free(f);
	/* Names that leave the folder */
	{
		static const char *const EVIL[] = { "../x", "..", ".", "/tmp/x", "a/b", "" };

		for (ok = true, i = 0; i < sizeof EVIL / sizeof EVIL[0]; i++) {
			uint8_t h[SF_HEADER];
			FILE *o = fopen(bad, "wb");
			uint8_t zero[8] = { 0 };

			sf_header(h, "Test Core", "1.2.3", 0);
			h[8] = PF_VERSION;
			fwrite(h, sizeof h, 1, o);
			fputc(PF_IMAGE, o);
			fputc((int)strlen(EVIL[i]), o);
			fputs(EVIL[i], o);
			fwrite(zero, 8, 1, o);
			fputc(PF_END, o);
			fwrite(OTHER, SK_TAG, 1, o);
			fwrite(mark, SF_SAVEMARK, 1, o);
			fclose(o);
			if (pf_read(bad, b, KEY, name, version) != SF_DAMAGED) ok = false;
		}
		CHECK(ok, "a name that is a path is refused");
	}
	snprintf(w, sizeof w, "%s/none/s", dir);
	CHECK(!pf_write(w, a, "x", "1", mark, KEY, &raw), "a place that cannot be written says so");
	{
		uint8_t k1[SK_KEY], k2[SK_KEY];

		snprintf(p, sizeof p, "%s/key", dir);
		CHECK(sk_key(p, k1) && sk_key(p, k2) && !memcmp(k1, k2, SK_KEY), "a card's key is made once and kept");
		put(p, k1, 5);
		CHECK(sk_key(p, k2) && memcmp(k1, k2, SK_KEY), "one that is not whole is made again");
		unlink(p);
		CHECK(!sk_key(w, k1) && !sk_key(NULL, k1), "no place for one, no key");
	}
	pf_folder_drop(a);
	pf_folder_drop(b);
	unlink(st);
	unlink(bad);
	CHECK(rmdir(dir) == 0, "nothing left behind");
	free(big);
	printf(failures ? "procfile: %d failed\n" : "ok: process states written, read back, broken ones refused\n",
	       failures);
	return failures ? 1 : 0;
}
