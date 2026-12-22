/* SPDX-License-Identifier: GPL-3.0-only */
/* Immich's server on this network. See src/immichfind.h. */
#include "immichfind.h"

#include "immich.h"
#include "monoclock.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#define NETS 2

/* One address being asked */
typedef struct {
	unsigned ip;
	int fd;                /* -1: not asked yet, or done with */
	bool asked, said;      /* the connect was begun; the GET went out */
	char in[1024];         /* its answer so far, a little: Immich's is short */
	int n;
} ask;

static void done(ask *a)
{
	if (a->fd >= 0) close(a->fd);
	a->fd = -1;
}

static void begin(ask *a, int port)
{
	struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons((unsigned short)port), .sin_addr.s_addr = htonl(a->ip) };

	a->asked = true;
	if ((a->fd = socket(AF_INET, SOCK_STREAM, 0)) < 0) return;
	fcntl(a->fd, F_SETFD, FD_CLOEXEC);
	fcntl(a->fd, F_SETFL, O_NONBLOCK);
	if (connect(a->fd, (struct sockaddr *)&to, sizeof to) != 0 && errno != EINPROGRESS) done(a);
}

/* The body of a whole answer that is Immich's greeting */
static bool greets(const ask *a)
{
	const char *body = strstr(a->in, "\r\n\r\n");

	return !strncmp(a->in, "HTTP/1.", 7) && !strncmp(a->in + 8, " 200", 4) && body && (body = strchr(body, '{')) &&
	       imm_ping_read(body, a->n - (long)(body - a->in));
}

/* It can be written to, or read from: the GET, then the answer. True when
 * it is Immich. */
static bool step(ask *a, int port)
{
	char q[200], ip[INET_ADDRSTRLEN];
	struct in_addr in = { .s_addr = htonl(a->ip) };
	ssize_t r;
	int n;

	if (!a->said) {
		int err = 0;
		socklen_t l = sizeof err;

		if (getsockopt(a->fd, SOL_SOCKET, SO_ERROR, &err, &l) != 0 || err) { done(a); return false; }
		inet_ntop(AF_INET, &in, ip, sizeof ip);
		n = snprintf(q, sizeof q, "GET /api/server/ping HTTP/1.1\r\nHost: %s:%d\r\nAccept: application/json\r\nConnection: close\r\n\r\n", ip, port);
		if (send(a->fd, q, (size_t)n, MSG_NOSIGNAL) != n) { done(a); return false; }
		a->said = true;
		return false;
	}
	r = recv(a->fd, a->in + a->n, sizeof a->in - 1 - (size_t)a->n, 0);
	if (r < 0 && (errno == EAGAIN || errno == EINTR)) return false;
	if (r > 0) a->n += (int)r;
	a->in[a->n] = '\0';
	if (greets(a)) { done(a); return true; }
	if (r <= 0 || a->n >= (int)sizeof a->in - 1) done(a);
	return false;
}

int immf_look(const unsigned *own, int nown, int port, unsigned *out, int max,
              bool (*stop)(void *ctx), void *ctx)
{
	ask *a = calloc(NETS * 254, sizeof *a);
	struct pollfd *p = calloc(NETS * 254, sizeof *p);
	int *who = calloc(NETS * 254, sizeof *who);
	int n = 0, found = 0, next = 0;
	long t0 = now_ms(), wave = 0;

	if (!a || !p || !who) goto out;
	for (int k = 0; k < nown && n < NETS * 254; k++) {
		bool twice = false;

		for (int j = 0; j < k; j++) twice |= own[j] >> 8 == own[k] >> 8;
		if (twice) continue;
		for (unsigned h = 1; h <= 254; h++) {
			a[n].ip = (own[k] & 0xffffff00u) | h;
			a[n].fd = -1;
			/* The handheld itself runs none */
			if (a[n].ip != own[k]) n++;
		}
	}
	while (now_ms() - t0 < IMMF_MS && !(stop && stop(ctx))) {
		int np = 0;

		if (next < n && now_ms() - t0 >= wave) {
			for (int k = 0; k < IMMF_WAVE && next < n; k++) begin(&a[next++], port);
			wave += IMMF_WAVE_MS;
		}
		for (int i = 0; i < next; i++)
			if (a[i].fd >= 0) {
				p[np] = (struct pollfd){ .fd = a[i].fd, .events = a[i].said ? POLLIN : POLLOUT };
				who[np++] = i;
			}
		if (!np && next >= n) break;
		if (poll(p, (nfds_t)np, next < n ? 20 : 100) <= 0) continue;
		for (int k = 0; k < np; k++)
			if (p[k].revents && step(&a[who[k]], port) && found < max) out[found++] = a[who[k]].ip;
	}
	for (int i = 0; i < n; i++) done(&a[i]);
out:
	free(a);
	free(p);
	free(who);
	return found;
}
