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

#include <libavutil/channel_layout.h>
#include <libavutil/mem.h>

static const char MAGIC[8] = "zyrec 1";

typedef struct {
	int64_t  at, pts;
	uint32_t size, dur;
	uint32_t stream, key;
} row;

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

/* ---- the streams --------------------------------------------------------- */

static bool head_of(AVCodecParameters *cp, const uint8_t *head, int n)
{
	if (!n) return true;
	if (!(cp->extradata = av_mallocz((size_t)n + AV_INPUT_BUFFER_PADDING_SIZE))) return false;
	memcpy(cp->extradata, head, (size_t)n);
	cp->extradata_size = n;
	return true;
}

bool cut_streams(AVFormatContext *f, const cut_head *c, const uint8_t *v_head, const uint8_t *a_head)
{
	const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
	AVStream *v = avformat_new_stream(f, NULL), *a = avformat_new_stream(f, NULL), *s;

	if (!v || !a || !head_of(v->codecpar, v_head, c->v_head) || !head_of(a->codecpar, a_head, c->a_head)) return false;
	v->codecpar->codec_type = AVMEDIA_TYPE_VIDEO;
	v->codecpar->codec_id = AV_CODEC_ID_H264;
	v->codecpar->profile = v_head[1];
	v->codecpar->level = v_head[3];
	v->codecpar->format = AV_PIX_FMT_YUV420P;
	v->codecpar->width = c->w;
	v->codecpar->height = c->h;
	v->codecpar->color_range = AVCOL_RANGE_MPEG;
	v->codecpar->color_space = AVCOL_SPC_SMPTE170M;
	v->codecpar->sample_aspect_ratio = v->sample_aspect_ratio = (AVRational){ c->sar_n, c->sar_d };
	v->avg_frame_rate = (AVRational){ c->fps_n, c->fps_d };
	v->time_base = (AVRational){ 1, c->v_tick };
	a->codecpar->codec_type = AVMEDIA_TYPE_AUDIO;
	a->codecpar->codec_id = AV_CODEC_ID_AAC;
	a->codecpar->format = AV_SAMPLE_FMT_FLTP;
	a->codecpar->profile = c->profile;
	a->codecpar->bit_rate = c->bits;
	a->codecpar->sample_rate = c->rate;
	a->codecpar->frame_size = c->frame;
	a->codecpar->initial_padding = c->padding;
	av_channel_layout_copy(&a->codecpar->ch_layout, &stereo);
	a->time_base = (AVRational){ 1, c->rate };
	if (!c->cover_w) return true;
	/* Its picture is written last */
	if (!(s = avformat_new_stream(f, NULL))) return false;
	s->codecpar->codec_type = AVMEDIA_TYPE_VIDEO;
	s->codecpar->codec_id = AV_CODEC_ID_PNG;
	s->codecpar->width = c->cover_w;
	s->codecpar->height = c->cover_h;
	s->codecpar->format = AV_PIX_FMT_RGB24;
	s->disposition = AV_DISPOSITION_ATTACHED_PIC;
	s->time_base = (AVRational){ 1, c->v_tick };
	return true;
}

/* ---- the list, as the recording goes ------------------------------------- */

struct cut {
	int   file, list;
	char  name[1300];
	row  *now, *due;                /* taken, and handed to the card's thread */
	int   n_now, cap_now, n_due, cap_due;
	bool  end, bad;
	pthread_t       th;
	pthread_mutex_t mu;
	pthread_cond_t  cv;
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
	row *mine = NULL;
	int n, cap = 0;

	pthread_mutex_lock(&c->mu);
	for (;;) {
		row *r;
		int k;

		while (!c->n_due && !c->end) pthread_cond_wait(&c->cv, &c->mu);
		if (c->end) break;
		r = c->due, k = c->cap_due;
		n = c->n_due;
		c->due = mine, c->cap_due = cap, c->n_due = 0;
		mine = r, cap = k;
		pthread_mutex_unlock(&c->mu);
		/* A list with a row missing says no more than up to there */
		if (!c->bad && (fdatasync(c->file) != 0 || !put_all(c->list, mine, (size_t)n * sizeof *mine) || fdatasync(c->list) != 0)) {
			c->bad = true;
			fprintf(stderr, "zyrec: the list: %s\n", strerror(errno));
		}
		pthread_mutex_lock(&c->mu);
	}
	pthread_mutex_unlock(&c->mu);
	free(mine);
	return NULL;
}

