/* SPDX-License-Identifier: GPL-3.0-only */
/* What a program that draws says to the capture (src/capsay.h) */
#include "capsay.h"
#include "capshare.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0          /* macOS: SO_NOSIGPIPE on the socket */
#endif

static const char *g_sock = CAP_SOCK;
static int      g_fd = -1;
static uint32_t g_said;         /* the last one sent */
static unsigned g_owed;         /* sent and not answered yet, in their order */
static bool     g_told;         /* why it could not be joined, once in the log */

void capsay_at(const char *sock) { g_sock = sock; }

bool capsay_on(void) { return g_fd >= 0; }

void capsay_close(void)
{
	if (g_fd >= 0) close(g_fd);
	g_fd = -1;
	g_said = 0;
	g_owed = 0;
}

static void gone(const char *why)
{
	if (!g_told) fprintf(stderr, "capture: gone (%s)\n", why);
	capsay_close();
}

static long now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

/* One message into `buf`, waited for until `until`: its length, 0 for none in
 * time, -1 when the capture is gone */
static int message(void *buf, size_t n, long until)
{
	for (;;) {
		const long left = until - now_ms();
		struct pollfd p = { .fd = g_fd, .events = POLLIN };
		ssize_t got = recv(g_fd, buf, n, MSG_DONTWAIT);

		if (got > 0) return (int)got;
		if (got == 0) { gone("closed"); return -1; }
		if (errno == EINTR) continue;
		if (errno != EAGAIN && errno != EWOULDBLOCK) { gone(strerror(errno)); return -1; }
		if (left <= 0) return 0;
		if (poll(&p, 1, (int)left) < 0 && errno != EINTR) { gone(strerror(errno)); return -1; }
	}
}

/* Sent whole or not at all, never waited on */
static bool say(uint32_t what)
{
	const cap_say m = { what };

	if (send(g_fd, &m, sizeof m, MSG_DONTWAIT | MSG_NOSIGNAL) == (ssize_t)sizeof m) {
		g_said = what;
		g_owed++;
		return true;
	}
	if (errno != EAGAIN && errno != EWOULDBLOCK && errno != ENOBUFS && errno != EINTR) gone(strerror(errno));
	return false;
}

bool capsay_take(int fd, const char *name)
{
	cap_hello h = { .magic = CAP_MAGIC, .version = CAP_VERSION, .role = CAP_SCREEN };
	cap_welcome w;
	int got;

	capsay_close();
	if (fd < 0) return false;
	g_fd = fd;
	fcntl(fd, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
	setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &(int){ 1 }, sizeof(int));
#endif
	snprintf(h.name, sizeof h.name, "%s", name ? name : "");
	if (send(fd, &h, sizeof h, MSG_DONTWAIT | MSG_NOSIGNAL) != (ssize_t)sizeof h) {
		gone("did not take the hello");
		g_told = true;
		return false;
	}
	got = message(&w, sizeof w, now_ms() + CAPSAY_WAIT_MS);
	if (got < 0) { g_told = true; return false; }
	if (got != (int)sizeof w || w.magic != CAP_MAGIC || w.version != CAP_VERSION || !w.ok) {
		gone(got ? "another version, or refused" : "no welcome");
		g_told = true;
		return false;
	}
	g_told = false;
	return true;
}

bool capsay_open(const char *name)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	const int fd = socket(AF_UNIX, CAP_SOCK_KIND, 0);

	if (fd < 0) return false;
	/* A capture too busy to take one more fails this, and is not waited on */
	fcntl(fd, F_SETFL, O_NONBLOCK);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", g_sock);
	if (connect(fd, (const struct sockaddr *)&a, sizeof a) != 0) {
		/* No capture: no socket, or the one of a capture that ended */
		if (errno != ENOENT && errno != ECONNREFUSED && !g_told) {
			fprintf(stderr, "capture: %s: %s\n", g_sock, strerror(errno));
			g_told = true;
		}
		close(fd);
		return false;
	}
	return capsay_take(fd, name);
}

/* One answer: 1 for one read, 0 for none by `until`, -1 when it is gone */
static int answer(long until)
{
	cap_say m;
	const int got = message(&m, sizeof m, until);

	if (got <= 0) return got;
	if (got == (int)sizeof m && (m.say == CAP_HIDE || m.say == CAP_CLEAR) && g_owed) g_owed--;
	return 1;
}

void capsay_look(void)
{
	const long now = g_fd >= 0 ? now_ms() : 0;

	while (g_fd >= 0 && answer(now) > 0) { }
}

/* The answers come in the order the words were said, each the same word, so
 * the last hide is answered once nothing is owed */
capsay_said capsay_hide(int ms)
{
	const long until = now_ms() + ms;

	if (g_fd < 0) return CAPSAY_GONE;
	if (g_said != CAP_HIDE && !say(CAP_HIDE)) return g_fd < 0 ? CAPSAY_GONE : CAPSAY_WAITS;
	while (g_owed) {
		const int got = answer(until);

		if (got < 0) return CAPSAY_GONE;
		if (!got) return CAPSAY_WAITS;
	}
	return CAPSAY_HIDDEN;
}

bool capsay_clear(void)
{
	return g_fd >= 0 && (g_said == CAP_CLEAR || say(CAP_CLEAR));
}
