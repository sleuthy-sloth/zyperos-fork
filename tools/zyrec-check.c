/* SPDX-License-Identifier: GPL-3.0-only */
/* zyrec (src/zyrec/zyrec.c) from the one end to the other: frames and a tone
 * made here go in as Diatom sends them (src/recproto.h), and the file that
 * comes out is read back with FFmpeg's own reader and decoders and held to
 * them. make check-zyrec builds it where FFmpeg's libraries are.
 *
 *     zyrec-check ZYREC FOLDER
 *     zyrec-check --capture ZYREC FOLDER ZYCAP     a recording of the system, over the
 *                                 capture's program with a source made here (tools/zycap-fake.c)
 *     zyrec-check --read FILE     what a file is, in one line (diatom/test/rec.py) */
#include "../src/capshare.h"
#include "../src/recproto.h"
#include "../src/zyrec/core.h"

#include <dirent.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include <libavutil/video_enc_params.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswresample/swresample.h>

extern char **environ;

static int fails;

static void ck(bool ok, const char *name, const char *fmt, ...)
{
	va_list ap;

	printf("  %s %s", ok ? "ok  " : "FAIL", name);
	if (!ok) {
		printf(": ");
		va_start(ap, fmt);
		vprintf(fmt, ap);
		va_end(ap);
		fails++;
	}
	printf("\n");
}

/* ---- the way in ---------------------------------------------------------- */

static const char *g_zyrec, *g_dir;

typedef struct {
	int    fd;
	pid_t  pid;
	double rate, fps;
	char   out[512], said[2048];
} job;

/* --most-bytes, for one that is to come to its largest */
static const char *g_most_bytes = "0";

static void start(job *j, const char *name, double rate, double fps, double aspect, const char *min_free)
{
	char r[32], f[32], a[32];
	posix_spawn_file_actions_t fa;
	int sv[2];

	memset(j, 0, sizeof *j);
	j->rate = rate;
	j->fps = fps;
	snprintf(j->out, sizeof j->out, "%s/%s", g_dir, name);
	snprintf(r, sizeof r, "%.6f", rate);
	snprintf(f, sizeof f, "%.6f", fps);
	snprintf(a, sizeof a, "%.6f", aspect);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	posix_spawn_file_actions_init(&fa);
	if (sv[1] != RECP_FD) posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	{
		char *argv[] = { (char *)g_zyrec, "--out", j->out, "--rate", r, "--fps", f, "--aspect", a,
		                 "--min-free", (char *)(min_free ? min_free : "0"),
		                 "--most-bytes", (char *)(uintptr_t)g_most_bytes, NULL };

		if (posix_spawn(&j->pid, g_zyrec, &fa, NULL, argv, environ) != 0) { perror(g_zyrec); exit(1); }
	}
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	j->fd = sv[0];
}

static void put(job *j, const void *p, size_t n)
{
	const char *s = p;

	while (n) {
		ssize_t k = write(j->fd, s, n);

		if (k <= 0) return;
		s += k;
		n -= (size_t)k;
	}
}

static void message(job *j, uint32_t kind, int64_t at, const void *a, size_t an, const void *b, size_t bn)
{
	const recp_head h = { kind, (uint32_t)(an + bn), at };

	put(j, &h, sizeof h);
	if (an) put(j, a, an);
	if (bn) put(j, b, bn);
}

/* What the picture at `t` is: gray that steps with time, and white for a
 * tenth of a second from each whole second but the first, where the sound
 * has its tone: what one has to be at the other's place */
static bool flash(double t) { return t >= 1 && t - floor(t) < 0.1; }

static unsigned rgb_at(double t)
{
	return flash(t) ? 0xffffff : t < 0.5 ? 0x204060 : 0x406020;
}

/* A game with something to see, for the cover: squares as bright as the second
 * it is (scene_level), nothing at all in [dark0, dark1), and faded in over the
 * half second after it. Off, and a frame is one color. */
static struct { bool on; double dark0, dark1; } g_scene;

static unsigned scene_level(double t) { return 0x60 + 0x10 * (unsigned)t; }

static unsigned scene_at(double t, int x, int y)
{
	const double up = (t - g_scene.dark1) / 0.5;
	unsigned v = scene_level(t);

	if (((x / 16 + y / 16) & 1) == 0 || (t >= g_scene.dark0 && t < g_scene.dark1)) return 0;
	if (up >= 0 && up < 1) v = (unsigned)(v * up);
	return v << 16 | v << 8 | v;
}

static void frame(job *j, double t, int w, int h, int fmt)
{
	unsigned c = rgb_at(t);
	const recp_frame f = { (uint32_t)w, (uint32_t)h, (uint32_t)fmt, 0 };
	const size_t n = (size_t)w * (size_t)h * (fmt == RECP_RGB565 ? 2 : 4);
	uint8_t *px = malloc(n);

	for (int i = 0; i < w * h; i++) {
		if (g_scene.on) c = scene_at(t, i % w, i / w);
		if (fmt == RECP_RGB565)
			((uint16_t *)px)[i] = (uint16_t)((c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x1f));
		else
			((uint32_t *)px)[i] = c | 0x5a000000;   /* the top byte is nobody's */
	}
	message(j, RECP_FRAME, (int64_t)(t * j->rate + 0.5), &f, sizeof f, px, n);
	free(px);
}

/* `n` frames of sound from place `at`: 440 Hz, loud in a flash */
static void sound(job *j, int64_t at, int n)
{
	int16_t *s = malloc((size_t)n * 4);

	for (int i = 0; i < n; i++) {
		const double t = (double)(at + i) / j->rate;

		s[i * 2] = s[i * 2 + 1] = (int16_t)((flash(t) ? 12000 : 600) * sin(2 * M_PI * 440 * t));
	}
	message(j, RECP_SOUND, at, s, (size_t)n * 4, NULL, 0);
	free(s);
}

