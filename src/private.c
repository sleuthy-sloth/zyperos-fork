/* SPDX-License-Identifier: GPL-3.0-only */
/* What must never be in a recording of the system (src/private.h) */
#include "private.h"
#include "capsay.h"

#include <stdio.h>

/* A name's cover: bullets, as many for every name, so its length is not
 * told either */
#define COVER "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2"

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
static int      g_without;      /* frames without a mark since the last with one */
static unsigned g_epoch;

void private_mark(void) { g_mark = true; }
bool private_on(void) { return capsay_on(); }
unsigned private_epoch(void) { return g_epoch; }

const char *private_name(const char *name)
{
	return name && *name && capsay_on() ? COVER : name;
}

static void fresh(void)
{
	g_epoch++;
	g_clear = g_waits = false;
	g_without = 0;
}

bool private_begin_on(int fd, const char *program)
{
	const bool ok = capsay_take(fd, program);

	fresh();
	return ok;
}

bool private_begin(const char *program)
{
	const bool ok = capsay_open(program);

	fresh();
	return ok;
}

void private_end(void)
{
	capsay_close();
	fresh();
}

bool private_may_show(void)
{
	g_last = g_mark;
	g_mark = false;
	if (!g_last || !capsay_on()) return true;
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
		fresh();                                /* names are shown again */
		return true;
	case CAPSAY_HIDDEN:
		break;
	}
	g_clear = g_waits = false;
	return true;
}

void private_shown(bool (*landed)(int ms))
{
	if (g_last || g_clear || !capsay_on()) return;
	if (!landed(LAND_MS) || ++g_without < FRAMES) return;
	g_clear = capsay_clear();
	if (g_clear) g_waits = false;
}
