/* SPDX-License-Identifier: GPL-3.0-only */
/* src/httpd.c: what a client sends, over a socket pair in place of a
 * listening port. The server's file is included, so the connection can be
 * put in its table as accept would.
 *
 * The first byte picks what the handler does, the second how many bytes go
 * in each packet; the rest is the client's. */
#include "fuzz.h"
#include "../../src/httpd.c"

enum { SAY, REFUSE, MEM, SINK, RESUME, UPGRADE, MODES };

static int  g_mode, g_seen, g_ended;
static char g_dir[64];
static int  g_dirfd = -1;

static void look(httpd_req *r)
{
	static const char *const names[] = { "Host", "Cookie", "If-None-Match", "x" };
	char *v = malloc(5);
	size_t i, n;

	if (!v) abort();
	FUZZ_CHECK(strlen(httpd_method(r)) < sizeof r->method);
	FUZZ_CHECK(strlen(httpd_path(r)) < sizeof r->path);
	for (i = 0; i < sizeof names / sizeof *names; i++) {
		const char *h = httpd_header(r, names[i]);

		if (h) FUZZ_CHECK(h > r->head && h + strlen(h) < r->head + sizeof r->head);
		httpd_query(r, names[i], v, 5);
		FUZZ_CHECK(memchr(v, 0, 5));
	}
	free(v);
	(void)header_has(r, "Accept-Encoding", "gzip");
	(void)httpd_body(r, &n);
	FUZZ_CHECK(n <= HTTPD_MEM_MAX);
	FUZZ_CHECK(httpd_content_len(r) >= 0 && httpd_body_got(r) <= httpd_content_len(r));
}

static void taken(int fd, void *ctx) { (void)ctx; close(fd); }

static void handler(httpd_req *r, bool done, void *ctx)
{
	(void)ctx;
	look(r);
	if (done) {
		FUZZ_CHECK(httpd_body_got(r) == httpd_content_len(r));
		httpd_reply(r, 200, "text/plain", "ok", 2, NULL);
		return;
	}
	g_seen++;
	switch (g_mode) {
	case SAY:     httpd_reply(r, 200, "text/plain", "hello", 5, "X-A: b\r\n"); break;
	case REFUSE:  httpd_reply_status(r, 403, "no"); break;
	case MEM:     httpd_want_body(r, HTTPD_BODY_MEM, NULL); break;
	case UPGRADE: httpd_reply_upgrade(r, NULL, taken, NULL); break;
	default: {
		bool on = g_mode == RESUME;
		int fd = openat(g_dirfd, "sink", O_WRONLY | O_CREAT | (on ? 0 : O_TRUNC), 0600);

		if (!httpd_want_body_in(r, g_dirfd, "sink", fd, on ? 3 : -1)) httpd_reply_status(r, 500, "sink");
	}
	}
}

static void ended(httpd_req *r, bool whole, void *ctx)
{
	(void)ctx; (void)whole;
	look(r);
	g_ended++;
}

static void drain(int fd)
{
	char b[4096];

	while (recv(fd, b, sizeof b, MSG_DONTWAIT) > 0) ;
}

static void tidy(void)
{
	unlinkat(g_dirfd, "sink", 0);
	rmdir(g_dir);
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	size_t packet, at;
	int sv[2], i;

	if (size < 2) return 0;
	if (g_dirfd < 0) {
		strcpy(g_dir, "/tmp/zyperos-fuzz-XXXXXX");
		if (!mkdtemp(g_dir) || (g_dirfd = open(g_dir, O_RDONLY | O_DIRECTORY)) < 0) abort();
		atexit(tidy);
		for (i = 0; i < MAX_CONN; i++) g_conn[i].fd = -1;
		/* Running, with nobody waiting at the door */
		if ((g_listen = socket(AF_UNIX, SOCK_STREAM, 0)) < 0) abort();
	}
	g_mode = data[0] % MODES;
	packet = data[1] ? data[1] * 16u - 15 : 4096;
	data += 2;
	size -= 2;
	g_seen = g_ended = 0;

	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv)) abort();
	set_nonblock(sv[0]);
#ifdef SO_NOSIGPIPE
	i = 1;
	setsockopt(sv[0], SOL_SOCKET, SO_NOSIGPIPE, &i, sizeof i);
	setsockopt(sv[1], SOL_SOCKET, SO_NOSIGPIPE, &i, sizeof i);
#endif
	memset(&g_conn[0], 0, sizeof g_conn[0]);
	g_conn[0].fd = sv[0];
	g_conn[0].st = C_HEAD;
	g_conn[0].last_ms = now_ms32();

	for (at = 0; at < size && g_conn[0].fd >= 0; ) {
		size_t n = size - at < packet ? size - at : packet;
		ssize_t put = send(sv[1], data + at, n, MSG_DONTWAIT | HTTPD_NOSIGPIPE);
		long long got, total;

		if (put > 0) at += (size_t)put;
		httpd_poll(handler, ended, NULL);
		if (httpd_body_progress(&got, &total)) FUZZ_CHECK(got >= 0 && got <= total);
		drain(sv[1]);
	}
	/* The client is gone; what is left in the buffer is answered, one
	 * request a poll, and the connection ends */
	shutdown(sv[1], SHUT_WR);
	for (i = 0; i < 8192 && g_conn[0].fd >= 0; i++) {
		httpd_poll(handler, ended, NULL);
		drain(sv[1]);
	}
	FUZZ_CHECK(httpd_conn_count() == 0);
	FUZZ_CHECK(g_seen == g_ended);
	close(sv[1]);
	return 0;
}
