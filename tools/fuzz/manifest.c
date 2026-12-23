/* SPDX-License-Identifier: GPL-3.0-only */
/* update/manifest.c: a release list is parsed before its signature is looked
 * at, so the parser reads what anybody sent. One it takes holds what
 * update/update.h says it does. */
#include "fuzz.h"
#include "../../update/update.h"

static int sign(int v) { return (v > 0) - (v < 0); }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	char *text = fuzz_copy(data, size, 0), *nl, err[200] = "";
	up_manifest m;
	int i;

	if (up_manifest_parse(text, size, &m, err, sizeof err)) {
		FUZZ_CHECK(m.nfiles > 0 && m.nfiles <= UP_MAX_FILES && m.nclosed <= UP_MAX_CLOSED);
		FUZZ_CHECK(m.body_len > 0 && m.body_len < m.text_len && m.text[m.body_len - 1] == '\n');
		FUZZ_CHECK(strlen(m.keyid) == 16);
		for (i = 0; i < m.nfiles; i++) {
			const up_file *f = &m.files[i];

			FUZZ_CHECK(up_path_ok(f->path) && !up_path_reserved(f->path));
			FUZZ_CHECK(f->offset <= m.pack_size && f->stored <= m.pack_size - f->offset);
			FUZZ_CHECK(!i || strcmp(m.files[i - 1].path, f->path) < 0);
		}
		for (i = 0; i < m.ndirs; i++) FUZZ_CHECK(up_path_ok(m.dirs[i]) && !up_path_reserved(m.dirs[i]));
		for (i = 0; i < m.nclosed; i++) FUZZ_CHECK(up_closed_name_ok(m.closed[i].name, m.closed[i].sha));
	} else {
		FUZZ_CHECK(err[0]);
	}
	up_manifest_free(&m);
	free(text);

	/* Two versions, a line each: which is newer does not depend on which is
	 * asked about first */
	text = fuzz_copy(data, size, 1);
	if ((nl = strchr(text, '\n'))) {
		char *b = nl + 1;

		*nl = '\0';
		b[strcspn(b, "\n")] = '\0';
		FUZZ_CHECK(sign(up_version_cmp(text, b)) == -sign(up_version_cmp(b, text)));
		FUZZ_CHECK(up_version_cmp(text, text) == 0);
	}
	free(text);
	return 0;
}
