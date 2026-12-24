/* SPDX-License-Identifier: GPL-3.0-only */
/* See sysrec_screen.h. */
#include "sysrec_screen.h"

#include "app.h"
#include "capshare.h"
#include "i18n.h"
#include "menukeys_screen.h"
#include "platform.h"
#include "shotname.h"
#include "shots_screen.h"
#include "sysrec.h"
#include "uisound.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define LOOK_MS 250
/* What is asked for; zycap takes fewer where the GPU is full (src/zycap/pace.h) */
#define FPS     30

static sysrec g_now;
static Uint32 g_due;

bool sysrec_can(void)
{
	static int can = -1;
	static char sock[108], door[108];
	char cap[512], rec[512];

	if (can < 0) {
		snprintf(cap, sizeof cap, "%s/zycap", P_ROOT);
		snprintf(rec, sizeof rec, "%s/zyrec", P_ROOT);
		can = access(cap, X_OK) == 0 && access(rec, X_OK) == 0;
		snprintf(sock, sizeof sock, "%s", plat_flag(CAP_SOCK));
		snprintf(door, sizeof door, "%s", plat_flag(SYSREC_DOOR));
		sysrec_at(sock, door);
	}
	return can;
}

bool sysrec_runs(void) { return g_now.state == SYSREC_ON; }

/* "Screenshots/ZyperOS/ZyperOS 2026-12-26 20.04.31.mp4", its folder made */
static bool file_name(char *to, size_t n)
{
	char dir[512], name[128];
	time_t t = time(NULL);
	struct tm tm;
	size_t k;
	long when;

	localtime_r(&t, &tm);
	when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	if (when < 0 || !shot_file_name(SHOT_LAUNCHER_DIR, when, name, sizeof name) || !mk_shot_dir(dir, sizeof dir)) return false;
	/* A recording's is a shot's, but for its end (shot_parse) */
	k = strlen(name);
	memcpy(name + k - 3, "mp4", 3);
	return (size_t)snprintf(to, n, "%s/%s", dir, name) < n;
}

static void failed(const char *path)
{
	const char *base = path ? strrchr(path, '/') : NULL;
	char name[256];
	size_t k;

	snprintf(name, sizeof name, "%s", base ? base + 1 : "");
	k = strlen(name);
	if (k > SHOT_TAIL_LEN) name[k - SHOT_TAIL_LEN] = '\0';
	uisound_play(DS_SOUND_DENY);
	mk_note(T(S_HOTKEYS_REC_FAILED), name, NULL);
}

void sysrec_held(void)
{
	char path[700];

	if (!sysrec_can()) return;
	if (sysrec_runs()) {
		fprintf(stderr, "sysrec: held again: it ends\n");
		sysrec_stop();
		return;
	}
	if (!file_name(path, sizeof path) || !sysrec_start(P_ROOT, path, FPS)) {
		failed(NULL);
		return;
	}
	fprintf(stderr, "sysrec: %s\n", path);
	g_now.state = SYSREC_ON;
	g_due = 0;
}

void sysrec_off(void)
{
	if (sysrec_runs()) sysrec_stop();
}

void sysrec_poll(void)
{
	const Uint32 now = plat_now_ms();

	if (!sysrec_can() || (g_due && (Sint32)(now - g_due) < 0)) return;
	g_due = now + LOOK_MS ? now + LOOK_MS : 1;
	sysrec_look(&g_now);
	if (g_now.state != SYSREC_ENDED) return;
	fprintf(stderr, "sysrec: %s: %s, %ld ms%s%s%s\n", g_now.path, g_now.saved ? "saved" : g_now.cut ? "cut short" : "not saved", g_now.ms,
	        g_now.big ? ", its file at 4 GB" : g_now.full ? ", the card is full" : "", g_now.why[0] ? ": " : "", g_now.why);
	if (g_now.saved) {
		mk_note(T(S_HOTKEYS_REC_SAVED), g_now.big ? T(S_HOTKEYS_REC_BIG) : g_now.full ? T(S_HOTKEYS_REC_FULL) : NULL, g_now.path);
		shots_taken();
	} else if (g_now.cut) {
		/* Album finds what there is of it, makes it whole and lists it */
		shots_taken();
	} else if (g_now.full) {
		uisound_play(DS_SOUND_DENY);
		mk_note(T(S_HOTKEYS_REC_FAILED), T(S_HOTKEYS_REC_FULL), NULL);
	} else {
		failed(g_now.path);
	}
	redraw_now();
}
