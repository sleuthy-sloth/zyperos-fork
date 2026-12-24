/* SPDX-License-Identifier: GPL-3.0-only */
/* See serve.h. */
#include "serve.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0           /* SIGPIPE is ignored (zycap.c) */
#endif

static void own(int fd)
{
	fcntl(fd, F_SETFD, FD_CLOEXEC);
	fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
}

bool serve_open(serve *s, const char *path, int ro)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	char dir[sizeof s->path], *slash;
	int probe, r;

	memset(s, 0, sizeof *s);
	s->ro = ro;
	s->door = -1;
	if (strlen(path) >= sizeof a.sun_path || strlen(path) >= sizeof s->path) return false;
	snprintf(s->path, sizeof s->path, "%s", path);
	snprintf(a.sun_path, sizeof a.sun_path, "%s", path);
	snprintf(dir, sizeof dir, "%s", path);
	if ((slash = strrchr(dir, '/')) && slash != dir) {
		*slash = '\0';
		mkdir(dir, 0755);
	}
	/* One that answers is a capture that runs; one that does not was left by
	 * a crash, and makes way */
	if ((probe = socket(AF_UNIX, CAP_SOCK_KIND, 0)) < 0) return false;
	r = connect(probe, (struct sockaddr *)&a, sizeof a);
	close(probe);
	if (r == 0) return false;
	unlink(path);
	if ((s->door = socket(AF_UNIX, CAP_SOCK_KIND, 0)) < 0) return false;
	own(s->door);
	if (bind(s->door, (struct sockaddr *)&a, sizeof a) != 0 || chmod(path, 0600) != 0 || listen(s->door, 8) != 0) {
		close(s->door);
		s->door = -1;
		return false;
	}
	return true;
}

static void drop(serve *s, int i)
{
	close(s->p[i].fd);
	s->p[i] = s->p[--s->n];
}

void serve_close(serve *s)
{
	while (s->n) drop(s, 0);
	if (s->door < 0) return;
	close(s->door);
	unlink(s->path);
	s->door = -1;
}

int serve_readers(const serve *s)
{
	int n = 0;

	for (int i = 0; i < s->n; i++) n += s->p[i].role == CAP_READER;
	return n;
}

uint32_t serve_fps(const serve *s)
{
	uint32_t most = 0;

	for (int i = 0; i < s->n; i++)
		if (s->p[i].role == CAP_READER && s->p[i].fps > most) most = s->p[i].fps;
	return most;
}

uint32_t serve_size(const serve *s)
{
	bool any = false;

	for (int i = 0; i < s->n; i++) {
		if (s->p[i].role != CAP_READER) continue;
		if (s->p[i].size != CAP_HALF) return CAP_WHOLE;
		any = true;
	}
	return any ? CAP_HALF : CAP_WHOLE;
}

bool serve_hidden(const serve *s)
{
	bool clear = false;

	if (s->show) return false;
	for (int i = 0; i < s->n; i++) {
		if (s->p[i].role != CAP_SCREEN) continue;
		if (!s->p[i].clear) return true;
		clear = true;
	}
	return !clear;
}

static uint32_t rate(uint32_t fps) { return fps < 1 ? 1 : fps > 60 ? 60 : fps; }

/* One message of a peer's; false for one that is gone or talks nonsense. *said
 * where a reader's or a screen's word waits for its answer. */
