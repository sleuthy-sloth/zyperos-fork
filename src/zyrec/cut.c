/* SPDX-License-Identifier: GPL-3.0-only */
/* See cut.h. */
#include "cut.h"
#include "../recproto.h"

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>

#include <libavutil/mem.h>

static const char MAGIC[8] = "zyrec 1";

/* The most a codec's head is, and a row: a frame of the largest size, raw */
#define HEAD_MOST 4096
#define ROW_MOST  (RECP_MAX_SIDE * RECP_MAX_SIDE * 4u)
/* As far back as the card is not taken at its word: rows of a minute */
#define LOOK_BACK 8192

#ifdef __APPLE__
#define fdatasync fsync
#endif

static bool list_name(const char *part, char *to, size_t n)
{
	const size_t k = strlen(part), e = sizeof RECP_PART - 1;

	return k > e && !strcmp(part + k - e, RECP_PART) && snprintf(to, n, "%.*s%s", (int)(k - e), part, RECP_LIST) < (int)n;
}

/* ---- the list, as the recording goes ------------------------------------- */

struct cut {
	int   file, list;
	char  name[1300];
	mp4_row *now, *due;             /* taken, and handed to the card's thread */
	int   n_now, cap_now, n_due, cap_due;
	int64_t from, rows;             /* where they begin, and all there ever were */
	bool  end, busy, bad;
	pthread_t       th;
	pthread_mutex_t mu;
	pthread_cond_t  cv, idle;
};

static bool put_all(int fd, const void *p, size_t n)
{
	const uint8_t *s = p;

	while (n) {
		const ssize_t k = write(fd, s, n);

		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		s += k;
		n -= (size_t)k;
	}
	return true;
}

static void *card_thread(void *arg)
{
	cut *c = arg;
	mp4_row *mine = NULL;
	int n, cap = 0;

	pthread_mutex_lock(&c->mu);
	for (;;) {
		mp4_row *r;
		int k;
		bool ok;

		while (!c->n_due && !c->end) pthread_cond_wait(&c->cv, &c->mu);
		if (c->end) break;
		r = c->due, k = c->cap_due;
		n = c->n_due;
		c->due = mine, c->cap_due = cap, c->n_due = 0;
		mine = r, cap = k;
		c->busy = true;
		ok = !c->bad;
		pthread_mutex_unlock(&c->mu);
		/* A list with a row missing says no more than up to there */
		if (ok && (fdatasync(c->file) != 0 || !put_all(c->list, mine, (size_t)n * sizeof *mine) || fdatasync(c->list) != 0)) {
			fprintf(stderr, "zyrec: the list: %s\n", strerror(errno));
			ok = false;
		}
		pthread_mutex_lock(&c->mu);
		c->bad = !ok;
		c->busy = false;
		pthread_cond_signal(&c->idle);
	}
	pthread_mutex_unlock(&c->mu);
	free(mine);
	return NULL;
}

