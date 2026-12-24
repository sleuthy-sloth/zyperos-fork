/* SPDX-License-Identifier: GPL-3.0-only */
/* See sysrec_screen.h. */
#include "sysrec_screen.h"

#include "album.h"
#include "app.h"
#include "capshare.h"
#include "i18n.h"
#include "menukeys_screen.h"
#include "platform.h"
#include "record.h"
#include "recsign.h"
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
long sysrec_ms(void) { return sysrec_runs() ? g_now.ms : 0; }

/* "Screenshots/ZyperOS/ZyperOS 2026-12-26 20.04.31.mp4", its folder made; a
 * game's, by its `base` */
static bool file_name(const char *base, char *to, size_t n)
{
	const char *slash = base ? strrchr(base, '/') : NULL;
	char dir[1024], name[400];
	time_t t = time(NULL);
	struct tm tm;
	size_t k;
	long when;

	localtime_r(&t, &tm);
	when = shot_secs(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec);
	if (when < 0 || !shot_file_name(slash ? slash + 1 : SHOT_LAUNCHER_DIR, when, name, sizeof name)) return false;
	if (slash) {
		if ((size_t)snprintf(dir, sizeof dir, "%.*s", (int)(slash - base), base) >= sizeof dir || !mk_dirs(dir)) return false;
	} else if (!mk_shot_dir(dir, sizeof dir)) {
		return false;
	}
	/* A recording's is a shot's, but for its end (shot_parse) */
	k = strlen(name);
	memcpy(name + k - 3, "mp4", 3);
	return (size_t)snprintf(to, n, "%s/%s", dir, name) < n;
}

/* On the screen that is up, or over the game that has it */
static void say(bool over, bool deny, const char *head, const char *body, const char *picture)
{
	if (!over) {
		if (deny) uisound_play(DS_SOUND_DENY);
		mk_note(head, body, picture);
	} else if (picture) {
		popup_picture(head, body, picture);
	} else {
		popup_say(head, body);
	}
}

static void failed(bool over, const char *path)
{
	const char *base = path ? strrchr(path, '/') : NULL;
	char name[256];
	size_t k;

	snprintf(name, sizeof name, "%s", base ? base + 1 : "");
	k = strlen(name);
	if (k > SHOT_TAIL_LEN) name[k - SHOT_TAIL_LEN] = '\0';
	say(over, true, T(S_HOTKEYS_REC_FAILED), name, NULL);
}

static void held(bool over, const char *base)
{
	char path[1100];

	if (!sysrec_can()) return;
	if (sysrec_runs()) {
		fprintf(stderr, "sysrec: held again: it ends\n");
		sysrec_stop();
		return;
	}
	if (!file_name(base, path, sizeof path) || !sysrec_start(P_ROOT, path, FPS)) {
		failed(over, NULL);
		return;
	}
	fprintf(stderr, "sysrec: %s\n", path);
	g_now.state = SYSREC_ON;
	g_due = 0;
}

void sysrec_held(void) { held(false, NULL); }
void sysrec_held_over(const char *base) { held(true, base); }

void sysrec_off(void)
{
	if (sysrec_runs()) sysrec_stop();
}

static void poll(bool over)
{
	const Uint32 now = plat_now_ms();

	if (!sysrec_can() || (g_due && (Sint32)(now - g_due) < 0)) return;
	g_due = now + LOOK_MS ? now + LOOK_MS : 1;
	sysrec_look(&g_now);
	/* On the pill, which the video has not: Diatom has it here, recsign on a
	 * screen of the launcher's */
	if (over && sysrec_fewer(&g_now, g_now.ms)) record_half_over();
	if (g_now.state != SYSREC_ENDED) return;
	fprintf(stderr, "sysrec: %s: %s, %ld ms%s%s%s\n", g_now.path, g_now.saved ? "saved" : g_now.cut ? "cut short" : "not saved", g_now.ms,
	        g_now.big ? ", its file at 4 GB" : g_now.full ? ", the card is full" : "", g_now.why[0] ? ": " : "", g_now.why);
	if (g_now.saved) {
		say(over, false, T(S_HOTKEYS_REC_SAVED), g_now.big ? T(S_HOTKEYS_REC_BIG) : g_now.full ? T(S_HOTKEYS_REC_FULL) : NULL, g_now.path);
		shots_taken();
	} else if (g_now.cut) {
		/* Album finds what there is of it, makes it whole and lists it, and
		 * the home says so (sysrec_kept) */
		shots_taken();
	} else if (g_now.full) {
		say(over, true, T(S_HOTKEYS_REC_FAILED), T(S_HOTKEYS_REC_FULL), NULL);
	} else {
		failed(over, g_now.path);
	}
	if (!over) redraw_now();
}

void sysrec_kept(void)
{
	char rel[600], path[1100], game[256];
	const char *base;
	long when;

	if (!alb_kept(rel, sizeof rel)) return;
	base = strrchr(rel, '/');
	if (!shot_parse(base ? base + 1 : rel, game, sizeof game, &when)) return;
	snprintf(path, sizeof path, "%s/%s", P_CARD, rel);
	fprintf(stderr, "sysrec: %s: cut short, and made whole\n", path);
	mk_note_long(T(S_HOTKEYS_REC_KEPT), game, path);
}

void sysrec_poll(void)
{
	poll(false);
	/* The pill at every poll: its dot and its words move between two looks */
	if (sysrec_can()) recsign_tick(&g_now);
}
void sysrec_poll_over(void) { poll(true); }
