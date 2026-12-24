/* SPDX-License-Identifier: GPL-3.0-only */
/* See mp4.h. */
#include "mp4.h"

#include <errno.h>
#include <string.h>
#include <sys/types.h>
#include <unistd.h>

/* ---- bytes --------------------------------------------------------------- */

void mp4_to(mp4_out *o, int fd, int64_t at)
{
	o->fd = fd;
	o->at = at;
	o->n = 0;
	o->bad = false;
}

bool mp4_flush(mp4_out *o)
{
	const uint8_t *p = o->b;
	int64_t to = o->at - o->n;

	while (o->n && !o->bad) {
		const ssize_t k = pwrite(o->fd, p, (size_t)o->n, (off_t)to);

		if (k < 0 && errno == EINTR) continue;
		if (k <= 0) {
			o->bad = true;
			break;
		}
		p += k;
		to += k;
		o->n -= (int)k;
	}
	o->n = 0;
	return !o->bad;
}

void mp4_put(mp4_out *o, const void *p, size_t n)
{
	const uint8_t *s = p;

	while (n && !o->bad) {
		const size_t room = sizeof o->b - (size_t)o->n, k = n < room ? n : room;

		memcpy(o->b + o->n, s, k);
		s += k;
		n -= k;
		o->n += (int)k;
		o->at += (int64_t)k;
		if (o->n == (int)sizeof o->b) mp4_flush(o);
	}
}

static void be16(mp4_out *o, uint32_t v) { mp4_put(o, (uint8_t[]){ (uint8_t)(v >> 8), (uint8_t)v }, 2); }
static void be32(mp4_out *o, uint32_t v) { mp4_put(o, (uint8_t[]){ (uint8_t)(v >> 24), (uint8_t)(v >> 16), (uint8_t)(v >> 8), (uint8_t)v }, 4); }
static void name(mp4_out *o, const char *four) { mp4_put(o, four, 4); }
static void zero(mp4_out *o, int n) { while (n-- > 0) mp4_put(o, "", 1); }
static void box(mp4_out *o, uint32_t size, const char *four) { be32(o, size); name(o, four); }

void mp4_begin(mp4_out *o)
{
	box(o, 32, "ftyp");
	name(o, "isom");
	be32(o, 0x200);
	mp4_put(o, "isomiso2avc1mp41", 16);
	box(o, 8, "free");
	box(o, 0, "mdat");              /* to the file's end, until there is an index */
}

/* ---- the rows ------------------------------------------------------------ */

void mp4_read(mp4_reader *r, const mp4_rows *of, int64_t i)
{
	r->of = *of;
	r->i = i;
	r->n = r->k = 0;
	r->bad = false;
}

bool mp4_next(mp4_reader *r, mp4_row *to)
{
	if (r->k == r->n) {
		const int64_t left = r->of.n - r->i, most = (int64_t)(sizeof r->b / sizeof *r->b);
		const size_t want = (size_t)(left < most ? left : most) * sizeof *r->b;

		if (left <= 0 || r->bad) return false;
		if (pread(r->of.fd, r->b, want, (off_t)(r->of.from + r->i * (int64_t)sizeof *r->b)) != (ssize_t)want) {
			r->bad = true;
			return false;
		}
		r->n = (int)(want / sizeof *r->b);
		r->k = 0;
		r->i += r->n;
	}
	*to = r->b[r->k++];
	return true;
}

/* ---- the tables ---------------------------------------------------------- */

/* A table is fed every row and makes its lines from them: into `o`, or for
 * their number alone with none, so what is counted is what is written */
typedef enum { STTS, STSS, STSC, STSZ, STCO, TABLES } table_kind;
static const struct { const char *name; int line, more; } TABLE[TABLES] = {
	{ "stts", 8, 0 }, { "stss", 4, 0 }, { "stsc", 12, 0 }, { "stsz", 4, 4 }, { "stco", 4, 0 },
};

typedef struct {
	table_kind kind;
	uint32_t   stream;
	int64_t    lines;
	/* where it is */
	int64_t    n, pts, dur, run, chunks;
	int64_t    first;
	uint32_t   in_chunk, was;
	bool       in;                  /* the row before was of this stream: the chunk goes on */
} table;

static void times(table *t, mp4_out *o, int64_t dur)
{
	if (t->run && dur != t->dur) {
		if (o) be32(o, (uint32_t)t->run), be32(o, (uint32_t)t->dur);
		t->lines++;
		t->run = 0;
	}
	t->dur = dur;
	t->run++;
}

