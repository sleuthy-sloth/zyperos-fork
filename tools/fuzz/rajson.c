/* SPDX-License-Identifier: GPL-3.0-only */
/* src/rajson.c: every value of any text, walked as the callers walk it. The
 * text has no NUL behind it: js_root takes a length, and that is the end. */
#include <stdbool.h>

#include "fuzz.h"
#include "../../src/rajson.h"

static const char *g_end;
static int g_left;

/* js_int is strtol on the value alone (strtol takes \v and \f for spaces,
 * which JSON does not) */
static void number(jsv v)
{
	size_t n = (size_t)(v.e - v.b);
	char *s = fuzz_copy((const uint8_t *)v.b, n, 1), *p = s;

	p += strspn(p, " \t\r\n");
	if (*p == '"') p++;
	if (!strpbrk(s, "\v\f")) FUZZ_CHECK(js_int(v) == strtol(p, NULL, 10));
	free(s);
}

static void walk(jsv v, int depth)
{
	static const size_t sizes[] = { 1, 2, 3, 5, 64 };
	jsv it = { 0 }, k, e;
	size_t i;

	if (depth > 12 || g_left-- <= 0) return;
	FUZZ_CHECK(v.b <= v.e && v.e <= g_end);
	for (i = 0; i < sizeof sizes / sizeof *sizes; i++) {
		char *out = malloc(sizes[i]);

		if (!out) abort();
		js_str(v, out, sizes[i]);
		FUZZ_CHECK(memchr(out, 0, sizes[i]));
		free(out);
	}
	(void)js_int(v);
	if (v.e - v.b < 64) number(v);
	(void)js_is_true(v);
	if (js_member(v, "ID", &e)) walk(e, depth + 1);
	while (js_next(v, &it, &e)) walk(e, depth + 1);
	memset(&it, 0, sizeof it);
	while (js_next_member(v, &it, &k, &e)) { walk(k, depth + 1); walk(e, depth + 1); }
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	char *text = fuzz_copy(data, size, 0);

	g_end = text + size;
	g_left = 2000;
	walk(js_root(text, size), 0);
	free(text);
	return 0;
}
