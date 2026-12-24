/* SPDX-License-Identifier: GPL-3.0-only */
/* See capjoin.h. */
#include "capjoin.h"

#include "app.h"
#include "capsay.h"
#include "capshare.h"
#include "platform.h"
#include "private.h"

#define ASK_MS 250

static char   g_sock[108];
static bool   g_on;
static Uint32 g_due;

/* True as it joined */
static bool look(void)
{
	const Uint32 now = plat_now_ms();

	if (g_on) {
		g_on = private_on();
		if (!g_on) redraw_now();        /* a frame that waited for an answer need not */
		return false;
	}
	if (g_due && (Sint32)(now - g_due) < 0) return false;
	g_due = now + ASK_MS ? now + ASK_MS : 1;
	if (!g_sock[0]) {
		snprintf(g_sock, sizeof g_sock, "%s", plat_flag(CAP_SOCK));
		capsay_at(g_sock);
	}
	g_on = private_begin("launcher");
	return g_on;
}

void capjoin_poll(void)
{
	/* Its first frames are what tells the capture it may look */
	if (look()) redraw_now();
}

bool capjoin_behind(void)
{
	const bool joined = look();

	if (g_on) private_away();
	return joined;
}
