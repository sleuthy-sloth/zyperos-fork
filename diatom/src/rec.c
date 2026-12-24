/* See rec.h. */
#include "rec.h"

#include "recproto.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <spawn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

extern char **environ;

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0           /* a Mac's sockets take an option (go) */
#endif

/* The ring: this many of the frame it starts with, eight tenths of a second
 * at 60 a second, so none is lost to the encoder's start (a program and
 * FFmpeg's libraries read from the card) or to a card that takes a moment;
 * and never fewer than two of the largest the core has. It is used from its
 * beginning whenever it has emptied, so what is touched of it, while the
 * encoder keeps up, is a frame or two. */
#define RING_FRAMES 48
#define RING_MOST   (12u * 1024 * 1024)
/* ...and the part of it that is the sound's alone: a second of 48 kHz */
#define RING_SOUND  (192u * 1024)

atomic_bool rec_running;

static struct {
	pthread_mutex_t mx;
	pthread_cond_t  cv;
	pthread_t       th;
	bool            made;        /* the thread is there to be joined */

	uint8_t *ring;
	size_t   cap, head, used;    /* head: where the next byte goes */
	bool     closing;            /* no more comes: what is there, the end, and the file */

	int64_t  sound;              /* the clock */
	double   pic;                /* where the picture is on it */
	int64_t  last;               /* the last frame's place, -1 for none */
	int64_t  seen;               /* the clock at the last turn */
	int      still;              /* turns since it moved */
	int64_t  most;               /* where the recording's time is out */
	double   rate;
	uint64_t from;               /* when it began */

	char     bin[1024];
	char     arg[3][32];
	char     min_free[32];
	atomic_int over;             /* the encoder is through: 1 full, 2 an error */
	atomic_bool done;            /* the thread's last word is in `res` */
	rec_result res;
} R = { .mx = PTHREAD_MUTEX_INITIALIZER, .cv = PTHREAD_COND_INITIALIZER };

/* ---- the ring ------------------------------------------------------------ */

static void ring_put(const void *p, size_t n)
{
	const size_t first = R.cap - R.head < n ? R.cap - R.head : n;

	if (p) {
		memcpy(R.ring + R.head, p, first);
		memcpy(R.ring, (const uint8_t *)p + first, n - first);
	} else {
		memset(R.ring + R.head, 0, first);
		memset(R.ring, 0, n - first);
	}
	R.head = (R.head + n) % R.cap;
	R.used += n;
}

/* ---- the thread ---------------------------------------------------------- */

/* What the encoder said, a line at a time, into the result. `wait` until it
 * has closed its end. */
static void hear(int fd, char *line, size_t cap, size_t *have, bool wait)
{
	for (;;) {
		char *nl;
		const ssize_t got = recv(fd, line + *have, cap - 1 - *have, wait ? 0 : MSG_DONTWAIT);

		if (got < 0 && errno == EINTR) continue;
		if (got <= 0) return;
		*have += (size_t)got;
		line[*have] = '\0';
		while ((nl = strchr(line, '\n'))) {
			*nl = '\0';
			if (!strcmp(line, "FULL")) {
				R.res.full = true;
				atomic_store(&R.over, 1);
			} else if (!strncmp(line, "FAILED\twhy=", 11)) {
				snprintf(R.res.why, sizeof R.res.why, "%s", line + 11);
				atomic_store(&R.over, 2);
			} else if (sscanf(line, "SAVED\tms=%ld\tframes=%ld\tbytes=%ld\tcpu_ms=%ld", &R.res.ms,
			                  &R.res.frames, &R.res.bytes, &R.res.cpu_ms) == 4) {
				R.res.saved = true;
			}
			*have -= (size_t)(nl + 1 - line);
			memmove(line, nl + 1, *have + 1);
		}
		if (*have + 1 >= cap) *have = 0;     /* no line of its is this long */
	}
}

static bool give(int fd, const void *p, size_t n)
{
	const uint8_t *s = p;

	while (n) {
		const ssize_t k = send(fd, s, n, MSG_NOSIGNAL);

		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		s += k;
		n -= (size_t)k;
	}
	return true;
}