static void chunk_over(table *t, mp4_out *o)
{
	if (!t->in) return;
	t->in = false;
	t->chunks++;
	if (t->in_chunk != t->was) {
		if (o) be32(o, (uint32_t)t->chunks), be32(o, t->in_chunk), be32(o, 1);
		t->lines++;
		t->was = t->in_chunk;
	}
	t->in_chunk = 0;
}

static void feed(table *t, mp4_out *o, const mp4_row *r)
{
	if (r->stream != t->stream) {
		if (t->kind == STSC) chunk_over(t, o);
		t->in = false;
		return;
	}
	switch (t->kind) {
	case STTS:
		if (t->n) times(t, o, r->pts - t->pts);
		t->pts = r->pts;
		break;
	case STSS:
		if (!r->key) break;
		if (o) be32(o, (uint32_t)(t->n + 1));
		t->lines++;
		break;
	case STSC:
		t->in_chunk++;
		break;
	case STSZ:
		if (o) be32(o, r->size);
		t->lines++;
		break;
	case STCO:
		if (t->in) break;
		if (o) be32(o, (uint32_t)r->at);
		t->lines++;
		break;
	case TABLES: break;
	}
	if (!t->n) t->first = r->pts;
	t->in = true;
	t->n++;
}

/* `last`: how long the stream's last one is */
static void fed(table *t, mp4_out *o, int64_t last)
{
	if (t->kind == STSC) chunk_over(t, o);
	if (t->kind != STTS || !t->n) return;
	times(t, o, last);
	if (o) be32(o, (uint32_t)t->run), be32(o, (uint32_t)t->dur);
	t->lines++;
}

static uint32_t table_size(const table *t) { return (uint32_t)(16 + TABLE[t->kind].more + t->lines * TABLE[t->kind].line); }

typedef struct {
	table   t[TABLES];
	int64_t start, media, last;     /* its first time, its length, its last one's: its own clock */
	int64_t shown;                  /* the movie's clock: how long it is to be seen or heard */
	uint32_t trak, mdia, minf, stbl, stsd, edts;
} track;

/* False where the file cannot be read */
static bool put_table(mp4_out *o, const mp4_rows *rows, const table *counted, int64_t last)
{
	table t = { .kind = counted->kind, .stream = counted->stream };
	mp4_reader in;
	mp4_row r;

	box(o, table_size(counted), TABLE[t.kind].name);
	be32(o, 0);
	if (t.kind == STSZ) be32(o, 0);         /* no one size for all */
	be32(o, (uint32_t)counted->lines);
	mp4_read(&in, rows, 0);
	while (mp4_next(&in, &r)) feed(&t, o, &r);
	fed(&t, o, last);
	return !in.bad && t.lines == counted->lines;
}

/* ---- the boxes ----------------------------------------------------------- */

#define ESDS(is) (uint32_t)(12 + 5 + 3 + 5 + 13 + 5 + (is)->a_head + 5 + 1)

/* A descriptor's kind and length, the length in the four bytes every writer uses */
static void desc(mp4_out *o, int tag, uint32_t n)
{
	mp4_put(o, (uint8_t[]){ (uint8_t)tag, 0x80 | (n >> 21 & 127), 0x80 | (n >> 14 & 127), 0x80 | (n >> 7 & 127), n & 127 }, 5);
}

