/* SPDX-License-Identifier: GPL-3.0-only */
/* The index of a recording of hours (src/zyrec/mp4.h), read back with FFmpeg:
 * every packet's place, size, time and key as its row has it, and the memory
 * it took to make the same for a minute and for four hours. The packets are
 * holes in the file, so it takes next to no room on the disk.
 *
 *     mp4index-check FOLDER */
#include "../src/zyrec/mp4.h"

#include <fcntl.h>
#include <libavformat/avformat.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <unistd.h>

static int fails;

static void ck(bool ok, const char *what)
{
	printf("  %s %s\n", ok ? "ok  " : "FAIL", what);
	fails += !ok;
}

/* H.264's and AAC's heads as x264 and FFmpeg make them */
static const uint8_t V[] = { 1, 0x42, 0xc0, 0x0d, 0xff, 0xe1, 0, 27, 0x67, 0x42, 0xc0, 0x0d, 0xda, 5, 7, 0xec, 5, 0xa8, 0x10, 0x10,
                             0x32, 0, 0, 3, 0, 2, 0, 0, 3, 0, 0x79, 0x1e, 0x28, 0x55, 0x40, 1, 0, 4, 0x68, 0xce, 5, 0x72 };
static const uint8_t A[] = { 0x11, 0x90, 0x56, 0xe5, 0 };
static const mp4_is IS = { .w = 320, .h = 240, .sar_n = 1, .sar_d = 1, .fps_n = 30, .fps_d = 1, .v_tick = 48000, .rate = 32000, .frame = 1024,
                           .padding = 1024, .bits = 96000, .profile = 1, .v_head = sizeof V, .a_head = sizeof A };

static uint32_t chance(uint32_t *s) { return (*s = *s * 1664525u + 1013904223u) >> 8; }

static void put(int fd, const void *p, size_t n)
{
	if (write(fd, p, n) != (ssize_t)n) {
		perror("mp4index-check");
		exit(1);
	}
}

/* The rows of `secs` of it: pictures at an uneven pace, from `from` ticks on */
static int64_t rows_into(int fd, double secs, int64_t from, uint32_t mean)
{
	static mp4_row b[4096];
	int64_t at = MP4_HEAD, v = from, a = -1024, n = 0;
	uint32_t seed = 7, pics = 0;
	int k = 0;

	while (v < (int64_t)(secs * 48000)) {
		mp4_row r = { .at = at };

		if (!n || v * 32000 <= a * 48000) {
			r.size = mean / 2 + chance(&seed) % mean;
			r.pts = v;
			r.dur = 1600;
			r.key = pics++ % 60 == 0;
			v += 1500 + chance(&seed) % 200 + (chance(&seed) % 97 == 0 ? 48000 : 0);
		} else {
			r.stream = MP4_SOUND;
			r.size = 100 + chance(&seed) % 300;
			r.pts = a;
			r.dur = 1024;
			r.key = 1;
			a += 1024;
		}
		at += r.size;
		b[k++] = r;
		n++;
		if (k == 4096) {
			put(fd, b, sizeof b);
			k = 0;
		}
	}
	put(fd, b, (size_t)k * sizeof *b);
	return n;
}

static int new_file(const char *name)
{
	const int fd = open(name, O_RDWR | O_CREAT | O_TRUNC, 0644);

	if (fd < 0) {
		perror(name);
		exit(1);
	}
	return fd;
}

/* Made by a child of its own, for its memory alone */
static bool made(const char *mp4, const char *list, int64_t n, long *kb)
{
	struct rusage u;
	pid_t p;
	int st;

	fflush(stdout);
	p = fork();
	if (!p) {
		static const uint8_t png[] = { 0x89, 'P', 'N', 'G', 13, 10, 26, 10 };
		const mp4_rows rows = { .fd = open(list, O_RDONLY), .from = 0, .n = n };
		const int fd = new_file(mp4);
		mp4_out o;

		mp4_to(&o, fd, 0);
		mp4_begin(&o);
		_exit(!(mp4_flush(&o) && mp4_end(fd, &rows, &IS, V, A, png, sizeof png)));
	}
	if (p < 0 || wait4(p, &st, 0, &u) != p) return false;
#ifdef __APPLE__
	*kb = u.ru_maxrss / 1024;
#else
	*kb = u.ru_maxrss;
#endif
	return WIFEXITED(st) && !WEXITSTATUS(st);
}

