/* SPDX-License-Identifier: GPL-3.0-only */
/* src/xfer.c: a path from the network is inside a root or refused. The
 * second card's root is a folder that is not there, so its look at each name
 * on the way runs and finds nothing. */
#include <stdbool.h>

#include "fuzz.h"
#include "../../src/xfer.h"

static bool known(const char *folder) { return !strcmp(folder, "NES") || !strcmp(folder, "gba"); }

static void inside(const char *p)
{
	const char *s;
	size_t n = 0;
	int i;

	for (i = 0; i < xfer_root_count(); i++) {
		const xfer_root *r = xfer_root_at(i);

		n = strlen(r->path);
		if (!strncmp(p, r->path, n) && (p[n] == '\0' || p[n] == '/')) break;
	}
	FUZZ_CHECK(i < xfer_root_count());
	for (s = p + n; *s; ) {
		size_t len = strcspn(++s, "/");

		FUZZ_CHECK(len > 0 && len < XFER_NAME_MAX);
		FUZZ_CHECK(!(len == 1 && s[0] == '.') && !(len == 2 && s[0] == '.' && s[1] == '.'));
		s += len;
	}
	for (s = p; *s; s++) FUZZ_CHECK((unsigned char)*s >= 0x20 && *s != 0x7f);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	static const size_t sizes[] = { 1, 12, 40, XFER_PATH_MAX };
	static bool ready;
	char *url;
	size_t i;

	if (!ready) {
		xfer_set_card2("/nonexistent-zyperos-fuzz/card2", known);
		xfer_set_systems(known);
		xfer_init("/nonexistent-zyperos-fuzz/Roms", "/nonexistent-zyperos-fuzz",
		          "/nonexistent-zyperos-fuzz/shared");
		xfer_card2_set(XFER_CARD2_IN, "/nonexistent-zyperos-fuzz/card2/roms");
		FUZZ_CHECK(xfer_card2_state() == XFER_CARD2_IN);
		ready = true;
	}
	url = fuzz_copy(data, size, 1);
	for (i = 0; i < sizeof sizes / sizeof *sizes; i++) {
		char *out = malloc(sizes[i]);

		if (!out) abort();
		if (xfer_resolve(url, out, sizes[i])) {
			const char *why;

			FUZZ_CHECK(memchr(out, 0, sizes[i]));
			inside(out);
			(void)xfer_delete_rule(out, &why);
			(void)xfer_console(out);
			(void)xfer_inside(out);
		}
		if (xfer_decode(url, out, sizes[i])) {
			FUZZ_CHECK(memchr(out, 0, sizes[i]));
			if (xfer_name_ok(out)) FUZZ_CHECK(!strchr(out, '/') && strcmp(out, ".."));
		}
		free(out);
	}
	(void)xfer_name_ok(url);
	(void)xfer_inside(url);
	(void)xfer_delete_rule(url, NULL);
	(void)xfer_card2_out(url);
	free(url);
	return 0;
}