cut *cut_open(const char *part, int file, const cut_head *h, const uint8_t *v_head, const uint8_t *a_head)
{
	cut_head k = *h;
	cut *c = calloc(1, sizeof *c);

	if (!c) return NULL;
	c->file = file;
	c->list = -1;
	memcpy(k.magic, MAGIC, sizeof k.magic);
	pthread_mutex_init(&c->mu, NULL);
	pthread_cond_init(&c->cv, NULL);
	if (k.v_head <= HEAD_MOST && k.a_head <= HEAD_MOST && list_name(part, c->name, sizeof c->name) &&
	    (c->list = open(c->name, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) >= 0 && put_all(c->list, &k, sizeof k) &&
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

static bool room(row **r, int *cap, int n)
{
	row *b;

	if (n <= *cap) return true;
	if (!(b = realloc(*r, (size_t)n * 2 * sizeof *b))) return false;
	*r = b;
	*cap = n * 2;
	return true;
}

void cut_row(cut *c, int stream, int64_t at, const AVPacket *p, int size)
{
	if (!c || !room(&c->now, &c->cap_now, c->n_now + 1)) return;
	c->now[c->n_now++] = (row){ .at = at, .pts = p->pts, .size = (uint32_t)size, .dur = (uint32_t)p->duration,
	                            .stream = (uint32_t)stream, .key = (p->flags & AV_PKT_FLAG_KEY) != 0 };
}

void cut_give(cut *c)
{
	if (!c || !c->n_now) return;
	pthread_mutex_lock(&c->mu);
	/* A card still busy with the last ones gets these with the next */
	if (room(&c->due, &c->cap_due, c->n_due + c->n_now)) {
		memcpy(c->due + c->n_due, c->now, (size_t)c->n_now * sizeof *c->now);
		c->n_due += c->n_now;
		c->n_now = 0;
		pthread_cond_signal(&c->cv);
	}
	pthread_mutex_unlock(&c->mu);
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

static uint8_t *bytes_at(int fd, const row *r)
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
static uint32_t *key_picture(int fd, const row *r, const cut_head *h, const uint8_t *head, int *lit)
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
static uint32_t *cover_of(int fd, const row *r, int n, const cut_head *h, const uint8_t *head)
{
	enum { TRIES = 8, LIT = 40 };
	uint32_t *best = NULL;
	int most = -1, tries = 0;

	for (int pass = 0; pass < 2 && !best; pass++)
		for (int i = pass ? 0 : n / 4; i < n && tries < TRIES && most < LIT; i++) {
			uint32_t *px;
			int lit = 0;

			if (r[i].stream || !r[i].key) continue;
			tries++;
			px = key_picture(fd, &r[i], h, head, &lit);
			if (px && lit > most) {
				free(best);
				best = px;
				most = lit;
			} else {
				free(px);
			}
		}
	return best;
}

/* ---- a cut one made whole ------------------------------------------------ */

/* The file under the muxer. What is in [from, to) is there already, and what
 * the muxer writes of it is not looked at: its packets are empty. */
typedef struct { int fd; int64_t at, from, to, end; } under;

static bool put_at(int fd, const uint8_t *p, int64_t n, int64_t at)
{
	while (n > 0) {
		const ssize_t k = pwrite(fd, p, (size_t)n, (off_t)at);

		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) return false;
		p += k;
		at += k;
		n -= k;
	}
	return true;
}

#if LIBAVFORMAT_VERSION_MAJOR >= 61
static int under_write(void *o, const uint8_t *b, int n)
#else
static int under_write(void *o, uint8_t *b, int n)
#endif
{
	under *u = o;
	const int64_t a = u->at, z = a + n;

	if (a < u->from && !put_at(u->fd, b, (z < u->from ? z : u->from) - a, a)) return AVERROR(EIO);
	if (z > u->to) {
		const int64_t s = a > u->to ? a : u->to;

		if (!put_at(u->fd, b + (s - a), z - s, s)) return AVERROR(EIO);
	}
	u->at = z;
	if (z > u->end) u->end = z;
	return n;
}

static int64_t under_seek(void *o, int64_t to, int whence)
{
	under *u = o;

	if (whence == AVSEEK_SIZE) return u->end;
	if (whence == SEEK_CUR) to += u->at;
	else if (whence == SEEK_END) to += u->end;
	else if (whence != SEEK_SET) return AVERROR(EINVAL);
	return to < 0 ? AVERROR(EINVAL) : (u->at = to);
}

/* A packet as the encoders make one. A picture is parts, each with its length
 * before it; sound is never all zeros, what a card has where it was not
 * written. */
static bool whole(int fd, const row *r)
{
	uint8_t b[16] = { 0 };
	int64_t at = 0;

	if (r->stream) {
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
static int rows_whole(int fd, const row *r, int n)
{
	struct stat st;
	int64_t last[2] = { INT64_MIN, INT64_MIN };
	int k = 0;

	if (fstat(fd, &st) != 0) return 0;
	for (; k < n; k++) {
		if (r[k].stream > 1 || !r[k].size || r[k].size > ROW_MOST || r[k].at < 0 || r[k].at + r[k].size > st.st_size ||
		    (k && r[k].at != r[k - 1].at + r[k - 1].size) || r[k].pts <= last[r[k].stream])
			break;
		last[r[k].stream] = r[k].pts;
	}
	n = k;
	for (k = n > LOOK_BACK ? n - LOOK_BACK : 0; k < n; k++)
		if (!whole(fd, &r[k])) break;
	return k;
}

static bool write_whole(int fd, const row *r, int n, const cut_head *h, const uint8_t *head)
{
	enum { BUF = 32768 };
	under u = { .fd = fd, .from = r[0].at, .to = r[n - 1].at + r[n - 1].size };
	AVFormatContext *f = NULL;
	AVPacket *p = av_packet_alloc();
	uint32_t *cover = cover_of(fd, r, n, h, head);
	uint8_t *none = NULL, *b = av_malloc(BUF);
	int64_t sound = 0;
	uint32_t most = 0;
	bool ok = false;
	int last = -1;

	for (int i = 0; i < n; i++) {
		if (r[i].size > most) most = r[i].size;
		if (r[i].stream) sound = av_rescale(r[i].pts + r[i].dur, h->v_tick, h->rate);
		else last = i;
	}
	/* What is past the last whole one is no part of it, before anything is written there */
	if (last < 0 || !p || !b || !(none = calloc(1, (size_t)most + AV_INPUT_BUFFER_PADDING_SIZE)) || ftruncate(fd, (off_t)u.to) != 0) goto out;
	u.end = u.to;
	if (avformat_alloc_output_context2(&f, NULL, "mp4", NULL) < 0 || !cut_streams(f, h, head, head + h->v_head)) goto out;
	if (!(f->pb = avio_alloc_context(b, BUF, 1, &u, NULL, under_write, under_seek))) goto out;
	b = NULL;
	f->flags |= AVFMT_FLAG_CUSTOM_IO;
	if (avformat_write_header(f, NULL) < 0) goto out;
	for (int i = 0; i < n; i++) {
		if (avio_tell(f->pb) != r[i].at) goto out;
		p->data = none;
		p->size = (int)r[i].size;
		p->stream_index = (int)r[i].stream;
		p->pts = p->dts = r[i].pts;
		p->duration = r[i].dur;
		p->flags = r[i].key ? AV_PKT_FLAG_KEY : 0;
		/* The last picture stays as long as there is sound */
		if (i == last && sound - r[i].pts > p->duration) p->duration = sound - r[i].pts;
		if (av_write_frame(f, p) < 0) goto out;
	}
	av_packet_unref(p);
	if (avio_tell(f->pb) != u.to) goto out;
	if (cover && cut_png(cover, h->w, h->h, p)) {
		p->stream_index = 2;
		p->pts = p->dts = 0;
		p->flags |= AV_PKT_FLAG_KEY;
		if (av_write_frame(f, p) < 0) goto out;
	}
	ok = av_write_trailer(f) >= 0;
	avio_flush(f->pb);
	ok = ok && f->pb->error >= 0 && fsync(fd) == 0;
out:
	av_packet_free(&p);
	if (f) {
		if (f->pb) av_freep(&f->pb->buffer);
		avio_context_free(&f->pb);
		avformat_free_context(f);
	}
	av_free(b);
	free(none);
	free(cover);
	return ok;
}

void cut_none(const char *part)
{
	char name[1300];

	if (list_name(part, name, sizeof name)) unlink(name);
}

int cut_finish(const char *part, long *ms, long *frames)
{
	char name[1300];
	uint8_t *b = NULL;
	struct stat st;
	cut_head h;
	size_t from;
	int64_t shown = 0;
	long pictures = 0;
	row *r = NULL;
	int fd = open(part, O_RDWR | O_CLOEXEC | O_NOFOLLOW), l = -1, n = 0, rc = 1;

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
	from = sizeof h + (size_t)h.v_head + (size_t)h.a_head;
	if ((size_t)st.st_size <= from || st.st_size > INT32_MAX) goto out;
	n = (int)(((size_t)st.st_size - from) / sizeof *r);
	if (!n) goto out;
	rc = 2;
	if (!(b = malloc((size_t)(h.v_head + h.a_head))) || !(r = malloc((size_t)n * sizeof *r)) ||
	    read(l, b, (size_t)(h.v_head + h.a_head)) != h.v_head + h.a_head || pread(l, r, (size_t)n * sizeof *r, (off_t)from) != (ssize_t)((size_t)n * sizeof *r))
		goto out;
	rc = 1;
	n = rows_whole(fd, r, n);
	if (!n || r[0].stream || !r[0].key) goto out;
	/* Less than a second is no recording */
	for (int i = 0; i < n; i++)
		if (!r[i].stream) shown = r[i].pts + r[i].dur - r[0].pts, pictures++;
	if (shown < h.v_tick) goto out;
	if (ms) *ms = (long)(shown * 1000 / h.v_tick);
	if (frames) *frames = pictures;
	rc = 2;
	/* A second try, after this one is cut short too, takes the same rows: what
	 * is past them is written over from here on */
	h.cover_w = h.w;
	h.cover_h = h.h;
	if (ftruncate(l, (off_t)(from + (size_t)n * sizeof *r)) == 0 && fsync(l) == 0 && write_whole(fd, r, n, &h, b)) rc = 0;
out:
	fprintf(stderr, "zyrec: %s: %d packet(s), %s\n", part, n, rc == 1 ? "too little to finish" : rc ? "not finished" : "finished");
	if (l >= 0) close(l);
	close(fd);
	free(b);
	free(r);
	return rc;
}