/* The end, and what zyrec said until it closed */
static int stop(job *j, int64_t at)
{
	size_t have = 0;
	ssize_t k;
	int st = 0;

	if (at >= 0) message(j, RECP_END, at, NULL, 0, NULL, 0);
	shutdown(j->fd, SHUT_WR);
	while (have + 1 < sizeof j->said && (k = read(j->fd, j->said + have, sizeof j->said - 1 - have)) > 0) have += (size_t)k;
	j->said[have] = '\0';
	close(j->fd);
	waitpid(j->pid, &st, 0);
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* `s` seconds as a core at 1x makes them, but for the frames `drop` says no to
 * and the sound in [quiet0, quiet1) that never came */
static void play(job *j, double s, int w, int h, int fmt, bool (*drop)(int), double quiet0, double quiet1, double big_at)
{
	const int n = (int)(s * j->fps + 0.5);
	int64_t at = 0;

	for (int i = 0; i < n; i++) {
		const double t = i / j->fps;
		const int64_t next = (int64_t)((i + 1) * j->rate / j->fps);
		const bool big = big_at > 0 && t >= big_at;

		if (!drop || !drop(i)) frame(j, t, big ? w * 2 : w, big ? h * 2 : h, fmt);
		if (!(t >= quiet0 && t < quiet1)) sound(j, at, (int)(next - at));
		at = next;
	}
}

/* ---- the way out --------------------------------------------------------- */

typedef struct {
	bool    ok;
	int     w, h, sar_n, sar_d, frames, rate;
	double  vlen, alen;          /* where each ends, seconds */
	double  flash_v[16], flash_a[16];
	int     nfv, nfa;            /* the starts of the flashes seen, and heard */
	double  hz;                  /* the tone's, from its crossings of zero in the flashes */
	double  long_v;              /* the longest a picture stays */
	int     cw, ch;              /* the cover's, 0 for none */
	unsigned crgb;               /* and its middle pixel */
	unsigned y0, u0, v0;         /* the first picture's middle */
	bool    h264, avcc;          /* its format, and that the file says how to read it at its head */
	int     profile, level, pix, late;
	double  key;                 /* the longest from one key picture to the next */
} got;

/* Each picture's quantizer, as the file has it: how many, up to `max` */
static int read_q(const char *path, int *q, int max)
{
	AVFormatContext *f = NULL;
	AVCodecContext *x = NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *v = av_frame_alloc();
	const AVCodec *c = NULL;
	int n = 0, vi;

	if (avformat_open_input(&f, path, NULL, NULL) < 0 || avformat_find_stream_info(f, NULL) < 0) goto out;
	if ((vi = av_find_best_stream(f, AVMEDIA_TYPE_VIDEO, 0, -1, &c, 0)) < 0 || !(x = avcodec_alloc_context3(c))) goto out;
	avcodec_parameters_to_context(x, f->streams[vi]->codecpar);
	x->export_side_data = AV_CODEC_EXPORT_DATA_VIDEO_ENC_PARAMS;
	if (avcodec_open2(x, c, NULL) < 0) goto out;
	for (bool more = true; more;) {
		more = av_read_frame(f, p) >= 0;
		if (more && p->stream_index != vi) { av_packet_unref(p); continue; }
		avcodec_send_packet(x, more ? p : NULL);
		av_packet_unref(p);
		while (avcodec_receive_frame(x, v) == 0) {
			const AVFrameSideData *s = av_frame_get_side_data(v, AV_FRAME_DATA_VIDEO_ENC_PARAMS);
			AVVideoEncParams *e = s ? (AVVideoEncParams *)s->data : NULL;

			if (e && e->nb_blocks && n < max) q[n++] = e->qp + av_video_enc_params_block(e, 0)->delta_qp;
		}
	}
out:
	av_frame_free(&v);
	av_packet_free(&p);
	avcodec_free_context(&x);
	avformat_close_input(&f);
	return n;
}

static void read_back(const char *path, got *g)
{
	AVFormatContext *f = NULL;
	AVCodecContext *vc = NULL, *ac = NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *fr = av_frame_alloc();
	int vi = -1, ai = -1, ci = -1;
	bool white = false, loud = false;
	double last_v = -1, last_key = 0, prev = 0, lit_from = 0;
	long cross = 0;
	double lit_s = 0;

	memset(g, 0, sizeof *g);
	if (avformat_open_input(&f, path, NULL, NULL) < 0 || avformat_find_stream_info(f, NULL) < 0) goto out;
	for (unsigned i = 0; i < f->nb_streams; i++) {
		AVCodecParameters *cp = f->streams[i]->codecpar;

		if (f->streams[i]->disposition & AV_DISPOSITION_ATTACHED_PIC) ci = (int)i;
		else if (cp->codec_type == AVMEDIA_TYPE_VIDEO) vi = (int)i;
		else if (cp->codec_type == AVMEDIA_TYPE_AUDIO) ai = (int)i;
	}
	if (vi < 0 || ai < 0) goto out;
	for (int k = 0; k < 2; k++) {
		AVStream *s = f->streams[k ? ai : vi];
		const AVCodec *c = avcodec_find_decoder(s->codecpar->codec_id);
		AVCodecContext *x = avcodec_alloc_context3(c);

		avcodec_parameters_to_context(x, s->codecpar);
		x->pkt_timebase = s->time_base;
		if (avcodec_open2(x, c, NULL) < 0) goto out;
		*(k ? &ac : &vc) = x;
	}
	g->w = f->streams[vi]->codecpar->width;
	g->h = f->streams[vi]->codecpar->height;
	g->sar_n = f->streams[vi]->sample_aspect_ratio.num;
	g->sar_d = f->streams[vi]->sample_aspect_ratio.den;
	g->rate = f->streams[ai]->codecpar->sample_rate;
	{
		const AVCodecParameters *cp = f->streams[vi]->codecpar;

		g->h264 = cp->codec_id == AV_CODEC_ID_H264;
		g->avcc = cp->extradata_size > 8 && cp->extradata[0] == 1;
		g->profile = cp->profile & 0xff;
		g->level = cp->level;
		g->pix = cp->format;
		g->late = cp->video_delay;
	}
	g->vlen = f->streams[vi]->duration * av_q2d(f->streams[vi]->time_base);
	g->alen = f->streams[ai]->duration * av_q2d(f->streams[ai]->time_base);
	if (ci >= 0) {
		const AVCodec *c = avcodec_find_decoder(f->streams[ci]->codecpar->codec_id);
		AVCodecContext *x = avcodec_alloc_context3(c);

		if (f->streams[ci]->codecpar->codec_id == AV_CODEC_ID_PNG && avcodec_open2(x, c, NULL) == 0 &&
		    avcodec_send_packet(x, &f->streams[ci]->attached_pic) == 0 && avcodec_send_packet(x, NULL) == 0 &&
		    avcodec_receive_frame(x, fr) == 0) {
			const uint8_t *d = fr->data[0] + (fr->height / 2) * fr->linesize[0] + (fr->width / 2) * 3;

			g->cw = fr->width;
			g->ch = fr->height;
			g->crgb = (unsigned)d[0] << 16 | (unsigned)d[1] << 8 | d[2];
		}
		avcodec_free_context(&x);
	}
	for (bool more = true; more;) {
		AVCodecContext *x = NULL;

		more = av_read_frame(f, p) >= 0;
		if (more && p->stream_index == vi && (p->flags & AV_PKT_FLAG_KEY)) {
			const double t = p->pts * av_q2d(f->streams[vi]->time_base);

			if (t - last_key > g->key) g->key = t - last_key;
			last_key = t;
		}
		for (int k = 0; k < 2; k++) {
			const int si = k ? ai : vi;

			x = k ? ac : vc;
			if (more && p->stream_index != si) continue;
			avcodec_send_packet(x, more ? p : NULL);
			while (avcodec_receive_frame(x, fr) == 0) {
				const double t = fr->best_effort_timestamp * av_q2d(f->streams[si]->time_base);

				if (!k) {
					const int y = fr->data[0][(fr->height / 2) * fr->linesize[0] + fr->width / 2];

					if (!g->frames++) {
						g->y0 = (unsigned)y;
						g->u0 = fr->data[1][(fr->height / 4) * fr->linesize[1] + fr->width / 4];
						g->v0 = fr->data[2][(fr->height / 4) * fr->linesize[2] + fr->width / 4];
					}
					if (last_v >= 0 && t - last_v > g->long_v) g->long_v = t - last_v;
					last_v = t;
					if (y > 180 && !white && g->nfv < 16) g->flash_v[g->nfv++] = t;
					white = y > 180;
				} else {
					const float *s = (const float *)fr->data[0];

					for (int i = 0; i < fr->nb_samples; i++) {
						const double at = t + (double)i / fr->sample_rate;

						if (fabsf(s[i]) > 0.1f) {
							if (!loud && g->nfa < 16) { g->flash_a[g->nfa++] = at; lit_from = at; }
							loud = true;
						} else if (loud && at - lit_from > 0.12) {
							loud = false;
						}
						if (loud && at - lit_from < 0.09) {
							if ((prev < 0) != (s[i] < 0)) cross++;
							lit_s += 1.0 / fr->sample_rate;
						}
						prev = s[i];
					}
				}
			}
		}
		av_packet_unref(p);
	}
	g->hz = lit_s > 0 ? (double)cross / 2 / lit_s : 0;
	g->ok = true;
out:
	avcodec_free_context(&vc);
	avcodec_free_context(&ac);
	av_packet_free(&p);
	av_frame_free(&fr);
	avformat_close_input(&f);
}

static bool near(double a, double b, double by) { return fabs(a - b) <= by; }

/* Each flash seen where it is heard, `n` of them, at 1, 2, 3 ... seconds */
static void together(const got *g, int n, double fps)
{
	double worst = 0;

	ck(g->nfv == n && g->nfa == n, "every flash is there, seen and heard", "%d seen, %d heard of %d", g->nfv, g->nfa, n);
	for (int i = 0; i < n && i < g->nfv && i < g->nfa; i++) {
		const double off = g->flash_v[i] - g->flash_a[i], at = g->flash_v[i] - (i + 1);

		if (fabs(off) > fabs(worst)) worst = off;
		if (fabs(at) > 1.0 / fps + 0.002) ck(false, "each at its second", "the flash at %d s is at %.3f", i + 1, g->flash_v[i]);
	}
	ck(fabs(worst) < 1.0 / fps + 0.005, "the picture is with its sound", "%.1f ms off", worst * 1000);
}

static bool exists(const char *p) { return access(p, F_OK) == 0; }

static int in_folder(void)
{
	DIR *d = opendir(g_dir);
	struct dirent *e;
	int n = 0;

	while (d && (e = readdir(d))) n += strcmp(e->d_name, ".") && strcmp(e->d_name, "..");
	if (d) closedir(d);
	return n;
}

static bool one_in_three(int i) { return i % 3 == 1; }
static bool all_but_first(int i) { return i > 0; }

/* ---- a recording cut short ------------------------------------------------ */

/* `zyrec --finish` on `part`: how it ended */
static int finish_it(const char *part)
{
	char *argv[] = { (char *)g_zyrec, "--finish", (char *)part, NULL };
	pid_t pid;
	int st;

	if (posix_spawn(&pid, g_zyrec, NULL, NULL, argv, environ) != 0 || waitpid(pid, &st, 0) != pid) return -1;
	return WIFEXITED(st) ? WEXITSTATUS(st) : -1;
}

/* The same as Diatom asks for it: with its name, and SAVED said */
static int finish_as(job *j, const char *part)
{
	posix_spawn_file_actions_t fa;
	int sv[2];

	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	posix_spawn_file_actions_init(&fa);
	if (sv[1] != RECP_FD) posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	{
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--finish", (char *)(uintptr_t)part, "--as", j->out, NULL };

		if (posix_spawn(&j->pid, g_zyrec, &fa, NULL, argv, environ) != 0) { perror(g_zyrec); exit(1); }
	}
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	j->fd = sv[0];
	return stop(j, -1);
}

static void copy_to(const char *from, const char *to)
{
	static char b[65536];
	const int f = open(from, O_RDONLY), t = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
	ssize_t n;

	while ((n = read(f, b, sizeof b)) > 0)
		if (write(t, b, (size_t)n) != n) break;
	close(f);
	close(t);
}

static off_t size_of(const char *p)
{
	struct stat st;

	return stat(p, &st) == 0 ? st.st_size : -1;
}

/* The largest file the programs started from here can write, 0 for any */
static void most_a_file(off_t n)
{
	static struct rlimit was;
	struct rlimit now;

	if (n) {
		getrlimit(RLIMIT_FSIZE, &was);
		now = was;
		now.rlim_cur = (rlim_t)n;
		signal(SIGXFSZ, SIG_IGN);
		setrlimit(RLIMIT_FSIZE, &now);
	} else {
		setrlimit(RLIMIT_FSIZE, &was);
		signal(SIGXFSZ, SIG_DFL);
	}
}

/* `secs` of noise at 60 a second and 32000 Hz */
static void noise(job *j, int secs)
{
	static uint16_t px[256 * 224];
	static int16_t snd[2 * 533];
	const recp_frame f = { 256, 224, RECP_RGB565, 0 };
	unsigned s = 1;

	for (int i = 0; i < secs * 60; i++) {
		for (int k = 0; k < 256 * 224; k++) px[k] = (uint16_t)((s = s * 1103515245u + 12345u) >> 16);
		message(j, RECP_FRAME, (int64_t)(i * 32000.0 / 60), &f, sizeof f, px, sizeof px);
		for (int k = 0; k < 2 * 533; k++) snd[k] = (int16_t)((s = s * 1103515245u + 12345u) >> 18);
		message(j, RECP_SOUND, (int64_t)(i * 32000.0 / 60), snd, sizeof snd, NULL, 0);
	}
}

/* The program ended in the middle, by a signal nothing catches, then what a
 * card can have after the power went: less of the file than of the list, a
 * tail of zeros, half a row, no list */
static void cut_short(void)
{
	char part[600], list[600], p2[600], l2[600];
	off_t was = -1, n;
	job j;
	got g;
	int st, r, fd;

	printf("the program gone in the middle of a recording\n");
	g_scene.on = true;
	g_scene.dark0 = 2.4;
	g_scene.dark1 = 3.1;
	start(&j, "cut.mp4", 32040.5, 60.0988, 4.0 / 3, NULL);
	play(&j, 10, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	snprintf(part, sizeof part, "%s/.cut.mp4.part", g_dir);
	snprintf(list, sizeof list, "%s/.cut.mp4.list", g_dir);
	for (int i = 0; i < 100 && (n = size_of(part)) != was; i++) was = n, usleep(300000);
	r = finish_it(part);
	ck(r == 3 && size_of(part) == was, "one still written is left alone", "exit %d", r);
	kill(j.pid, SIGKILL);
	waitpid(j.pid, &st, 0);
	close(j.fd);
	ck(exists(part) && exists(list) && !exists(j.out), "a file and its list are left", "%d %d %d", exists(part), exists(list), exists(j.out));
	read_back(part, &g);
	ck(!g.ok, "that nothing plays", "it does");
	snprintf(p2, sizeof p2, "%s/.two.mp4.part", g_dir);
	snprintf(l2, sizeof l2, "%s/.two.mp4.list", g_dir);
	copy_to(part, p2);
	copy_to(list, l2);

	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.h264 && g.avcc && g.w == 256 && g.h == 224, "made whole, H.264 at its size", "exit %d, %d, %dx%d", r, g.ok, g.w, g.h);
	ck(g.vlen > 8.5 && g.vlen <= 10.01 && near(g.vlen, g.alen, 0.15), "all but the last second and a bit, the sound to a tenth of its end", "picture %.3f, sound %.3f", g.vlen, g.alen);
	ck(near(g.frames, g.vlen * 60.0988, 4), "every frame of it", "%d in %.3f s", g.frames, g.vlen);
	ck(g.late == 0 && g.key > 1.9 && g.key < 2.1, "a key picture every two seconds, to seek by", "%d late, %.3f s", g.late, g.key);
	ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01), "in its shape", "%d:%d", g.sar_n, g.sar_d);
	ck(near(g.hz, 440, 6), "the tone is the tone", "%.1f Hz", g.hz);
	ck(g.cw == 256 && g.ch == 224 && (g.crgb & 0xff) >= 0x80, "with a cover, not the black one", "%dx%d %06x", g.cw, g.ch, g.crgb);
	unlink(list);

	n = size_of(p2);
	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(part, n / 2 + 7);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 3 && g.vlen < 8 && near(g.vlen, g.alen, 0.15), "half of the file on the card: that half", "exit %d, %.3f %.3f", r, g.vlen, g.alen);

	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(part, n * 3 / 4);
	(void)!truncate(part, n);
	fd = open(list, O_WRONLY | O_APPEND);
	(void)!write(fd, "half a row", 10);
	close(fd);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 5 && g.vlen < 9.5 && near(g.vlen, g.alen, 0.15), "its end never written, zeros: what is before them", "exit %d, %.3f %.3f", r, g.vlen, g.alen);

	/* Ended in its turn, with half an index written */
	copy_to(p2, part);
	copy_to(l2, list);
	finish_it(part);
	(void)!truncate(part, size_of(part) - 900);
	r = finish_it(part);
	read_back(part, &g);
	ck(r == 0 && g.ok && g.vlen > 8.5, "the finish cut short too: the next one does it", "exit %d, %.3f", r, g.vlen);

	/* In its index, at each of its parts: none of it, its first bytes, all
	 * but the length of what is before it */
	{
		off_t packets = 0, whole;
		static const uint8_t none[8] = { 0 };
		int bad = 0;

		copy_to(p2, part);
		copy_to(l2, list);
		finish_it(part);
		whole = size_of(part);
		fd = open(part, O_RDWR);
		{
			uint8_t b[8] = { 0 };

			(void)!pread(fd, b, 8, 40);
			packets = 40 + ((off_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
		}
		close(fd);
		for (int i = 0; i < 6; i++) {
			const off_t cut = i < 5 ? packets + (whole - packets) * i / 5 + (i == 1 ? 3 : 0) : whole;

			copy_to(p2, part);
			copy_to(l2, list);
			finish_it(part);
			fd = open(part, O_RDWR);
			(void)!ftruncate(fd, cut);
			(void)!pwrite(fd, none, 4, 40);
			close(fd);
			r = finish_it(part);
			if (r || size_of(part) != whole) bad++, printf("    cut %d at %lld: exit %d, %lld bytes, not %lld\n", i, (long long)cut, r, (long long)size_of(part), (long long)whole);
		}
		copy_to(p2, part);
		copy_to(l2, list);
		(void)!truncate(part, packets);
		most_a_file(packets + 4096);
		r = finish_it(part);
		most_a_file(0);
		ck(r == 2 && exists(part) && exists(list), "a card with no room for the index: not now, and nothing is lost", "exit %d", r);
		r = finish_it(part);
		ck(r == 0 && size_of(part) == whole, "and whole when it has", "exit %d, %lld bytes, not %lld", r, (long long)size_of(part), (long long)whole);
		ck(packets > 1000 && whole > packets && !bad, "gone while its index is written, at six places of it: the same file each time", "%d", bad);
	}

	unlink(part);
	copy_to(p2, part);
	copy_to(l2, list);
	{
		double ms = 0;
		int frames = 0;

		r = finish_as(&j, part);
		sscanf(j.said, "SAVED\tms=%lf\tframes=%d", &ms, &frames);
		read_back(j.out, &g);
		ck(r == 0 && g.ok && !exists(part) && !exists(list), "asked for with its name, it has it, and nothing else is left", "exit %d, %d", r, g.ok);
		ck(near(ms / 1000, g.vlen, 0.02) && frames == g.frames, "and SAVED says how long it is", "%s for %.3f s, %d", j.said, g.vlen, g.frames);
		copy_to(p2, part);
		copy_to(l2, list);
		n = size_of(j.out);
		r = finish_as(&j, part);
		ck(r == 2 && exists(part) && size_of(j.out) == n && !j.said[0], "never over a file that has the name", "exit %d, %s", r, j.said);
		unlink(j.out);
		unlink(part);
	}

	n = size_of(p2);
	copy_to(p2, part);
	copy_to(l2, list);
	(void)!truncate(list, 200);
	ck(finish_it(part) == 1, "a list of nothing: no file", "it says there is one");
	unlink(list);
	ck(finish_it(part) == 1 && size_of(part) == n, "no list: no file, and nothing written", "it says there is one");
	unlink(part);
	unlink(p2);
	unlink(l2);
	g_scene.on = false;
}

/* ---- the whole system ---------------------------------------------------- */

static const char *g_zycap;
static char g_sock[100];

static pid_t capture_start(const char *fmt)
{
	char *argv[] = { (char *)(uintptr_t)g_zycap, "--sock", g_sock, NULL };
	pid_t pid = -1;

	setenv("ZYCAP_FAKE_FMT", fmt, 1);
	posix_spawn(&pid, g_zycap, NULL, NULL, argv, environ);
	return pid;
}

/* The screen's program: what it says of the picture (cap_say), and its answer */
static bool screen_says(int fd, uint32_t what)
{
	cap_say s = { what };

	return send(fd, &s, sizeof s, 0) == (ssize_t)sizeof s && recv(fd, &s, sizeof s, 0) == (ssize_t)sizeof s && s.say == what;
}

static int screen(void)
{
	const cap_hello h = { CAP_MAGIC, CAP_VERSION, CAP_SCREEN, 0, 0, "the check" };
	struct sockaddr_un a = { .sun_family = AF_UNIX };
	cap_welcome w;

	snprintf(a.sun_path, sizeof a.sun_path, "%s", g_sock);
	for (int i = 0; i < 150; i++) {
		const int fd = socket(AF_UNIX, CAP_SOCK_KIND, 0);

		if (connect(fd, (struct sockaddr *)&a, sizeof a) == 0 && send(fd, &h, sizeof h, 0) == (ssize_t)sizeof h &&
		    recv(fd, &w, sizeof w, 0) == (ssize_t)sizeof w)
			return fd;
		close(fd);
		usleep(20000);
	}
	return -1;
}

static void start_system(job *j, const char *name)
{
	posix_spawn_file_actions_t fa;
	int sv[2];

	memset(j, 0, sizeof *j);
	snprintf(j->out, sizeof j->out, "%s/%s", g_dir, name);
	socketpair(AF_UNIX, SOCK_STREAM, 0, sv);
	fcntl(sv[0], F_SETFD, FD_CLOEXEC);
	posix_spawn_file_actions_init(&fa);
	if (sv[1] != RECP_FD) posix_spawn_file_actions_adddup2(&fa, sv[1], RECP_FD);
	{
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--capture", g_sock, "--out", j->out, "--fps", "30", NULL };

		if (posix_spawn(&j->pid, g_zyrec, &fa, NULL, argv, environ) != 0) { perror(g_zyrec); exit(1); }
	}
	posix_spawn_file_actions_destroy(&fa);
	close(sv[1]);
	j->fd = sv[0];
}

/* Each flash seen where it is heard, a second from the one before */
static void flashes(const got *g, int least)
{
	double worst = 0, apart = 0;

	ck(g->nfv >= least && g->nfv == g->nfa, "every flash is there, seen and heard", "%d seen, %d heard", g->nfv, g->nfa);
	for (int i = 0; i < g->nfv && i < g->nfa; i++) {
		const double off = g->flash_v[i] - g->flash_a[i];

		if (fabs(off) > fabs(worst)) worst = off;
		if (i && fabs(g->flash_a[i] - g->flash_a[i - 1] - 1) > apart) apart = fabs(g->flash_a[i] - g->flash_a[i - 1] - 1);
	}
	/* The panel is looked at 30 times a second */
	ck(fabs(worst) < 0.040, "the picture is with its sound", "%.1f ms off", worst * 1000);
	ck(apart < 0.003, "and each a second after the last", "%.1f ms off", apart * 1000);
}

static int system_check(void)
{
	static const char *const fmts[] = { "nv12", "xrgb", "i420", "rgb565" };
	double ms = -1;
	pid_t cap;
	job j;
	got g;
	int r, s;

	for (size_t i = 0; i < sizeof fmts / sizeof *fmts; i++) {
		char name[32];

		printf("the system's, %s\n", fmts[i]);
		snprintf(name, sizeof name, "sys-%s.mp4", fmts[i]);
		cap = capture_start(fmts[i]);
		s = screen();
		screen_says(s, CAP_CLEAR);
		start_system(&j, name);
		usleep(i ? 3200000 : 6200000);
		r = stop(&j, 0);
		sscanf(j.said, "SAVED\tms=%lf", &ms);
		read_back(j.out, &g);
		ck(r == 0 && g.ok && g.w == 320 && g.h == 240 && ms > (i ? 2900 : 5900) && ms < (i ? 3300 : 6300), "saved, and as long as it ran",
		   "exit %d, %dx%d, %s", r, g.w, g.h, j.said);
		ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01) && g.rate == 48000, "the panel's shape, the codec's rate", "%d:%d %d", g.sar_n,
		   g.sar_d, g.rate);
		ck(near(g.vlen, g.alen, 0.05) && near(g.vlen, ms / 1000, 0.03), "both to the end", "%.3f %.3f", g.vlen, g.alen);
		/* 0x204060, whichever way it came */
		ck(near(g.y0, 66, 3) && near(g.u0, 147, 3) && near(g.v0, 112, 3), "the colors are the colors", "%u %u %u", g.y0, g.u0, g.v0);
		ck(near(g.hz, 440, 6), "the tone is the tone", "%.1f Hz", g.hz);
		flashes(&g, i ? 2 : 5);
		if (i) {
			kill(cap, SIGTERM);
			waitpid(cap, NULL, 0);
			close(s);
			continue;
		}

		printf("a screen that hides in the middle\n");
		start_system(&j, "hides.mp4");
		usleep(1500000);
		ck(screen_says(s, CAP_HIDE), "is answered", "not");
		usleep(3000000);
		screen_says(s, CAP_CLEAR);
		usleep(1500000);
		r = stop(&j, 0);
		read_back(j.out, &g);
		ck(r == 0 && g.nfv == g.nfa && g.nfv >= 2 && g.nfv <= 4, "its flashes are neither seen nor heard", "exit %d, %d and %d", r, g.nfv, g.nfa);
		ck(near(g.vlen, 6, 0.3) && near(g.vlen, g.alen, 0.05), "and it runs on", "%.3f %.3f", g.vlen, g.alen);
		ck((g.crgb & 0xff) > 0x40, "the cover is not the card", "%06x", g.crgb);

		printf("the capture killed in the middle\n");
		start_system(&j, "killed.mp4");
		usleep(2200000);
		kill(cap, SIGKILL);
		waitpid(cap, NULL, 0);
		usleep(300000);
		r = stop(&j, 0);
		read_back(j.out, &g);
		ck(r == 0 && g.ok && near(g.vlen, 2.1, 0.3), "what there was is a whole file", "exit %d, %.3f, %s", r, g.vlen, j.said);
		close(s);
	}

	printf("a recording that is nobody's child\n");
	{
		char door[120], last[130], got_[600] = "", word[600] = "";
		struct sockaddr_un a = { .sun_family = AF_UNIX };
		char *argv[] = { (char *)(uintptr_t)g_zyrec, "--capture", g_sock, "--out", j.out, "--fps", "30", "--ctl", door, "--most", "60000", NULL };
		pid_t p, q;
		int st = -1, fd = -1;
		FILE *f;

		snprintf(door, sizeof door, "%s/r", g_dir);
		snprintf(last, sizeof last, "%s.last", door);
		snprintf(a.sun_path, sizeof a.sun_path, "%s", door);
		cap = capture_start("nv12");
		s = screen();
		screen_says(s, CAP_CLEAR);
		snprintf(j.out, sizeof j.out, "%s/alone.mp4", g_dir);
		posix_spawn(&p, g_zyrec, NULL, NULL, argv, environ);
		usleep(1600000);
		posix_spawn(&q, g_zyrec, NULL, NULL, argv, environ);
		waitpid(q, &st, 0);
		ck(WIFEXITED(st) && WEXITSTATUS(st) == 3, "a second one has no place", "%x", st);
		fd = socket(AF_UNIX, SOCK_STREAM, 0);
		r = connect(fd, (struct sockaddr *)&a, sizeof a);
		(void)!read(fd, got_, sizeof got_ - 1);
		ms = -1;
		sscanf(got_, "REC\tms=%lf", &ms);
		ck(!r && ms > 800 && ms < 2600 && strstr(got_, j.out), "who comes to its door hears how long it has run", "%d, %s", r, got_);
		close(fd);
		usleep(300000);
		fd = socket(AF_UNIX, SOCK_STREAM, 0);
		r = connect(fd, (struct sockaddr *)&a, sizeof a);
		(void)!read(fd, got_, sizeof got_ - 1);
		(void)!write(fd, "STOP\n", 5);
		memset(got_, 0, sizeof got_);
		(void)!read(fd, got_, sizeof got_ - 1);
		close(fd);
		waitpid(p, &st, 0);
		read_back(j.out, &g);
		ck(!strncmp(got_, "SAVED\tms=", 9) && WIFEXITED(st) && !WEXITSTATUS(st) && g.ok && g.vlen > 1.2, "stopped there, by another than it was first heard by", "%s %x %.3f", got_, st, g.vlen);
		if ((f = fopen(last, "r"))) {
			(void)!fgets(word, sizeof word, f);
			fclose(f);
		}
		ck(!strncmp(word, "SAVED\tms=", 9) && strstr(word, "full=0") && strstr(word, j.out) && !exists(door), "its last word is left beside the door", "%s", word);

		argv[10] = "1500";
		posix_spawn(&p, g_zyrec, NULL, NULL, argv, environ);
		waitpid(p, &st, 0);
		read_back(j.out, &g);
		ck(WIFEXITED(st) && !WEXITSTATUS(st) && near(g.vlen, 1.5, 0.1), "it ends by itself when its time is out", "%x %.3f", st, g.vlen);

		argv[10] = "0";
		posix_spawn(&p, g_zyrec, NULL, NULL, argv, environ);
		usleep(1500000);
		kill(p, SIGTERM);
		waitpid(p, &st, 0);
		read_back(j.out, &g);
		ck(WIFEXITED(st) && !WEXITSTATUS(st) && g.ok && g.vlen > 0.8, "a power-off saves it", "%x %.3f", st, g.vlen);
		kill(cap, SIGTERM);
		waitpid(cap, NULL, 0);
		close(s);
		unlink(last);
	}

	printf("the size, by how full the GPU is\n");
	for (int i = 0; i < 3; i++) {
		static const char *const busy[] = { "9", "2", "9" };
		const char *saved;

		/* Full; with room; and full, but over before that was known */
		setenv("ZYCAP_FAKE_BUSY", busy[i], 1);
		cap = capture_start("nv12");
		s = screen();
		screen_says(s, CAP_CLEAR);
		start_system(&j, "size.mp4");
		usleep(i == 2 ? 120000 : 3400000);
		r = stop(&j, 0);
		saved = strstr(j.said, "SAVED");
		ms = -1;
		if (saved) sscanf(saved, "SAVED\tms=%lf", &ms);
		read_back(j.out, &g);
		if (i == 2) {
			ck(r == 0 && g.ok && g.w == 320 && ms > 0 && ms < 600, "stopped before it is known: a whole file", "exit %d, %d, %s", r, g.w, j.said);
		} else if (i == 1) {
			ck(r == 0 && g.w == 320 && g.h == 240 && !strstr(j.said, "HALF"), "room: the panel's size", "%dx%d, %s", g.w, g.h, j.said);
			flashes(&g, 2);
		} else {
			ck(r == 0 && g.w == 160 && g.h == 120 && !strncmp(j.said, "HALF\n", 5), "full: half of each side, and it says so", "%dx%d, %s", g.w, g.h, j.said);
			ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01), "the panel's shape", "%d:%d", g.sar_n, g.sar_d);
			ck(ms > 3000 && ms < 3700 && near(g.vlen, g.alen, 0.05), "from its first moment, the one before that was known", "%.0f, %.3f %.3f", ms, g.vlen, g.alen);
			ck(near(g.y0, 66, 3) && near(g.u0, 147, 3) && near(g.v0, 112, 3), "the first picture made smaller is the picture", "%u %u %u", g.y0, g.u0, g.v0);
			flashes(&g, 2);
		}
		kill(cap, SIGTERM);
		waitpid(cap, NULL, 0);
		close(s);
	}
	unsetenv("ZYCAP_FAKE_BUSY");

	printf("the core\n");
	{
		static const int even[] = { 40, 38, 41, 30 }, one[] = { 90, 60, 20, 60 };

		ck(core_pick(even, 4, -1) == 3, "at first the one the others leave most of", "%d", core_pick(even, 4, -1));
		ck(core_pick(even, 4, 0) == 0, "not from one to another that is much the same", "%d", core_pick(even, 4, 0));
		ck(core_pick(one, 4, 0) == 2, "but from one that a game fills", "%d", core_pick(one, 4, 0));
		ck(core_pick(one, 1, 0) == 0 && core_pick(one, 0, -1) == -1 && core_pick(one, 2, 3) == 1, "one alone, none, and one that is off", "%s", "no");
	}

	printf("no capture to join\n");
	start_system(&j, "nothing.mp4");
	r = stop(&j, -1);
	ck(r == 1 && !strncmp(j.said, "FAILED\twhy=", 11) && access(j.out, F_OK) != 0, "says so, and leaves nothing", "exit %d, %s", r, j.said);
	printf(fails ? "zyrec: %d FAILED\n" : "zyrec: ok\n", fails);
	return fails ? 1 : 0;
}

