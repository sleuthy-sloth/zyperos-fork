/* SPDX-License-Identifier: GPL-3.0-only */
/* diatom/src/zip.c: any file named .zip. What it hands over is the size it
 * says, every byte of it written. */
#include <stdbool.h>
#include <unistd.h>

#include "fuzz.h"
#include "diatom.h"

/* A directory can say an entry is 4 GB; the load asks for that and is
 * refused, as on a handheld without the memory */
const char *__asan_default_options(void)
{
	return "allocator_may_return_null=1:max_allocation_size_mb=64";
}

static void progress(double frac) { FUZZ_CHECK(frac >= 0 && frac <= 1); }

static char g_path[64];

static void tidy(void) { unlink(g_path); }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	void *out;
	size_t len, i, named;
	unsigned sum = 0;
	char name[8];
	FILE *f;

	if (!g_path[0]) {
		snprintf(g_path, sizeof g_path, "/tmp/zyperos-fuzz-%ld.zip", (long)getpid());
		atexit(tidy);
		diatom_zip_on_progress(progress);
	}
	if (!(f = fopen(g_path, "wb"))) abort();
	if (size && fwrite(data, 1, size, f) != size) abort();
	if (fclose(f)) abort();
	for (named = 0; named < 2; named++) {
		if (diatom_zip_load(g_path, &out, &len, named ? name : NULL, named ? sizeof name : 0)) {
			FUZZ_CHECK(out && len);
			if (named) FUZZ_CHECK(memchr(name, 0, sizeof name));
			for (i = 0; i < len; i++) sum += ((unsigned char *)out)[i];
			free(out);
		} else {
			FUZZ_CHECK(!out && !len);
		}
	}
	{ volatile unsigned read_it = sum; (void)read_it; }
	return 0;
}