static bool hear(serve_peer *p, bool *said, bool *more)
{
	union { cap_hello hello; cap_want want; cap_say say; } m;
	const size_t n = !p->role ? sizeof m.hello : p->role == CAP_READER ? sizeof m.want : sizeof m.say;
	ssize_t got;

	*more = false;
	/* The rest at the next turn, once these are answered */
	if (p->owes == (int)sizeof p->owed) return true;
	got = recv(p->fd, &m, n, 0);
	if (got < 0) return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
	if (got != (ssize_t)n) return false;
	*more = true;
	if (!p->role) {
		if (m.hello.magic != CAP_MAGIC || m.hello.version != CAP_VERSION ||
		    (m.hello.role != CAP_READER && m.hello.role != CAP_SCREEN))
			return false;
		p->role = m.hello.role;
		p->fps = rate(m.hello.fps);
		p->size = m.hello.size == CAP_HALF ? CAP_HALF : CAP_WHOLE;
		memcpy(p->name, m.hello.name, sizeof m.hello.name);
		p->name[sizeof p->name - 1] = '\0';
		fprintf(stderr, "zycap: %s %s\n", p->role == CAP_READER ? "reader" : "screen", p->name);
		p->asked = *said = true;
	} else if (p->role == CAP_READER) {
		p->fps = rate(m.want.fps);
		p->size = m.want.size == CAP_HALF ? CAP_HALF : CAP_WHOLE;
		p->asked = *said = true;
	} else {
		p->clear = m.say.say == CAP_CLEAR;
		p->owed[p->owes++] = p->clear ? CAP_CLEAR : CAP_HIDE;
		*said = true;
	}
	return true;
}

bool serve_turn(serve *s, int ms)
{
	struct pollfd f[SERVE_PEERS + 1];
	bool said = false;
	const int n = s->n;

	f[0] = (struct pollfd){ s->door, POLLIN, 0 };
	for (int i = 0; i < n; i++) f[i + 1] = (struct pollfd){ s->p[i].fd, POLLIN, 0 };
	if (poll(f, (nfds_t)n + 1, ms) <= 0) return false;
	for (int i = n - 1; i >= 0; i--) {
		bool more = true;

		if (!f[i + 1].revents) continue;
		while (more)
			if (!hear(&s->p[i], &said, &more)) {
				fprintf(stderr, "zycap: %s is gone\n", s->p[i].name[0] ? s->p[i].name : "a caller");
				drop(s, i);
				break;
			}
	}
	if (f[0].revents) {
		const int fd = accept(s->door, NULL, NULL);

		if (fd >= 0 && s->n < SERVE_PEERS) {
			own(fd);
			s->p[s->n++] = (serve_peer){ .fd = fd };
		} else if (fd >= 0) close(fd);
	}
	return said;
}

/* The welcome, a reader's with the memory's descriptor */
static void welcome(serve *s, serve_peer *p, uint32_t fps, uint32_t size)
{
	cap_welcome w = { CAP_MAGIC, CAP_VERSION, 1, fps, size };
	union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr h; } c;
	struct iovec v = { &w, sizeof w };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1 };

	if (p->role == CAP_READER) {
		struct cmsghdr *h;

		memset(&c, 0, sizeof c);
		m.msg_control = c.b;
		m.msg_controllen = sizeof c.b;
		h = CMSG_FIRSTHDR(&m);
		h->cmsg_level = SOL_SOCKET;
		h->cmsg_type = SCM_RIGHTS;
		h->cmsg_len = CMSG_LEN(sizeof(int));
		memcpy(CMSG_DATA(h), &s->ro, sizeof(int));
	}
	(void)!sendmsg(p->fd, &m, MSG_NOSIGNAL);   /* one that went is seen at the next turn */
}

void serve_answer(serve *s, uint32_t fps, uint32_t size)
{
	for (int i = 0; i < s->n; i++) {
		serve_peer *p = &s->p[i];

		if (p->asked && !p->met) {
			welcome(s, p, fps, size);
			p->met = true;
		} else if (p->asked) {
			const cap_note a = { CAP_CHANGED, fps, size };

			(void)!send(p->fd, &a, sizeof a, MSG_NOSIGNAL);
		}
		p->asked = false;
		for (int k = 0; k < p->owes; k++) {
			const cap_say a = { p->owed[k] };

			(void)!send(p->fd, &a, sizeof a, MSG_NOSIGNAL);
		}
		p->owes = 0;
	}
}

void serve_note(serve *s, uint32_t what, uint32_t fps, uint32_t size)
{
	const cap_note a = { what, fps, size };

	for (int i = 0; i < s->n; i++)
		if (s->p[i].met && s->p[i].role == CAP_READER) (void)!send(s->p[i].fd, &a, sizeof a, MSG_NOSIGNAL);
}