cut *cut_open(const char *part, int file, const mp4_is *is, const uint8_t *v_head, const uint8_t *a_head)
{
	mp4_is k = *is;
	cut *c = calloc(1, sizeof *c);

	if (!c) return NULL;
	c->file = file;
	c->list = -1;
	memcpy(k.magic, MAGIC, sizeof k.magic);
	pthread_mutex_init(&c->mu, NULL);
	pthread_cond_init(&c->cv, NULL);
	pthread_cond_init(&c->idle, NULL);
	c->from = (int64_t)sizeof k + k.v_head + k.a_head;
	if (k.v_head <= HEAD_MOST && k.a_head <= HEAD_MOST && list_name(part, c->name, sizeof c->name) &&
	    (c->list = open(c->name, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) >= 0 && put_all(c->list, &k, sizeof k) &&
	    put_all(c->list, v_head, (size_t)k.v_head) && put_all(c->list, a_head, (size_t)k.a_head) &&
	    pthread_create(&c->th, NULL, card_thread, c) == 0)
		return c;
	fprintf(stderr, "zyrec: no list beside the file: %s\n", strerror(errno));
	if (c->list >= 0) {
		close(c->list);
		unlink(c->name);
	}
	free(c);
	return NULL;
}

static bool room(mp4_row **r, int *cap, int n)
{
	mp4_row *b;

	if (n <= *cap) return true;
	if (!(b = realloc(*r, (size_t)n * 2 * sizeof *b))) return false;
	*r = b;
	*cap = n * 2;
	return true;
}

void cut_row(cut *c, const mp4_row *r)
{
	c->rows++;
	if (room(&c->now, &c->cap_now, c->n_now + 1)) c->now[c->n_now++] = *r;
	else c->rows = INT64_MIN;       /* one is missing: cut_all says so */
}

int64_t cut_rows(const cut *c) { return c->rows; }

bool cut_give(cut *c)
{
	bool ok;

	pthread_mutex_lock(&c->mu);
	/* A card still busy with the last ones gets these with the next */
	if (c->n_now && room(&c->due, &c->cap_due, c->n_due + c->n_now)) {
		memcpy(c->due + c->n_due, c->now, (size_t)c->n_now * sizeof *c->now);
		c->n_due += c->n_now;
		c->n_now = 0;
		pthread_cond_signal(&c->cv);
	}
	ok = !c->bad && c->rows >= 0;
	pthread_mutex_unlock(&c->mu);
	return ok;
}

bool cut_all(cut *c, mp4_rows *to)
{
	struct stat st;
	bool ok = cut_give(c) && !c->n_now;

	pthread_mutex_lock(&c->mu);
	while (c->n_due || c->busy) pthread_cond_wait(&c->idle, &c->mu);
	ok = ok && !c->bad;
	pthread_mutex_unlock(&c->mu);
	*to = (mp4_rows){ .fd = c->list, .from = c->from, .n = c->rows };
	return ok && fstat(c->list, &st) == 0 && (int64_t)st.st_size == c->from + c->rows * (int64_t)sizeof(mp4_row);
}

void cut_none(const char *part)
{
	char name[1300];

	if (list_name(part, name, sizeof name)) unlink(name);
}

void cut_close(cut *c, bool gone)
{
	if (!c) return;
	pthread_mutex_lock(&c->mu);
	c->end = true;
	pthread_cond_signal(&c->cv);
	pthread_mutex_unlock(&c->mu);
	pthread_join(c->th, NULL);
	close(c->list);
	if (gone) unlink(c->name);
	free(c->now);
	free(c->due);
	free(c);
}

/* ---- the cover ----------------------------------------------------------- */

bool cut_png(const uint32_t *px, int w, int h, AVPacket *to)
{
	const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_PNG);
	AVCodecContext *c = NULL;
	AVFrame *f = NULL;
	bool ok = false;

	if (!codec || !(c = avcodec_alloc_context3(codec)) || !(f = av_frame_alloc())) goto out;
	c->width = f->width = w;
	c->height = f->height = h;
	c->pix_fmt = AV_PIX_FMT_RGB24;
	f->format = AV_PIX_FMT_RGB24;
	c->time_base = (AVRational){ 1, 1 };
	c->thread_count = 1;
	if (av_frame_get_buffer(f, 0) < 0 || avcodec_open2(c, codec, NULL) < 0) goto out;
	for (int y = 0; y < h; y++) {
		const uint32_t *s = px + (size_t)y * (size_t)w;
		uint8_t *d = f->data[0] + (ptrdiff_t)y * f->linesize[0];

		for (int x = 0; x < w; x++, d += 3) {
			d[0] = (uint8_t)(s[x] >> 16);
			d[1] = (uint8_t)(s[x] >> 8);
			d[2] = (uint8_t)s[x];
		}
	}
	ok = avcodec_send_frame(c, f) >= 0 && avcodec_receive_packet(c, to) >= 0;
out:
	av_frame_free(&f);
	avcodec_free_context(&c);
	return ok;
}

static uint8_t *bytes_at(int fd, const mp4_row *r)
{
	uint8_t *b = calloc(1, (size_t)r->size + AV_INPUT_BUFFER_PADDING_SIZE);

	if (b && pread(fd, b, r->size, (off_t)r->at) == (ssize_t)r->size) return b;
	free(b);
	return NULL;
}

static uint32_t rgb(int y, int u, int v)
{
	const int c = 298 * (y - 16), d = u - 128, e = v - 128;
	const int r = (c + 409 * e + 128) >> 8, g = (c - 100 * d - 208 * e + 128) >> 8, b = (c + 516 * d + 128) >> 8;

#define SIDE(x) (uint32_t)((x) < 0 ? 0 : (x) > 255 ? 255 : (x))
	return SIDE(r) << 16 | SIDE(g) << 8 | SIDE(b);
#undef SIDE
}