static pid_t go(char *const argv[], int *fd)
{
	posix_spawn_file_actions_t fa;
	pid_t pid = -1;
	int sv[2], r;

	if (socketpair(AF_UNIX, SOCK_STREAM, 0, sv) != 0) return -1;
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	fcntl(sv[1], F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
	setsockopt(sv[0], SOL_SOCKET, SO_NOSIGPIPE, &(int){ 1 }, sizeof(int));
#endif
	posix_spawn_file_actions_init(&fa);
	posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	r = posix_spawn(&pid, R.bin, &fa, NULL, argv, environ);
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	if (r != 0) {
		snprintf(R.res.why, sizeof R.res.why, "%s: %s", R.bin, strerror(r));
		close(sv[0]);
		return -1;
	}
	*fd = sv[0];
	return pid;
}

static void gone(pid_t pid)
{
	if (pid > 0)
		while (waitpid(pid, NULL, 0) < 0 && errno == EINTR) { }
}

/* An encoder that crashed: what it had is a file and a list of it, which its
 * program makes whole, and says SAVED for. A game with no such file has lost
 * its recording, as before. */
static void mend(void)
{
	const char *slash = strrchr(R.res.path, '/');
	const int dir = slash ? (int)(slash + 1 - R.res.path) : 0;
	char part[sizeof R.res.path + 16], line[512] = "";
	char *argv[] = { R.bin, "--finish", part, "--as", R.res.path, NULL };
	size_t have = 0;
	int fd = -1;
	pid_t pid;

	snprintf(part, sizeof part, "%.*s.%s%s", dir, R.res.path, R.res.path + dir, RECP_PART);
	if (access(part, F_OK) != 0 || (pid = go(argv, &fd)) < 0) return;
	hear(fd, line, sizeof line, &have, true);
	close(fd);
	gone(pid);
	if (R.res.saved) printf("diatom: the encoder ended in the middle; what it had is a recording\n");
}

static void *run(void *unused)
{
	char *argv[] = { R.bin, "--out", R.res.path, "--rate", R.arg[0], "--fps", R.arg[1], "--aspect", R.arg[2],
	                 "--min-free", R.min_free, NULL };
	char line[512] = "";
	size_t have = 0;
	int fd = -1;
	const pid_t pid = go(argv, &fd);

	(void)unused;
	if (pid < 0) atomic_store(&R.over, 2);
	pthread_mutex_lock(&R.mx);
	for (;;) {
		size_t at, n;

		while (!R.used && !R.closing) pthread_cond_wait(&R.cv, &R.mx);
		if (!R.used) break;
		at = (R.head + R.cap - R.used) % R.cap;
		n = R.cap - at < R.used ? R.cap - at : R.used;
		/* A piece at a time, so the room it was in is given back as it goes */
		if (n > 64 * 1024) n = 64 * 1024;
		pthread_mutex_unlock(&R.mx);
		/* The encoder gone, the ring is still emptied: nothing waits */
		if (fd >= 0 && !give(fd, R.ring + at, n)) {
			hear(fd, line, sizeof line, &have, true);
			close(fd);
			fd = -1;
			atomic_store(&R.over, 2);
		}
		if (fd >= 0) hear(fd, line, sizeof line, &have, false);
		pthread_mutex_lock(&R.mx);
		R.used -= n;
		if (!R.used) R.head = 0;
	}
	pthread_mutex_unlock(&R.mx);
	if (fd >= 0) {
		const recp_head end = { RECP_END, 0, R.sound };

		if (give(fd, &end, sizeof end)) shutdown(fd, SHUT_WR);
		hear(fd, line, sizeof line, &have, true);
		close(fd);
	}
	gone(pid);
	if (pid > 0 && !R.res.saved && !R.res.why[0]) mend();
	if (!R.res.saved && !R.res.why[0]) snprintf(R.res.why, sizeof R.res.why, "the encoder ended");
	atomic_store_explicit(&R.done, true, memory_order_release);
	return NULL;
}

/* ---- the frame loop's side ----------------------------------------------- */

bool rec_start(const rec_spec *s)
{
	const size_t px = s->fmt == DIATOM_PIX_RGB565 ? 2 : 4;
	const size_t one = (size_t)s->w * (size_t)s->h * px, big = (size_t)s->max_w * (size_t)s->max_h * px;
	const char *e;
	char when[32];
	time_t t = time(NULL);
	struct tm tm;
	long most = REC_MAX_MS;

	if (R.made || !s->bin || !*s->bin || !s->base || !*s->base || s->w <= 0 || s->h <= 0 ||
	    s->rate <= 0 || s->fps <= 0)
		return false;
	R.cap = one * RING_FRAMES;
	if (R.cap > RING_MOST) R.cap = RING_MOST;
	if (R.cap < big * 2) R.cap = big * 2;
	R.cap += RING_SOUND;
	if (!(R.ring = malloc(R.cap))) return false;
	R.head = R.used = 0;
	R.closing = false;
	R.sound = R.seen = 0;
	R.pic = 0;
	R.last = -1;
	R.still = 0;
	R.rate = s->rate;
	atomic_store(&R.over, 0);
	atomic_store(&R.done, false);
	memset(&R.res, 0, sizeof R.res);
	R.res.w = s->w;
	R.res.h = s->h;
	R.from = diatom_port_now_us();
	localtime_r(&t, &tm);
	strftime(when, sizeof when, "%Y-%m-%d %H.%M.%S", &tm);
	snprintf(R.res.path, sizeof R.res.path, "%s %s.mp4", s->base, when);
	snprintf(R.bin, sizeof R.bin, "%s", s->bin);
	snprintf(R.arg[0], sizeof R.arg[0], "%.4f", s->rate);
	snprintf(R.arg[1], sizeof R.arg[1], "%.6f", s->fps);
	snprintf(R.arg[2], sizeof R.arg[2], "%.6f", s->aspect);
	/* The checks' own five minutes and card (test/rec.py) */
	if ((e = getenv("DIATOM_REC_MAX_MS")) && *e) most = atol(e);
	R.most = (int64_t)((double)most * s->rate / 1000);
	e = getenv("DIATOM_REC_MIN_FREE");
	if (e && *e) snprintf(R.min_free, sizeof R.min_free, "%s", e);
	else snprintf(R.min_free, sizeof R.min_free, "%llu", RECP_MIN_FREE);
	if (pthread_create(&R.th, NULL, run, NULL) != 0) {
		free(R.ring);
		R.ring = NULL;
		return false;
	}
	R.made = true;
	atomic_store(&rec_running, true);
	return true;
}

/* Under the lock: a message whole, or false and nothing. `keep` is the room
 * it leaves. */
static bool room(size_t n, size_t keep)
{
	return !R.closing && R.used + n + keep <= R.cap;
}

static void sound_put(const int16_t *s, size_t frames)
{
	const recp_head h = { RECP_SOUND, (uint32_t)(frames * 4), R.sound };

	/* The clock moves whether it goes in or not */
	R.sound += (int64_t)frames;
	if (R.last < 0) return;          /* before the first frame there is no file */
	if (!room(sizeof h + frames * 4, 0)) { R.res.sound_dropped++; return; }
	ring_put(&h, sizeof h);
	ring_put(s, frames * 4);
	pthread_cond_signal(&R.cv);
}

void rec_sound(const int16_t *s, size_t frames)
{
	if (!rec_on() || !frames) return;
	pthread_mutex_lock(&R.mx);
	if (!R.closing) sound_put(s, frames);
	pthread_mutex_unlock(&R.mx);
}

static void frame_put(const uint8_t *px, int w, int h, size_t pitch, diatom_pixfmt fmt)
{
	const size_t row = (size_t)w * (fmt == DIATOM_PIX_RGB565 ? 2 : 4), n = row * (size_t)h;
	const recp_frame f = { (uint32_t)w, (uint32_t)h, fmt == DIATOM_PIX_RGB565 ? RECP_RGB565 : RECP_XRGB8888, 0 };
	recp_head m = { RECP_FRAME, (uint32_t)(sizeof f + n), (int64_t)(R.pic + 0.5) };

	if ((unsigned)w > RECP_MAX_SIDE || (unsigned)h > RECP_MAX_SIDE) return;
	if (m.at <= R.last) m.at = R.last + 1;
	if (!room(sizeof m + sizeof f + n, RING_SOUND)) { R.res.dropped++; return; }
	R.last = m.at;
	ring_put(&m, sizeof m);
	ring_put(&f, sizeof f);
	if (pitch == row) ring_put(px, n);
	else for (int y = 0; y < h; y++) ring_put(px + (size_t)y * pitch, row);
	pthread_cond_signal(&R.cv);
}

void rec_turn(const void *px, int w, int h, size_t pitch, diatom_pixfmt fmt, double lasts)
{
	double off;

	if (!rec_on()) return;
	pthread_mutex_lock(&R.mx);
	if (px && w > 0 && h > 0) frame_put(px, w, h, pitch, fmt);
	/* The picture's place goes on a turn at a time, evenly, and leans on
	 * the sound's: a core that hands its sound over in one piece every few
	 * frames would else put those frames on top of one another. A tenth of
	 * what it is off by, each time the sound moved; all of it past a
	 * quarter of a second. */
	R.pic += lasts;
	if (R.sound != R.seen) {
		R.still = 0;
		off = (double)R.sound - R.pic;
		R.pic += off > R.rate / 4 || off < -R.rate / 4 ? off : off / 10;
	} else if (++R.still >= REC_STILL && R.pic > (double)R.sound) {
		int64_t n = (int64_t)R.pic - R.sound;

		if (n > 8192) n = 8192;
		if (n > 0 && !R.closing) sound_put(NULL, (size_t)n);
	}
	R.seen = R.sound;
	pthread_mutex_unlock(&R.mx);
}

void rec_stop(rec_end why)
{
	double took;

	if (!rec_on()) return;
	atomic_store(&rec_running, false);
	pthread_mutex_lock(&R.mx);
	R.res.end = why;
	took = (double)(diatom_port_now_us() - R.from);
	R.res.speed = took > 0 ? 100 * ((double)R.sound / R.rate) / (took / 1e6) : 0;
	R.closing = true;
	pthread_cond_signal(&R.cv);
	pthread_mutex_unlock(&R.mx);
}

static void taken(rec_result *out)
{
	pthread_join(R.th, NULL);
	R.made = false;
	free(R.ring);
	R.ring = NULL;
	*out = R.res;
}

bool rec_poll(rec_result *out)
{
	const int over = R.made ? atomic_load(&R.over) : 0;

	if (!R.made) return false;
	if (over) rec_stop(over == 1 ? REC_BY_ROOM : REC_BY_ERROR);
	else if (rec_on() && R.sound >= R.most) rec_stop(REC_BY_LIMIT);
	if (!atomic_load_explicit(&R.done, memory_order_acquire)) return false;
	taken(out);
	return true;
}

bool rec_finish(rec_result *out)
{
	if (!R.made) return false;
	rec_stop(REC_BY_GAME);
	taken(out);
	return true;
}
