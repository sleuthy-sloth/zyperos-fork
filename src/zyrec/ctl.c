/* SPDX-License-Identifier: GPL-3.0-only */
/* See ctl.h. */
#include "ctl.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

static void own(int fd)
{
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

bool ctl_open(ctl *c, const char *path)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	char last[sizeof c->path + 8];
	int probe, r;

	memset(c, 0, sizeof *c);
	c->door = -1;
	if (strlen(path) + 6 > sizeof c->path || strlen(path) >= sizeof a.sun_path) return false;
	snprintf(c->path, sizeof c->path, "%s", path);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	if ((probe = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return false;
	r = connect(probe, (struct sockaddr *)&a, sizeof a);
	close(probe);
	if (r == 0) return false;
	unlink(path);
	snprintf(last, sizeof last, "%s.last", path);
	unlink(last);
	if ((c->door = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) return false;
	own(c->door);
	if (bind(c->door, (struct sockaddr *)&a, sizeof a) != 0 || chmod(path, 0600) != 0 || listen(c->door, 4) != 0) {
		close(c->door);
		c->door = -1;
		return false;
	}
	return true;
}

int ctl_wait(const ctl *c, struct pollfd *p)
{
	if (c->door < 0) return 0;
	p[0] = (struct pollfd){ c->door, POLLIN, 0 };
	for (int i = 0; i < c->n; i++) p[i + 1] = (struct pollfd){ c->fd[i], POLLIN, 0 };
	return c->n + 1;
}

/* A line whole or not at all: none of these is ever longer than a socket's room */
static bool tell(int fd, const char *line)
{
	char b[1400];
	const int n = snprintf(b, sizeof b, "%s\n", line);

	return n > 0 && n < (int)sizeof b && send(fd, b, (size_t)n, 0) == n;
}

static void drop(ctl *c, int i)
{
	close(c->fd[i]);
	c->fd[i] = c->fd[--c->n];
}

bool ctl_turn(ctl *c, const char *hello)
{
	bool stop = false;
	char b[64];
	int fd;

	if (c->door < 0) return false;
	for (int i = c->n - 1; i >= 0; i--) {
		const ssize_t k = recv(c->fd[i], b, sizeof b - 1, 0);

		if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR)) continue;
		if (k <= 0) {
			drop(c, i);
			continue;
		}
		b[k] = '\0';
		stop |= strstr(b, "STOP") != NULL;
	}
	while ((fd = accept(c->door, NULL, NULL)) >= 0) {
		own(fd);
		if (c->n < CTL_MOST && tell(fd, hello)) c->fd[c->n++] = fd;
		else close(fd);
	}
	return stop;
}

void ctl_say(ctl *c, const char *line)
{
	for (int i = c->n - 1; i >= 0; i--)
		if (!tell(c->fd[i], line)) drop(c, i);
}

void ctl_close(ctl *c, const char *last)
{
	char p[sizeof c->path + 8], q[sizeof c->path + 8];
	FILE *f;

	if (c->door < 0) return;
	/* The word is there before the door is gone: who finds no door reads it */
	snprintf(p, sizeof p, "%s.last", c->path);
	snprintf(q, sizeof q, "%s.new", c->path);
	if (last && (f = fopen(q, "w"))) {
		fprintf(f, "%s\n", last);
		if (fclose(f) == 0) rename(q, p);
	}
	unlink(c->path);
	close(c->door);
	while (c->n) drop(c, 0);
	c->door = -1;
}