/* The key picture `r`, w by h; NULL where it does not decode. `*lit` is how
 * far its brightest is from its darkest. */
static uint32_t *key_picture(int fd, const mp4_row *r, const mp4_is *h, const uint8_t *head, int *lit)
{
	const AVCodec *codec = avcodec_find_decoder(AV_CODEC_ID_H264);
	AVCodecContext *c = codec ? avcodec_alloc_context3(codec) : NULL;
	AVPacket *p = av_packet_alloc();
	AVFrame *f = av_frame_alloc();
	uint8_t *b = bytes_at(fd, r);
	uint32_t *px = NULL;
	int lo = 255, hi = 0;

	if (!c || !p || !f || !b) goto out;
	if (!(c->extradata = av_mallocz((size_t)h->v_head + AV_INPUT_BUFFER_PADDING_SIZE))) goto out;
	memcpy(c->extradata, head, (size_t)h->v_head);
	c->extradata_size = h->v_head;
	c->thread_count = 1;
	p->data = b;
	p->size = (int)r->size;
	p->flags = AV_PKT_FLAG_KEY;
	if (avcodec_open2(c, codec, NULL) < 0 || avcodec_send_packet(c, p) < 0 || avcodec_send_packet(c, NULL) < 0 ||
	    avcodec_receive_frame(c, f) < 0 || f->width != h->w || f->height != h->h ||
	    (f->format != AV_PIX_FMT_YUV420P && f->format != AV_PIX_FMT_YUVJ420P) || !(px = malloc((size_t)h->w * (size_t)h->h * 4)))
		goto out;
	for (int y = 0; y < h->h; y++)
		for (int x = 0; x < h->w; x++) {
			const int l = f->data[0][y * f->linesize[0] + x];

			if (l < lo) lo = l;
			if (l > hi) hi = l;
			px[(size_t)y * (size_t)h->w + (size_t)x] =
				rgb(l, f->data[1][(y / 2) * f->linesize[1] + x / 2], f->data[2][(y / 2) * f->linesize[2] + x / 2]);
		}
	*lit = hi - lo;
out:
	if (p) p->data = NULL, p->size = 0;
	av_packet_free(&p);
	av_frame_free(&f);
	avcodec_free_context(&c);
	free(b);
	return px;
}

/* A picture from a quarter of the way in, or one of the next with something
 * to see where that is black or one color (a fade) */
static uint32_t *cover_of(int fd, const mp4_rows *rows, const mp4_is *h, const uint8_t *head)
{
	enum { TRIES = 8, LIT = 40 };
	uint32_t *best = NULL;
	int most = -1, tries = 0;

	for (int pass = 0; pass < 2 && !best; pass++) {
		mp4_reader in;
		mp4_row r;

		mp4_read(&in, rows, pass ? 0 : rows->n / 4);
		while (tries < TRIES && most < LIT && mp4_next(&in, &r)) {
			uint32_t *px;
			int lit = 0;

			if (r.stream != MP4_PICTURE || !r.key) continue;
			tries++;
			px = key_picture(fd, &r, h, head, &lit);
			if (px && lit > most) {
				free(best);
				best = px;
				most = lit;
			} else {
				free(px);
			}
		}
	}
	return best;
}

/* ---- a cut one made whole ------------------------------------------------ */

/* A packet as the encoders make one. A picture is parts, each with its length
 * before it; sound is never all zeros, what a card has where it was not
 * written. */
static bool whole(int fd, const mp4_row *r)
{
	uint8_t b[16] = { 0 };
	int64_t at = 0;

	if (r->stream != MP4_PICTURE) {
		const size_t n = r->size < sizeof b ? r->size : sizeof b;

		if (pread(fd, b, n, (off_t)r->at) != (ssize_t)n) return false;
		for (size_t i = 0; i < n; i++)
			if (b[i]) return true;
		return false;
	}
	while (at < r->size) {
		if (r->size - at < 5 || pread(fd, b, 5, (off_t)(r->at + at)) != 5) return false;
		/* A part's first byte is its kind, 0 is none, and its top bit is never set */
		if (!(b[4] & 31) || b[4] & 128) return false;
		at += 4 + ((int64_t)b[0] << 24 | b[1] << 16 | b[2] << 8 | b[3]);
	}
	return at == r->size;
}

