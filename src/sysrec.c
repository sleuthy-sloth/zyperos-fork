/* SPDX-License-Identifier: GPL-3.0-only */
/* See sysrec.h. zyrec's end of what is said is src/zyrec/ctl.h. */
#include "sysrec.h"
#include "capshare.h"
#include "design.h"
#include "spawn.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define START_MS 5000               /* a program that never came to its door */
/* When sysrec_fewer says it: after the pill's words, one thing at a time, and
 * for as long as whoever looks a few times a second cannot miss */
#define FEWER_FROM (DS_MS_HOLD_REC_WORDS + DS_MS_QUICK)
#define FEWER_TO   (FEWER_FROM + 4000)

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0              /* macOS: SO_NOSIGPIPE on the socket */
#endif

static const char *g_capture = CAP_SOCK, *g_door = SYSREC_DOOR;
static int     g_fd = -1;
static bool    g_told;              /* its REC line is read */
static bool    g_half;              /* its HALF line, or its REC line's word */
static bool    g_fewer;             /* sysrec_fewer said it */
static bool    g_hidden;            /* its last HIDDEN line, or its REC line's word */
static bool    g_stop;              /* asked for before it was there to hear it */
static int64_t g_began;             /* on this clock, ms */
static int64_t g_asked;             /* when it was started from here, 0 for not */
static char    g_path[1100];
static bool    g_watch;             /* the last word is another's to take */

void sysrec_at(const char *capture, const char *door)
{
	g_capture = capture;
	g_door = door;
}

void sysrec_watch(void) { g_watch = true; }

static int64_t now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000ll + t.tv_nsec / 1000000;
}

static void shut(void)
{
	if (g_fd >= 0) close(g_fd);
	g_fd = -1;
	g_told = g_stop = g_half = g_fewer = g_hidden = false;
	g_asked = 0;
}

static bool join(void)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	int fd;

	if (strlen(g_door) >= sizeof a.sun_path) return false;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", g_door);
	if ((fd = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return false;
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, O_NONBLOCK);
#ifdef SO_NOSIGPIPE
	setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &(int){ 1 }, sizeof(int));
#endif
	if (connect(fd, (struct sockaddr *)&a, sizeof a) != 0) {
		close(fd);
		return false;
	}
	g_fd = fd;
	g_told = false;
	return true;
}

/* `key`'s value in a line of tabs, up to the next one */
static bool value(const char *line, const char *key, char *to, size_t n)
{
	const size_t k = strlen(key);
	const char *s = line;

	while ((s = strchr(s, '\t'))) {
		if (!strncmp(++s, key, k) && s[k] == '=') {
			snprintf(to, n, "%.*s", (int)strcspn(s + k + 1, "\t\n"), s + k + 1);
			return true;
		}
	}
	return false;
}

/* The last word of the one that is over, which is taken: false for none */
static bool last(sysrec *r)
{
	char p[128], line[2048] = "", v[32] = "";
	FILE *f;

	snprintf(p, sizeof p, "%s.last", g_door);
	if (!(f = fopen(p, "r"))) return false;
	(void)!fgets(line, sizeof line, f);
	fclose(f);
	if (!g_watch) unlink(p);
	r->saved = !strncmp(line, "SAVED", 5);
	r->full = value(line, "full", v, sizeof v) && !strcmp(v, "1");
	r->big = value(line, "big", v, sizeof v) && !strcmp(v, "1");
	r->ms = value(line, "ms", v, sizeof v) ? strtol(v, NULL, 10) : 0;
	value(line, "path", r->path, sizeof r->path);
	value(line, "why", r->why, sizeof r->why);
	return true;
}

bool sysrec_start(const char *programs, const char *file, int fps)
{
	char cap[1100], rec[1100], rate[12];
	char *cv[] = { cap, "--sock", (char *)(uintptr_t)g_capture, NULL };
	char *rv[] = { rec, "--capture", (char *)(uintptr_t)g_capture, "--out", (char *)(uintptr_t)file, "--fps", rate,
	               "--ctl", (char *)(uintptr_t)g_door, NULL };
	sysrec r = { 0 };

	if (g_asked || g_fd >= 0) return false;
	if (join()) return false;
	last(&r);                   /* an old one's, that nobody asked for */
	snprintf(cap, sizeof cap, "%s/zycap", programs);
	snprintf(rec, sizeof rec, "%s/zyrec", programs);
	snprintf(rate, sizeof rate, "%d", fps);
	/* One that runs for another reader is used, and this one then goes by
	 * itself */
	if (spawn_detached(cv, NULL, NULL) < 0 || spawn_detached(rv, NULL, NULL) < 0) {
		fprintf(stderr, "sysrec: %s: %s\n", rec, strerror(errno));
		return false;
	}
	g_asked = now_ms();
	snprintf(g_path, sizeof g_path, "%s", file);
	return true;
}

void sysrec_look(sysrec *r)
{
	const int64_t now = now_ms();
	char b[1400];

	memset(r, 0, sizeof *r);
	if (g_fd < 0 && !join()) {
		/* Over before it was heard of here, or not at its door yet */
		if (last(r)) {
			r->state = SYSREC_ENDED;
			shut();
		} else if (g_asked && now - g_asked > START_MS) {
			r->state = SYSREC_ENDED;
			snprintf(r->path, sizeof r->path, "%s", g_path);
			snprintf(r->why, sizeof r->why, "it did not start");
			shut();
		} else if (g_asked) {
			r->state = SYSREC_ON;
			snprintf(r->path, sizeof r->path, "%s", g_path);
		}
		return;
	}
	for (;;) {
		const ssize_t k = recv(g_fd, b, sizeof b - 1, 0);

		if (k < 0 && errno == EINTR) continue;
		if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
		if (k <= 0) {
			/* Its last word was there before it went */
			r->state = SYSREC_ENDED;
			if (!last(r)) {
				r->cut = true;
				snprintf(r->path, sizeof r->path, "%s", g_path);
			}
			shut();
			return;
		}
		b[k] = '\0';
		/* One read can have two of its lines */
		if (!strncmp(b, "HALF\n", 5) || strstr(b, "\nHALF\n")) g_half = true;
		if (!g_told && !strncmp(b, "REC\t", 4)) {
			char v[32] = "";

			value(b, "ms", v, sizeof v);
			value(b, "path", g_path, sizeof g_path);
			g_began = now - strtol(v, NULL, 10);
			if (value(b, "half", v, sizeof v) && !strcmp(v, "1")) g_half = true;
			g_told = true;
			if (value(b, "hidden", v, sizeof v)) g_hidden = !strcmp(v, "1");
			if (g_stop) sysrec_stop();
		}
		for (const char *p = b; p; p = (p = strchr(p, '\n')) ? p + 1 : NULL)
			if (!strncmp(p, "HIDDEN\t", 7)) g_hidden = p[7] == '1';
	}
	r->state = SYSREC_ON;
	r->half = g_half;
	r->hidden = g_hidden;
	r->ms = g_told ? (long)(now - g_began) : 0;
	snprintf(r->path, sizeof r->path, "%s", g_path);
}

bool sysrec_fewer(const sysrec *r, long ms)
{
	if (g_fewer || r->state != SYSREC_ON || !r->half || ms < FEWER_FROM || ms >= FEWER_TO) return false;
	return g_fewer = true;
}

void sysrec_stop(void)
{
	g_stop = true;
	if (g_fd >= 0) (void)!send(g_fd, "STOP\n", 5, MSG_NOSIGNAL);
}
