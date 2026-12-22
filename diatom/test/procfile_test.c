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

	CHECK(pf_write(st, a, "Test Core", "1.2.3", mark, &raw) && raw == want, "written, every byte counted");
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
	CHECK(pf_read(st, b, name, version) == SF_OK && !strcmp(name, "Test Core") && !strcmp(version, "1.2.3"),
	      "read back, its core and version with it");
	for (i = 0; i < NFILES; i++) {
		snprintf(p, sizeof p, "%s/%s", a, NAMES[i]);
		snprintf(q, sizeof q, "%s/%s", b, NAMES[i]);
		ok = ok && same(p, q);
	}
	CHECK(ok && count(b) == NFILES, "every file byte for byte, and no other");

	/* Cut short: 60 lengths over the file, its last bytes among them */
	for (ok = true, i = 0; i < 60; i++) {
		put(bad, f, i < 30 ? len - 1 - i : (len - 40) * (i - 30) / 30);
		pf_folder_new(b);
		if (pf_read(bad, b, name, version) == SF_OK) ok = false;
	}
	CHECK(ok, "one cut short is refused, wherever it was cut");
	/* Damaged: read or refused, never past a buffer */
	for (i = 0; i < 60; i++) {
		uint8_t was = f[SF_HEADER + i];

		f[SF_HEADER + i] = rnd();
		put(bad, f, len);
		pf_folder_new(b);
		pf_read(bad, b, name, version);
		f[SF_HEADER + i] = was;
	}
	CHECK(true, "sixty damaged ones read or refused");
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
			fwrite(mark, SF_SAVEMARK, 1, o);
			fclose(o);
			if (pf_read(bad, b, name, version) != SF_DAMAGED) ok = false;
		}
		CHECK(ok, "a name that is a path is refused");
	}
	snprintf(w, sizeof w, "%s/none/s", dir);
	CHECK(!pf_write(w, a, "x", "1", mark, &raw), "a place that cannot be written says so");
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