/* How many of the rows are of packets that are there */
static int64_t rows_whole(int fd, const mp4_rows *of)
{
	struct stat st;
	int64_t last[2] = { INT64_MIN, INT64_MIN }, next = -1, n = 0, k;
	mp4_rows good = *of;
	mp4_reader in;
	mp4_row r;

	if (fstat(fd, &st) != 0) return 0;
	mp4_read(&in, of, 0);
	for (; mp4_next(&in, &r); n++) {
		if (r.stream > MP4_SOUND || !r.size || r.size > ROW_MOST || r.at < MP4_HEAD || r.at + r.size > st.st_size ||
		    (next >= 0 && r.at != next) || r.pts <= last[r.stream])
			break;
		last[r.stream] = r.pts;
		next = r.at + r.size;
	}
	good.n = n;
	k = n > LOOK_BACK ? n - LOOK_BACK : 0;
	mp4_read(&in, &good, k);
	for (; k < n && mp4_next(&in, &r); k++)
		if (!whole(fd, &r)) break;
	return k;
}

int cut_finish(const char *part, long *ms, long *frames)
{
	char name[1300];
	uint8_t *b = NULL;
	uint32_t *cover = NULL;
	AVPacket *png = NULL;
	struct stat st;
	mp4_is h;
	mp4_rows rows = { 0 };
	mp4_reader in;
	mp4_row r;
	int64_t first = 0, shown = 0;
	long pictures = 0;
	int fd = open(part, O_RDWR | O_CLOEXEC | O_NOFOLLOW), l = -1, rc = 1;

	if (fd < 0) return 1;
	if (flock(fd, LOCK_EX | LOCK_NB) != 0) {
		close(fd);
		return 3;
	}
	if (!list_name(part, name, sizeof name) || (l = open(name, O_RDWR | O_CLOEXEC | O_NOFOLLOW)) < 0 || fstat(l, &st) != 0 ||
	    read(l, &h, sizeof h) != (ssize_t)sizeof h || memcmp(h.magic, MAGIC, sizeof h.magic) ||
	    h.v_head < 7 || h.v_head > HEAD_MOST || h.a_head < 2 || h.a_head > HEAD_MOST || h.w < 2 || h.h < 2 ||
	    h.w > (int)RECP_MAX_SIDE + 2 || h.h > (int)RECP_MAX_SIDE + 2 || h.v_tick < 1 || h.rate < 1 || h.sar_n < 1 || h.sar_d < 1)
		goto out;
	rows = (mp4_rows){ .fd = l, .from = (int64_t)sizeof h + h.v_head + h.a_head };
	rows.n = (st.st_size - rows.from) / (int64_t)sizeof(mp4_row);
	if (rows.n < 1) goto out;
	rc = 2;
	if (!(b = malloc((size_t)(h.v_head + h.a_head))) || !(png = av_packet_alloc()) ||
	    read(l, b, (size_t)(h.v_head + h.a_head)) != h.v_head + h.a_head)
		goto out;
	rc = 1;
	rows.n = rows_whole(fd, &rows);
	mp4_read(&in, &rows, 0);
	for (int64_t i = 0; mp4_next(&in, &r); i++) {
		if (!i && (r.stream != MP4_PICTURE || !r.key)) goto out;
		if (!i) first = r.pts;
		if (r.stream != MP4_PICTURE) continue;
		pictures++;
		shown = r.pts + r.dur - first;
	}
	/* Less than a second is no recording */
	if (!in.bad && shown < h.v_tick) goto out;
	rc = 2;
	if (in.bad) goto out;
	if (ms) *ms = (long)(shown * 1000 / h.v_tick);
	if (frames) *frames = pictures;
	cover = cover_of(fd, &rows, &h, b);
	if (cover && !cut_png(cover, h.w, h.h, png)) av_packet_unref(png);
	/* A second try, after this one is cut short too, takes the same rows: what
	 * is past them is written over from here on */
	if (ftruncate(l, (off_t)(rows.from + rows.n * (int64_t)sizeof r)) == 0 && fsync(l) == 0 &&
	    mp4_end(fd, &rows, &h, b, b + h.v_head, png->size ? png->data : NULL, (size_t)png->size) && fsync(fd) == 0)
		rc = 0;
out:
	fprintf(stderr, "zyrec: %s: %lld packet(s), %s\n", part, (long long)rows.n, rc == 1 ? "too little to finish" : rc ? "not finished" : "finished");
	if (l >= 0) close(l);
	close(fd);
	av_packet_free(&png);
	free(cover);
	free(b);
	return rc;
}
