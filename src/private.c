/* SPDX-License-Identifier: GPL-3.0-only */
/* What must never be in a recording of the system (src/private.h) */
#include "private.h"
#include "capsay.h"

#include <stdio.h>

#include <string.h>

/* In front of a private name: a byte no text has and no font is asked for */
#define TAG '\x02'

/* The names tagged, each kept once and the oldest given up last: a screen
 * keeps its rows' texts from one pass to the next, never this many */
#define NAMES    160
#define NAME_LEN 160

/* Frames without a mark on the panel before the capture may look again. A
 * frame leaves the panel when the next one lands, but one frame can still
 * wait behind the one that is landing (SDL's turned panel keeps three
 * buffers, and so does the A133's framebuffer): by the third, none is left. */
#define FRAMES 3
#define LAND_MS 50              /* three refreshes at 60 Hz: past it, not counted */

static bool     g_mark;         /* the frame being drawn */
static bool     g_last;         /* the frame presented last */
static bool     g_clear;        /* the capture was told it may look */
static bool     g_waits;        /* told to hide, and has not answered */
static bool     g_left;         /* one with a mark may still be on the panel */
static bool     g_late;         /* the last frame was not seen to land */
static int      g_without;      /* frames without a mark since the last with one */

void private_mark(void) { g_mark = true; }

const char *private_name(const char *name)
{
	static char kept[NAMES][NAME_LEN];
	static int  next;
	char *k;
	int i;

	if (!name || !*name || *name == TAG) return name;
	for (i = 0; i < NAMES && kept[i][0]; i++)
		if (!strncmp(kept[i] + 1, name, NAME_LEN - 2)) return kept[i];
	k = kept[next];
	next = (next + 1) % NAMES;
	snprintf(k, NAME_LEN, "%c%s", TAG, name);
	return k;
}

const char *private_plain(const char *s)
{
	static char out[4][1024];
	static int  turn;
	const char *p = s;
	char *o;
	size_t n = 0;

	if (!s || !strchr(s, TAG)) return s;
	o = out[turn];
	turn = (turn + 1) % 4;
	for (; *p && n < sizeof out[0] - 1; p++)
		if (*p != TAG) o[n++] = *p;
	o[n] = '\0';
	return o;
}

const char *private_drawn(const char *s)
{
	const char *plain = private_plain(s);

	if (plain != s) private_mark();
	return plain;
}

static void fresh(void)
{
	g_clear = g_waits = g_late = false;
	g_left = g_last;
	g_without = 0;
}

bool private_on(void)
{
	if (!capsay_on()) return false;
	capsay_look();
	if (!capsay_on()) fresh();      /* it ended */
	return capsay_on();
}

bool private_begin_on(int fd, const char *program)
{
	const bool was = capsay_on(), ok = capsay_take(fd, program);

	if (ok || was) fresh();
	return ok;
}

bool private_begin(const char *program)
{
	const bool was = capsay_on(), ok = capsay_open(program);

	if (ok || was) fresh();
	return ok;
}

void private_end(void)
{
	const bool was = capsay_on();

	capsay_close();
	if (was) fresh();
}

bool private_may_show(void)
{
	g_last = g_mark;
	g_mark = false;
	if (!g_last || !capsay_on()) return true;
	g_left = true;
	g_without = 0;
	if (!g_clear && !g_waits) return true;          /* hidden already */
	/* Waited for once; while it still owes the answer, only looked at, so
	 * the screen's keys go on */
	switch (capsay_hide(g_waits ? 0 : CAPSAY_WAIT_MS)) {
	case CAPSAY_WAITS:
		if (!g_waits) fprintf(stderr, "private: the capture did not say it is hidden; the screen waits\n");
		g_clear = false;
		g_waits = true;
		return false;
	case CAPSAY_GONE:
		fresh();
		return true;
	case CAPSAY_HIDDEN:
		break;
	}
	g_clear = g_waits = false;
	return true;
}

void private_shown(bool (*landed)(int ms))
{
	if (!private_on() || g_last || g_clear) return;
	g_late = !landed(LAND_MS);
	if (g_late || ++g_without < FRAMES) return;
	g_left = false;
	g_clear = capsay_clear();
	if (g_clear) g_waits = false;
}

/* Not after a frame that was not seen to land: those come at the screen's own
 * pace, so a display that says nothing does not keep a still screen drawing */
bool private_wants_frame(void)
{
	if (!capsay_on()) return false;
	return g_last ? g_waits : !g_clear && !g_late;
}

bool private_away(void)
{
	if (!private_on()) return true;
	if (!g_clear && !g_left) g_clear = capsay_clear();
	if (g_clear) g_waits = false;
	return g_clear;
}