static void stsd(mp4_out *o, const mp4_is *is, uint32_t stream, uint32_t size, const uint8_t *head)
{
	box(o, size, "stsd");
	be32(o, 0);
	be32(o, 1);
	if (stream == MP4_PICTURE) {
		box(o, size - 16, "avc1");
		zero(o, 6);
		be16(o, 1);
		zero(o, 16);
		be16(o, (uint32_t)is->w);
		be16(o, (uint32_t)is->h);
		be32(o, 0x480000);
		be32(o, 0x480000);
		be32(o, 0);
		be16(o, 1);
		zero(o, 32);
		be16(o, 0x18);
		be16(o, 0xffff);
		box(o, (uint32_t)(8 + is->v_head), "avcC");
		mp4_put(o, head, (size_t)is->v_head);
		/* As the picture's own head says it: BT.601, 16 to 235 */
		box(o, 19, "colr");
		name(o, "nclx");
		be16(o, 2);
		be16(o, 2);
		be16(o, 6);
		zero(o, 1);
		box(o, 16, "pasp");
		be32(o, (uint32_t)is->sar_n);
		be32(o, (uint32_t)is->sar_d);
		return;
	}
	box(o, size - 16, "mp4a");
	zero(o, 6);
	be16(o, 1);
	zero(o, 8);
	be16(o, 2);
	be16(o, 16);
	be32(o, 0);
	be32(o, (uint32_t)is->rate << 16);
	box(o, ESDS(is), "esds");
	be32(o, 0);
	desc(o, 3, ESDS(is) - 17);
	be16(o, 2);
	zero(o, 1);
	desc(o, 4, (uint32_t)(13 + 5 + is->a_head));
	mp4_put(o, (uint8_t[]){ 0x40, 0x15, 0, 0, 0 }, 5);
	be32(o, (uint32_t)is->bits);
	be32(o, (uint32_t)is->bits);
	desc(o, 5, (uint32_t)is->a_head);
	mp4_put(o, head, (size_t)is->a_head);
	desc(o, 6, 1);
	mp4_put(o, (uint8_t[]){ 2 }, 1);
}

static void matrix(mp4_out *o)
{
	static const uint32_t m[9] = { 0x10000, 0, 0, 0, 0x10000, 0, 0, 0, 0x40000000 };

	for (int i = 0; i < 9; i++) be32(o, m[i]);
}

static bool put_track(mp4_out *o, const mp4_rows *rows, const mp4_is *is, const track *k, uint32_t stream, const uint8_t *head)
{
	const bool pic = stream == MP4_PICTURE;
	bool ok = true;

	box(o, k->trak, "trak");
	box(o, 92, "tkhd");
	be32(o, 3);                     /* on, and in the movie */
	zero(o, 8);
	be32(o, stream + 1);
	be32(o, 0);
	be32(o, (uint32_t)k->shown);
	zero(o, 8);
	be32(o, pic ? 0 : 1);           /* one layer, and the sounds are each other's stand-ins */
	be32(o, pic ? 0 : 0x1000000);   /* full loudness */
	matrix(o);
	be32(o, pic ? (uint32_t)((int64_t)is->w * is->sar_n * 65536 / is->sar_d) : 0);
	be32(o, pic ? (uint32_t)is->h << 16 : 0);

	/* What to play of it: past the encoder's lead-in, and after nothing
	 * where it begins later than the file */
	box(o, k->edts, "edts");
	box(o, k->edts - 8, "elst");
	be32(o, 0);
	be32(o, k->start > 0 ? 2 : 1);
	if (k->start > 0) {
		const int64_t wait = pic ? k->start : k->start * is->v_tick / is->rate;

		be32(o, (uint32_t)wait);
		be32(o, UINT32_MAX);
		be32(o, 0x10000);
		be32(o, (uint32_t)(k->shown - wait));
		be32(o, 0);
	} else {
		be32(o, (uint32_t)k->shown);
		be32(o, (uint32_t)-k->start);
	}
	be32(o, 0x10000);

	box(o, k->mdia, "mdia");
	box(o, 32, "mdhd");
	zero(o, 12);
	be32(o, (uint32_t)(pic ? is->v_tick : is->rate));
	be32(o, (uint32_t)k->media);
	be16(o, 0x55c4);                /* no language */
	be16(o, 0);
	box(o, 45, "hdlr");
	zero(o, 8);
	name(o, pic ? "vide" : "soun");
	zero(o, 12);
	mp4_put(o, pic ? "VideoHandler" : "SoundHandler", 13);
	box(o, k->minf, "minf");
	if (pic) {
		box(o, 20, "vmhd");
		be32(o, 1);
		zero(o, 8);
	} else {
		box(o, 16, "smhd");
		zero(o, 8);
	}
	box(o, 36, "dinf");
	box(o, 28, "dref");
	be32(o, 0);
	be32(o, 1);
	box(o, 12, "url ");
	be32(o, 1);                     /* in this file */
	box(o, k->stbl, "stbl");
	stsd(o, is, stream, k->stsd, head);
	for (int i = 0; i < TABLES; i++)
		if (pic || i != STSS) ok = ok && put_table(o, rows, &k->t[i], k->last);
	return ok;
}