int main(int argc, char **argv)
{
	char part[600];
	struct stat st;
	double ms = -1;
	job j;
	got g;
	int r;

	if (argc == 5 && !strcmp(argv[1], "--capture")) {
		g_zyrec = argv[2];
		g_dir = argv[3];
		g_zycap = argv[4];
		snprintf(g_sock, sizeof g_sock, "%s/s", g_dir);
		signal(SIGPIPE, SIG_IGN);
		av_log_set_level(AV_LOG_ERROR);
		return system_check();
	}
	if (argc != 3) return 2;
	if (!strcmp(argv[1], "--read")) {
		av_log_set_level(AV_LOG_ERROR);
		read_back(argv[2], &g);
		if (!g.ok) return 1;
		printf("codec=%s w=%d h=%d sar=%d:%d frames=%d v=%.4f a=%.4f rate=%d longest=%.4f cover=%dx%d\n", g.h264 ? "h264" : "other", g.w, g.h, g.sar_n, g.sar_d,
		       g.frames, g.vlen, g.alen, g.rate, g.long_v, g.cw, g.ch);
		return 0;
	}
	g_zyrec = argv[1];
	g_dir = argv[2];
	signal(SIGPIPE, SIG_IGN);
	av_log_set_level(AV_LOG_ERROR);

	printf("a Super Nintendo game's: 256x224 RGB565 at 60.0988, sound at 32040.5, shown 4:3\n");
	start(&j, "snes.mp4", 32040.5, 60.0988, 4.0 / 3, NULL);
	play(&j, 5, 256, 224, RECP_RGB565, NULL, 0, 0, 0);
	snprintf(part, sizeof part, "%s/.snes.mp4.part", g_dir);
	for (int i = 0; i < 100 && !exists(part); i++) usleep(20000);
	ck(exists(part) && !exists(j.out), "written under a name nothing lists", "%d %d", exists(part), exists(j.out));
	{
		const int fd = open(part, O_RDONLY);

		ck(fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) != 0, "and locked while it is", "not locked");
		close(fd);
	}
	r = stop(&j, (int64_t)(5 * j.rate));
	sscanf(j.said, "SAVED\tms=%lf", &ms);
	ck(r == 0 && near(ms, 5000, 2), "saved, and says how long it is", "exit %d, %s", r, j.said);
	ck(exists(j.out) && !exists(part), "in its place, the other name gone", "%d %d", exists(j.out), exists(part));
	snprintf(part, sizeof part, "%s/.snes.mp4.list", g_dir);
	ck(!exists(part), "and its list", "still there");
	read_back(j.out, &g);
	/* What a browser, a phone and a chat all play: MPEG-4 Part 2 has no picture in most browsers */
	ck(g.h264 && g.avcc && (g.profile == 66 || g.profile == 77 || g.profile == 100) && g.level <= 41 && g.pix == AV_PIX_FMT_YUV420P,
	   "H.264 that anything plays", "H.264 %d, its head %d, profile %d, level %d, format %d", g.h264, g.avcc, g.profile, g.level, g.pix);
	ck(g.late == 0 && g.key > 1.9 && g.key < 2.1, "each picture after the one before, a key one every two seconds", "%d late, %.3f s", g.late, g.key);
	ck(g.ok && g.w == 256 && g.h == 224, "the game's own size", "%dx%d", g.w, g.h);
	ck(near((double)g.w * g.sar_n / g.sar_d / g.h, 4.0 / 3, 0.01), "in the shape the screen shows it at", "%d:%d", g.sar_n, g.sar_d);
	ck(g.frames == (int)(5 * 60.0988 + 0.5), "every frame", "%d", g.frames);
	ck(near(g.vlen, 5, 0.02) && near(g.alen, 5, 0.03) && near(g.vlen, g.alen, 0.05), "five seconds of both, within 50 ms",
	   "picture %.3f, sound %.3f", g.vlen, g.alen);
	ck(near(g.hz, 440, 6), "the tone is the tone", "%.1f Hz", g.hz);
	together(&g, 4, 60.0988);
	/* 0x204060 in BT.601 at studio range: 71, 147, 108 */
	ck(near(g.y0, 71, 4) && near(g.u0, 147, 4) && near(g.v0, 108, 4), "the colors are the colors", "%u %u %u", g.y0, g.u0, g.v0);
	/* Of 1, 2 and 4 seconds the last two are kept, and the older of them is
	 * the cover: the flash at 2 s */
	ck(g.cw == 256 && g.ch == 224 && g.crgb == 0xffffff, "a cover, the frame at 2 s at the game's size", "%dx%d %06x", g.cw, g.ch, g.crgb);

	printf("frames that never came, and a third of a second of sound\n");
	start(&j, "dropped.mp4", 44100, 60, 4.0 / 3, NULL);
	play(&j, 4, 320, 240, RECP_RGB565, one_in_three, 1.3, 1.65, 0);
	r = stop(&j, 4 * 44100);
	read_back(j.out, &g);
	/* One more than came: the last picture said again at the end, where it
	 * was one of the dropped */
	ck(r == 0 && (g.frames == 160 || g.frames == 161), "the others are there", "exit %d, %d", r, g.frames);
	ck(near(g.vlen, 4, 0.02) && near(g.vlen, g.alen, 0.05), "and as long as it was", "%.3f %.3f", g.vlen, g.alen);
	together(&g, 3, 60);

	printf("a frame twice the size from the middle on, and pixels of 4 bytes\n");
	start(&j, "size.mp4", 48000, 50, 4.0 / 3, NULL);
	play(&j, 4, 256, 224, RECP_XRGB8888, NULL, 0, 0, 1.5);
	r = stop(&j, 4 * 48000);
	read_back(j.out, &g);
	ck(r == 0 && g.w == 256 && g.h == 224 && g.frames == 200, "one file of the first size, every frame in it", "exit %d %dx%d, %d", r, g.w, g.h, g.frames);
	together(&g, 3, 50);

	printf("nothing on the screen when the cover's turn comes\n");
	{
		static const struct { const char *file, *what; double s, dark0, dark1; unsigned from, to; } dark[] = {
			/* 1, 2, 4 and 8 seconds have their turn, and 4's is the cover */
			{ "dark.mp4",  "the picture that comes after, not the black", 10, 3.9, 4.5, 0x80, 0xff },
			{ "long.mp4",  "however long that takes",                     10, 3.9, 6.5, 0x80, 0xff },
			{ "short.mp4", "a recording of a second that starts black",   1, 0, 0.4, 0x40, 0xff },
			{ "black.mp4", "all of it black, a black one",                3, 0, 9, 0, 0 },
		};

		for (size_t i = 0; i < sizeof dark / sizeof *dark; i++) {
			g_scene.on = true;
			g_scene.dark0 = dark[i].dark0;
			g_scene.dark1 = dark[i].dark1;
			start(&j, dark[i].file, 32000, 60, 4.0 / 3, NULL);
			play(&j, dark[i].s, 256, 224, RECP_XRGB8888, NULL, 0, 0, 0);
			r = stop(&j, (int64_t)(dark[i].s * 32000));
			read_back(j.out, &g);
			ck(r == 0 && g.cw == 256 && g.ch == 224 && (g.crgb & 0xff) >= dark[i].from && (g.crgb & 0xff) <= dark[i].to,
			   dark[i].what, "exit %d %dx%d %06x", r, g.cw, g.ch, g.crgb);
		}
		g_scene.on = false;
	}

	printf("odd sides, and a picture that stands still\n");
	start(&j, "odd.mp4", 22050, 59.94, 4.0 / 3, NULL);
	play(&j, 3, 257, 243, RECP_RGB565, all_but_first, 0, 0, 0);
	r = stop(&j, 3 * 22050);
	read_back(j.out, &g);
	ck(r == 0 && g.w == 258 && g.h == 244, "made even", "exit %d %dx%d", r, g.w, g.h);
	ck(g.cw == 257 && g.ch == 243 && g.crgb == 0x204062, "its cover the frame itself", "%dx%d %06x", g.cw, g.ch, g.crgb);
	ck(g.frames == 2 && near(g.vlen, 3, 0.02) && near(g.vlen, g.alen, 0.05), "the one frame is there to the end",
	   "%d frames, %.3f %.3f", g.frames, g.vlen, g.alen);

	printf("Diatom gone with no word\n");
	start(&j, "gone.mp4", 32000, 60, 1, NULL);
	play(&j, 2, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	r = stop(&j, -1);
	read_back(j.out, &g);
	ck(r == 0 && g.ok && near(g.vlen, 2, 0.02) && near(g.alen, 2, 0.05), "what came is a whole file", "exit %d, %.3f %.3f", r, g.vlen, g.alen);
	ck(near((double)g.w * g.sar_n / (g.sar_d ? g.sar_d : 1) / g.h, 1, 0.01), "a square one", "%d:%d", g.sar_n, g.sar_d);

	cut_short();

	printf("a card with no room left\n");
	start(&j, "full.mp4", 32000, 60, 1, "999999999999999999");
	play(&j, 2, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	r = stop(&j, 64000);
	ck(r == 1 && !strncmp(j.said, "FULL\nFAILED\twhy=", 16), "says so, and there is no recording of one frame", "exit %d, %s", r, j.said);
	ck(access(j.out, F_OK) != 0, "nor a file", "%s", j.out);

	printf("a fault in the middle\n");
	start(&j, "fault.mp4", 32000, 60, 1, NULL);
	play(&j, 5, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	message(&j, RECP_FRAME, -1, NULL, 0, NULL, 0);
	r = stop(&j, 5 * 32000);
	read_back(j.out, &g);
	ck(r == 0 && !strncmp(j.said, "SAVED\tms=", 9), "what there is of it is saved, and said to be", "exit %d, %s", r, j.said);
	ck(g.ok && g.vlen > 3.5 && g.vlen < 5.1 && near(g.vlen, g.alen, 0.15), "to a second before it", "%.3f %.3f", g.vlen, g.alen);
	r = in_folder();
	start(&j, "early.mp4", 32000, 60, 1, NULL);
	play(&j, 0.3, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
	message(&j, RECP_FRAME, -1, NULL, 0, NULL, 0);
	ck(stop(&j, 32000) == 1 && !strncmp(j.said, "FAILED\twhy=", 11) && in_folder() == r, "a third of a second of it: none, and nothing left", "%s, %d files, not %d", j.said, in_folder(), r);

	printf("a card that takes no more, all of a sudden\n");
	most_a_file(12000000);
	start(&j, "stuck.mp4", 32000, 60, 1, NULL);
	most_a_file(0);
	noise(&j, 20);
	r = stop(&j, 20 * 32000);
	read_back(j.out, &g);
	ck(r == 0 && !strncmp(j.said, "SAVED\tms=", 9), "what it took is saved, and said to be", "exit %d, %s", r, j.said);
	ck(g.ok && size_of(j.out) > 9000000 && size_of(j.out) <= 12000000 && near(g.vlen, g.alen, 0.15), "whole", "%.3f %.3f, %lld bytes", g.vlen, g.alen, (long long)size_of(j.out));

	printf("a file as large as one can be\n");
	g_most_bytes = "6000000";
	start(&j, "big.mp4", 32000, 60, 1, NULL);
	noise(&j, 20);
	r = stop(&j, 20 * 32000);
	read_back(j.out, &g);
	ck(r == 0 && !strncmp(j.said, "BIG\nSAVED\tms=", 13), "says so and is saved", "exit %d, %s", r, j.said);
	ck(g.ok && g.vlen > 0.5 && g.vlen < 15 && near(g.vlen, g.alen, 0.15), "whole, and it ends where it was said", "%.3f %.3f", g.vlen, g.alen);
	ck(size_of(j.out) > 1000000 && size_of(j.out) < 6000000, "and is no larger, its index and all", "%lld bytes", (long long)size_of(j.out));
	g_most_bytes = "0";

	printf("no place to write, and nothing to\n");
	r = in_folder();
	{
		char blocked[600];
		int fd;

		snprintf(blocked, sizeof blocked, "%s/blocked", g_dir);
		if ((fd = open(blocked, O_CREAT | O_WRONLY, 0644)) >= 0) close(fd);
		start(&j, "blocked/x.mp4", 32000, 60, 1, NULL);
		play(&j, 0.2, 160, 144, RECP_RGB565, NULL, 0, 0, 0);
		ck(stop(&j, 6400) == 1 && !strncmp(j.said, "FAILED\twhy=", 11), "says so", "%s", j.said);
		unlink(blocked);
	}
	start(&j, "none.mp4", 32000, 60, 1, NULL);
	ck(stop(&j, 0) == 1 && !strncmp(j.said, "FAILED\twhy=", 11), "a recording of no frame is none", "%s", j.said);
	ck(in_folder() == r, "and leaves nothing", "%d files, not %d", in_folder(), r);

	printf("a game that will not press small: noise, 20 s\n");
	start(&j, "noise.mp4", 32000, 60, 1, NULL);
	noise(&j, 20);
	r = stop(&j, 20 * 32000);
	stat(j.out, &st);
	printf("       %.1f MB a minute, %s", (double)st.st_size * 3 / 1e6, strstr(j.said, "SAVED"));
	ck(r == 0 && st.st_size > 0, "is still a file", "exit %d", r);
	/* 173 MB a minute at the quantizer it starts with; its coarsest is a few seconds away */
	ck((double)st.st_size * 3 / 1e6 < 60, "that comes down to size in seconds", "%.1f MB a minute", (double)st.st_size * 3 / 1e6);

	printf("noise for 5 s, then a calm picture\n");
	start(&j, "calm.mp4", 32000, 60, 1, NULL);
	{
		static uint16_t px[256 * 224];
		static int q[30 * 60];
		const recp_frame f = { 256, 224, RECP_RGB565, 0 };
		unsigned s = 1;
		int n, top = 0, jump = 0;

		for (int i = 0; i < 30 * 60; i++) {
			for (int k = 0; k < 256 * 224; k++)
				px[k] = i < 5 * 60 ? (uint16_t)((s = s * 1103515245u + 12345u) >> 16)
				                   : (uint16_t)(((k % 256 + i / 4) / 16 + k / 256 / 16) % 2 ? 0x2d7f : 0x1b0a);
			message(&j, RECP_FRAME, (int64_t)(i * 32000.0 / 60), &f, sizeof f, px, sizeof px);
		}
		r = stop(&j, 30 * 32000);
		n = read_q(j.out, q, 30 * 60);
		for (int i = 0; i < n; i++) {
			if (i < 5 * 60 && q[i] > top) top = q[i];
			if (i > 5 * 60 + 5 && abs(q[i] - q[i - 1]) > jump) jump = abs(q[i] - q[i - 1]);
		}
		ck(r == 0 && n == 30 * 60, "every picture says its quantizer", "%d of %d", n, 30 * 60);
		ck(top == 42, "the noise makes it as coarse as it gets", "%d", top);
		ck(jump == 1, "and it is finer again a step at a time, none to be seen", "a step of %d", jump);
		ck(n > 0 && q[n - 1] == 20, "until it is as fine as it gets", "%d", n ? q[n - 1] : -1);
	}

	printf("a DS game's two screens and a PSP's size\n");
	{
		static const struct { const char *file; int w, h; } big[] = { { "ds.mp4", 256, 384 }, { "psp.mp4", 480, 272 }, { "ps1.mp4", 640, 480 } };

		for (size_t i = 0; i < sizeof big / sizeof *big; i++) {
			start(&j, big[i].file, 44100, 60, (double)big[i].w / big[i].h, NULL);
			play(&j, 2.5, big[i].w, big[i].h, RECP_XRGB8888, NULL, 0, 0, 0);
			r = stop(&j, (int64_t)(2.5 * 44100));
			read_back(j.out, &g);
			ck(r == 0 && g.w == big[i].w && g.h == big[i].h && g.frames == 150 && g.level <= 41, big[i].file, "exit %d %dx%d, %d, level %d", r,
			   g.w, g.h, g.frames, g.level);
		}
	}

	printf(fails ? "zyrec: %d FAILED\n" : "zyrec: ok\n", fails);
	return fails ? 1 : 0;
}