/* FFmpeg's own reading of the index against the rows */
static bool same(const char *mp4, const char *list, int64_t n, double *secs)
{
	AVFormatContext *f = NULL;
	mp4_rows rows = { .fd = open(list, O_RDONLY), .from = 0, .n = n };
	mp4_reader in;
	mp4_row r;
	int at[2] = { 0, 0 };
	bool ok;

	if (avformat_open_input(&f, mp4, NULL, NULL) < 0 || f->nb_streams < 2) return false;
	*secs = (double)f->streams[0]->duration / 48000;
	ok = f->streams[0]->time_base.den == 48000 && f->streams[1]->time_base.den == 32000 && f->streams[1]->codecpar->initial_padding == 1024;
	if (!ok) printf("    the streams: 1/%d, 1/%d, lead-in %d\n", f->streams[0]->time_base.den, f->streams[1]->time_base.den, f->streams[1]->codecpar->initial_padding);
	mp4_read(&in, &rows, 0);
	while (ok && mp4_next(&in, &r)) {
		const AVIndexEntry *e = avformat_index_get_entry(f->streams[r.stream], at[r.stream]++);

		ok = e && e->pos == r.at && e->size == (int)r.size && e->timestamp == r.pts && !(e->flags & AVINDEX_KEYFRAME) == !r.key;
		if (!ok)
			printf("    row %d, stream %u: place %lld size %u time %lld key %u; read %lld %d %lld %d\n", at[0] + at[1], r.stream,
			       (long long)r.at, r.size, (long long)r.pts, r.key, e ? (long long)e->pos : -1, e ? e->size : 0,
			       e ? (long long)e->timestamp : 0, e ? e->flags : 0);
	}
	ok = ok && !in.bad && avformat_index_get_entries_count(f->streams[0]) == at[0] && avformat_index_get_entries_count(f->streams[1]) == at[1];
	avformat_close_input(&f);
	close(rows.fd);
	return ok;
}

int main(int argc, char **argv)
{
	static const struct { const char *what; double secs; int64_t from; uint32_t mean; } T[] = {
		{ "a minute", 60, 0, 8000 }, { "a first picture half a second in", 20, 24000, 8000 }, { "four hours", 14400, 0, 7600 },
	};
	char mp4[1024], list[1024], line[300];
	long kb[4] = { 0 };
	int64_t n;
	int fd;

	if (argc != 2) return 2;
	av_log_set_level(AV_LOG_ERROR);
	snprintf(mp4, sizeof mp4, "%s/index.mp4", argv[1]);
	snprintf(list, sizeof list, "%s/index.list", argv[1]);
	for (int i = 0; i < 3; i++) {
		double secs = 0;
		bool ok;

		fd = new_file(list);
		n = rows_into(fd, T[i].secs, T[i].from, T[i].mean);
		close(fd);
		ok = made(mp4, list, n, &kb[i]) && same(mp4, list, n, &secs);
		snprintf(line, sizeof line, "%s: %lld packets, each as its row, %.1f s, %ld KB of memory", T[i].what, (long long)n, secs, kb[i]);
		ck(ok && secs > T[i].secs - 2 && secs < T[i].secs + 3, line);
	}
	ck(kb[2] < kb[0] + 1024, "and four hours take what a minute takes");
	/* Past what a card can have: no file with places cut to 32 bits */
	fd = new_file(list);
	n = rows_into(fd, 14400, 0, 16000);
	close(fd);
	ck(!made(mp4, list, n, &kb[3]), "one larger than 4 GB is refused");
	return fails != 0;
}