static void put_cover(mp4_out *o, const uint8_t *png, uint32_t n)
{
	const uint32_t data = 16 + n, covr = 8 + data, ilst = 8 + covr, meta = 12 + 33 + ilst;

	box(o, 8 + meta, "udta");
	box(o, meta, "meta");
	be32(o, 0);
	box(o, 33, "hdlr");
	zero(o, 8);
	name(o, "mdir");
	name(o, "appl");
	zero(o, 9);
	box(o, ilst, "ilst");
	box(o, covr, "covr");
	box(o, data, "data");
	be32(o, 14);                    /* a PNG */
	be32(o, 0);
	mp4_put(o, png, n);
}

bool mp4_end(int fd, const mp4_rows *rows, const mp4_is *is, const uint8_t *v, const uint8_t *a, const uint8_t *cover, size_t n_cover)
{
	const uint32_t udta = cover ? (uint32_t)(8 + 12 + 33 + 8 + 8 + 16 + n_cover) : 0;
	track k[2] = { 0 };
	int64_t data = 0, end = 0, all = 0, moov = 8 + 108 + udta, sound;
	mp4_reader in;
	mp4_out o;
	mp4_row r;

	for (uint32_t s = 0; s < 2; s++)
		for (int i = 0; i < TABLES; i++) k[s].t[i] = (table){ .kind = (table_kind)i, .stream = s };
	mp4_read(&in, rows, 0);
	while (mp4_next(&in, &r)) {
		if (r.stream > MP4_SOUND) return false;
		if (!end) data = r.at;
		end = r.at + r.size;
		k[r.stream].last = r.dur;
		for (uint32_t s = 0; s < 2; s++)
			for (int i = 0; i < TABLES; i++) feed(&k[s].t[i], NULL, &r);
	}
	if (in.bad || data < MP4_HEAD || !k[MP4_PICTURE].t[STTS].n) return false;
	sound = k[MP4_SOUND].t[STTS].n ? (k[MP4_SOUND].t[STTS].pts + k[MP4_SOUND].last) * is->v_tick / is->rate : 0;
	if (sound - k[MP4_PICTURE].t[STTS].pts > k[MP4_PICTURE].last) k[MP4_PICTURE].last = sound - k[MP4_PICTURE].t[STTS].pts;
	for (uint32_t s = 0; s < 2; s++) {
		track *t = &k[s];
		int64_t stop;

		if (!t->t[STTS].n) continue;
		t->start = t->t[STTS].first;
		stop = t->t[STTS].pts + t->last;
		t->media = stop - t->start;
		t->shown = s == MP4_PICTURE ? stop : stop * is->v_tick / is->rate;
		if (t->shown > all) all = t->shown;
		t->stsd = (uint32_t)(16 + (s == MP4_PICTURE ? 86 + 8 + is->v_head + 19 + 16 : 36 + (int)ESDS(is)));
		t->stbl = 8 + t->stsd;
		for (int i = 0; i < TABLES; i++) {
			fed(&t->t[i], NULL, t->last);
			if (s == MP4_PICTURE || i != STSS) t->stbl += table_size(&t->t[i]);
		}
		t->minf = 8 + (s == MP4_PICTURE ? 20 : 16) + 36 + t->stbl;
		t->mdia = 8 + 32 + 45 + t->minf;
		t->edts = 8 + 16 + (t->start > 0 ? 24 : 12);
		t->trak = 8 + 92 + t->edts + t->mdia;
		moov += t->trak;
	}
	/* Every length and place here has 32 bits (MP4_MOST) */
	if (end + moov > MP4_MOST + 4095 || all > UINT32_MAX) return false;

	/* What is past the last packet is no part of it */
	if (ftruncate(fd, (off_t)end) != 0) return false;
	mp4_to(&o, fd, end);
	box(&o, (uint32_t)moov, "moov");
	box(&o, 108, "mvhd");
	zero(&o, 12);
	be32(&o, (uint32_t)is->v_tick);
	be32(&o, (uint32_t)all);
	be32(&o, 0x10000);
	be16(&o, 0x100);
	zero(&o, 10);
	matrix(&o);
	zero(&o, 24);
	be32(&o, 3);
	for (uint32_t s = 0; s < 2; s++)
		if (k[s].trak && !put_track(&o, rows, is, &k[s], s, s == MP4_PICTURE ? v : a)) return false;
	if (cover) put_cover(&o, cover, (uint32_t)n_cover);
	if (!mp4_flush(&o) || o.at != end + moov) return false;
	mp4_to(&o, fd, data - 8);
	box(&o, (uint32_t)(end - data + 8), "mdat");
	return mp4_flush(&o);
}
