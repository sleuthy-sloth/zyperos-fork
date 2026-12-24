/* SPDX-License-Identifier: GPL-3.0-only */
/* See capture.h. */
#include "capture.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>

#define PIECE   4096                  /* frames of sound at a time */
#define JOIN_MS 3000                  /* for a capture that is starting */

struct capture {
	int         fd;
	const void *base;
	uint8_t    *px[2];                /* the last picture given, and room for the next */
	size_t      cap[2];
	int         last;
	uint64_t    have;
	int64_t     at;
	int16_t     pcm[2 * PIECE];
};

static int64_t now_ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1000000000ll + t.tv_nsec;
}

static int join(const char *sock)
{
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	const int64_t until = now_ns() + JOIN_MS * 1000000ll;

	if (strlen(sock) >= sizeof a.sun_path) return -1;
	snprintf(a.sun_path, sizeof a.sun_path, "%s", sock);
	do {
		const int fd = socket(AF_UNIX, CAP_SOCK_KIND, 0);

		if (fd < 0) return -1;
		if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0) return fd;
		close(fd);
		nanosleep(&(struct timespec){ 0, 20000000 }, NULL);
	} while (now_ns() < until);
	return -1;
}

/* The welcome, and the memory that comes with it; -1 for neither */
static int welcomed(int fd)
{
	union { char b[CMSG_SPACE(sizeof(int))]; struct cmsghdr h; } c;
	cap_welcome w;
	struct iovec v = { &w, sizeof w };
	struct msghdr m = { .msg_iov = &v, .msg_iovlen = 1, .msg_control = c.b, .msg_controllen = sizeof c.b };
	struct pollfd p = { fd, POLLIN, 0 };
	struct cmsghdr *h;
	int mem = -1;

	if (poll(&p, 1, JOIN_MS) != 1 || recvmsg(fd, &m, 0) != (ssize_t)sizeof w) return -1;
	h = CMSG_FIRSTHDR(&m);
	if (h && h->cmsg_level == SOL_SOCKET && h->cmsg_type == SCM_RIGHTS) memcpy(&mem, CMSG_DATA(h), sizeof mem);
	if (w.magic == CAP_MAGIC && w.version == CAP_VERSION && w.ok) return mem;
	if (mem >= 0) close(mem);
	return -1;
}

capture *capture_open(const char *sock, int fps, bool half, const char **err)
{
	const cap_hello hello = { CAP_MAGIC, CAP_VERSION, CAP_READER, (uint32_t)fps, half ? CAP_HALF : CAP_WHOLE, "zyrec" };
	capture *c = calloc(1, sizeof *c);
	void *m = MAP_FAILED;
	int mem = -1;

	*err = "no memory";
	if (!c) return NULL;
	*err = "the capture does not answer";
	if ((c->fd = join(sock)) >= 0 && send(c->fd, &hello, sizeof hello, 0) == (ssize_t)sizeof hello) mem = welcomed(c->fd);
	if (mem >= 0) {
		m = mmap(NULL, CAP_SIZE, PROT_READ, MAP_SHARED, mem, 0);
		close(mem);
	}
	if (m == MAP_FAILED) {
		capture_close(c);
		return NULL;
	}
	c->base = m;
	fcntl(c->fd, F_SETFL, fcntl(c->fd, F_GETFL) | O_NONBLOCK);
	*err = NULL;
	return c;
}

void capture_close(capture *c)
{
	if (!c) return;
	if (c->base) munmap((void *)(uintptr_t)c->base, CAP_SIZE);
	if (c->fd >= 0) close(c->fd);
	free(c->px[0]);
	free(c->px[1]);
	free(c);
}

int capture_wait(capture *c, const struct pollfd *also, int also_n)
{
	struct pollfd p[1 + CAPTURE_FDS] = { { c->fd, POLLIN, 0 } };
	cap_note n;
	int what = 0;

	if (also_n > CAPTURE_FDS) also_n = CAPTURE_FDS;
	if (also_n) memcpy(p + 1, also, (size_t)also_n * sizeof *also);
	if (poll(p, (nfds_t)also_n + 1, 500) <= 0) return 0;
	for (int i = 1; i <= also_n; i++)
		if (p[i].revents) what |= CAPTURE_ALSO;
	while (p[0].revents) {
		const ssize_t k = recv(c->fd, &n, sizeof n, 0);

		if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) break;
		if (k < 0 && errno == EINTR) continue;
		if (k != (ssize_t)sizeof n || (n.what & CAP_END)) return what | CAPTURE_OVER;
		if (n.what & CAP_NEW_FRAME) what |= CAPTURE_PICTURE;
		if (n.what & CAP_NEW_SOUND) what |= CAPTURE_SOUND;
	}
	return what;
}

const uint8_t *capture_picture(capture *c, cap_slot *is)
{
	const cap_head *h = c->base;
	const int i = !c->last;           /* one written over as it is read spoils no other */
	size_t n;

	/* The room for it first: cap_frame gives no picture that is larger */
	*is = h->slot[__atomic_load_n(&h->latest, __ATOMIC_ACQUIRE) % CAP_SLOTS];
	n = cap_bytes(is);
	if (n > c->cap[i]) {
		uint8_t *b = realloc(c->px[i], n);

		if (!b) return NULL;
		c->px[i] = b;
		c->cap[i] = n;
	}
	if (!c->cap[i] || !cap_frame(c->base, c->have, c->px[i], c->cap[i], is)) return NULL;
	c->have = is->frame;
	c->last = i;
	return c->px[i];
}

void capture_from(capture *c, int64_t at) { c->at = at; }

int capture_sound(capture *c, const int16_t **pcm, int64_t *at)
{
	int64_t lost;
	const uint32_t n = cap_sound(c->base, &c->at, c->pcm, PIECE, &lost);

	*pcm = c->pcm;
	*at = c->at - n;
	return (int)n;
}

int64_t capture_now(const capture *c) { return cap_at(c->base, now_ns()); }

int capture_rate(const capture *c) { return (int)((const cap_head *)c->base)->rate; }

uint32_t capture_waited(const capture *c)
{
	return __atomic_load_n(&((const cap_head *)c->base)->waited, __ATOMIC_ACQUIRE);
}

void capture_want(capture *c, int fps, bool half)
{
	const cap_want w = { (uint32_t)fps, half ? CAP_HALF : CAP_WHOLE };

	(void)!send(c->fd, &w, sizeof w, 0);   /* one that went is heard of at the next wait */
}
