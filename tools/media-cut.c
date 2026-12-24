/* SPDX-License-Identifier: GPL-3.0-only */
/* src/mediafile.c as it is, for check-media, but for the power that goes just
 * before the media_cut-th step of a change of covers: a file renamed, or the
 * records written. The launcher has no such hook. */
#include "../src/artsrc.h"
#include "../src/card2io.h"

#include <unistd.h>

/* 0: never */
int media_cut;

static void step(void)
{
	if (media_cut && !--media_cut) _exit(9);
}

static int cut_rename(const char *from, const char *to)
{
	step();
	return card2io_rename(from, to);
}

static bool cut_records(const char *folder, const char *name, const art_source *shelf, const art_source *before)
{
	step();
	return artsrc_records(folder, name, shelf, before);
}

#define card2io_rename cut_rename
#define artsrc_records cut_records
#include "../src/mediafile.c"
