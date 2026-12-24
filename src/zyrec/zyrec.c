/* SPDX-License-Identifier: GPL-3.0-only */
/* zyrec: a game's picture and sound into a video file (DESIGN.md 11.61).
 *
 * Diatom runs one for the length of a recording and hands it each frame and
 * the sound as they are (src/recproto.h). This converts them, encodes them
 * (H.264 with libx264, h264.h; AAC with FFmpeg's own, which every image has
 * for MP4) and writes the MP4. A program of its own, beside mp4d and for its reason:
 * Diatom links no FFmpeg, the encoder has a core of its own, and one that
 * crashes ends no game.
 *
 *     zyrec --out FILE.mp4 --rate HZ --fps N --aspect A [--min-free BYTES]
 *     zyrec --finish .FILE.mp4.part     (one that was cut short, cut.h)
 *
 * --rate is the core's sound, frames a second, a fraction of one too; --fps
 * its pictures; --aspect the shape the screen shows them at, width over
 * height. What comes in is on descriptor 3 (RECP_FD), and what it says too.
 *
 * THE QUALITY is a quantizer, the same for every block of a frame, and not a
 * rate control: that is a pass over the picture this does without. A
 * recording that takes more than its share of the card gets a coarser one the
 * next second, and a finer one again, a step a second, when it takes less
 * (step_quality).
 *
 * THE COVER is a frame from between a quarter and a half of the way in, or
 * the first after it with something to see where that one is black (a fade
 * between two screens) or one flat color, in
 * the file as a song's cover is (the `covr` atom), a PNG at the game's own
 * size: Album's tile and the pop-up show it, and decode no video for it
 * (src/vidstill.h).
 *
 * Below the game in every way: a nice of 5, one thread, no descriptor of
 * Diatom's kept, and a card slow to write is this process's to wait for. */
#include "../recproto.h"
#include "cut.h"
#include "h264.h"
#include "picture.h"

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/audio_fifo.h>
#include <libavutil/channel_layout.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>

/* The clock the picture is written on, in ticks a second */
#define TICKS 48000

/* A keyframe this often, seconds */
#define KEY_S 2

/* The quantizer, H.264's (6 more is half the size): where it starts, and its
 * ends. At 22 a game's picture is 44 dB from what it was, its pixels' edges
 * clean. */
#define Q_START 22
#define Q_MIN   20
#define Q_MAX   42
/* A recording's share of the card, bits a pixel shown: a Super Nintendo
 * game's 256x224 at 60 a second is 860 kbit/s, 6.5 MB a minute */
#define SHARE_BPP 0.25

#define SOUND_BITS 96000

static struct {
	/* asked for */
	const char *out;
	char        part[1200];
	double      rate, fps, aspect;
	unsigned long long min_free;

	AVFormatContext *fmt;
	h264            *vc;
	AVCodecContext  *ac;
	AVStream        *vs, *as, *cs;
	cut_head         is;      /* what the streams are */
	cut             *cut;
	AVPacket        *pkt;
	bool             open, header;
	int              lock;

	pic      pic;
	AVFrame *vf;              /* the last picture, as the encoder takes it */
	int64_t  vpts;            /* the last picture's time, ticks */
	long     frames;
	int      q;
	int64_t  q_from, q_bytes; /* the second under way: when it began, and its bytes */

	SwrContext  *swr;
	AVAudioFifo *fifo;
	AVFrame     *af;
	uint8_t     *abuf[2];
	int          acap;
	int64_t      sound_at;    /* the sound taken so far, the core's frames */
	int64_t      apts;        /* the sound encoded so far, the file's frames */

	/* The cover's two candidates: the frame at each doubling of the time */
	struct { uint32_t *px; int w, h; bool have; int shows; } still[2];
	int64_t still_next;       /* ticks: the next doubling */
	int64_t still_until;      /* and how long a better frame takes the last one's place */

	int64_t end;              /* the latest `at` seen */
	int64_t space_next;       /* when the card's room is looked at next, ticks */
	bool    full, failed;
	char    why[160];
} Z = { .lock = -1 };

static void say(const char *fmt, ...)
{
	char line[512];
	va_list ap;
	int n;

	va_start(ap, fmt);
	n = vsnprintf(line, sizeof line - 1, fmt, ap);
	va_end(ap);
	if (n < 0) return;
	if (n > (int)sizeof line - 2) n = (int)sizeof line - 2;
	fprintf(stderr, "zyrec: %.*s\n", n, line);
	line[n++] = '\n';
	/* Diatom gone: the file is still finished, with nobody to tell */
	if (send(RECP_FD, line, (size_t)n, 0) < 0) return;
}

/* The first thing that went wrong, said once; nothing is taken after it */
static bool fail(const char *what, int err)
{
	char e[96] = "";

	if (Z.failed) return false;
	Z.failed = true;
	if (err) av_strerror(err, e, sizeof e);
	snprintf(Z.why, sizeof Z.why, "%s%s%s", what, err ? ": " : "", e);
	return false;
}

/* ---- the file ------------------------------------------------------------ */

static void make_dirs(const char *path)
{
	char d[1200];

	snprintf(d, sizeof d, "%s", path);
	for (char *s = d + 1; *s; s++) {
		if (*s != '/') continue;
		*s = '\0';
		mkdir(d, 0755);        /* there already, or the file's open says so */
		*s = '/';
	}
}

static bool part_name(void)
{
	const char *slash = strrchr(Z.out, '/');
	const int dir = slash ? (int)(slash + 1 - Z.out) : 0;
	const int n = snprintf(Z.part, sizeof Z.part, "%.*s.%s%s", dir, Z.out, Z.out + dir, RECP_PART);

	return n > 0 && n < (int)sizeof Z.part;
}

/* A packet into the file, and into the list */
static bool put_packet(AVStream *st)
{
	const int64_t at = avio_tell(Z.fmt->pb);
	const int n = Z.pkt->size;
	int r;

	Z.pkt->stream_index = st->index;
	r = av_write_frame(Z.fmt, Z.pkt);
	if (r >= 0) cut_row(Z.cut, st->index, at, Z.pkt, n);
	av_packet_unref(Z.pkt);
	return r >= 0 || fail("write", r);
}

/* Every packet the sound's encoder has, into the file */
static bool drain_sound(void)
{
	AVStream *st = Z.as;

	for (;;) {
		int r = avcodec_receive_packet(Z.ac, Z.pkt);

		if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return true;
		if (r < 0) return fail("sound", r);
		av_packet_rescale_ts(Z.pkt, Z.ac->time_base, st->time_base);
		if (!put_packet(st)) return false;
	}
}

static bool open_video(int w, int h)
{
	const double sar = Z.aspect > 0 ? Z.aspect * h / w : 1.0;
	/* The pixels' shape, a ratio of small numbers */
	const AVRational px = fabs(sar - 1.0) < 0.01 ? (AVRational){ 1, 1 } : av_d2q(sar, 255);
	const h264_ask ask = { .w = pic_even(w), .h = pic_even(h), .sar_n = px.num, .sar_d = px.den,
	                       .fps = Z.fps, .key_s = KEY_S, .qp_min = Q_MIN, .qp_max = Q_MAX };
	const char *err;

	Z.q = Q_START;
	if (!(Z.vc = h264_open(&ask, &err))) return fail(err, 0);
	Z.is.w = ask.w;
	Z.is.h = ask.h;
	Z.is.sar_n = px.num;
	Z.is.sar_d = px.den;
	Z.is.v_tick = TICKS;
	{
		const AVRational f = av_d2q(Z.fps, 100000);

		Z.is.fps_n = f.num;
		Z.is.fps_d = f.den;
	}
	if (!(Z.vf = av_frame_alloc())) return fail("no memory", 0);
	Z.vf->format = AV_PIX_FMT_YUV420P;
	Z.vf->width = ask.w;
	Z.vf->height = ask.h;
	if (av_frame_get_buffer(Z.vf, 0) < 0) return fail("no memory", 0);
	return pic_open(&Z.pic, ask.w, ask.h) || fail("no memory", 0);
}

/* The lowest rate AAC has that keeps the core's sound, 48 kHz at most: a
 * Super Nintendo's 32040 is 32000 */
static int sound_rate(double from)
{
	static const int have[] = { 16000, 22050, 24000, 32000, 44100, 48000 };

	for (size_t i = 0; i < sizeof have / sizeof *have; i++)
		if (have[i] >= from * 0.98) return have[i];
	return 48000;
}

static bool open_sound(void)
{
	const AVCodec *codec = avcodec_find_encoder(AV_CODEC_ID_AAC);
	const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
	int r;

	if (!codec || !(Z.ac = avcodec_alloc_context3(codec))) return fail("no AAC encoder", 0);
	Z.ac->sample_fmt = AV_SAMPLE_FMT_FLTP;
	Z.ac->sample_rate = sound_rate(Z.rate);
	av_channel_layout_copy(&Z.ac->ch_layout, &stereo);
	Z.ac->bit_rate = SOUND_BITS;
	Z.ac->time_base = (AVRational){ 1, Z.ac->sample_rate };
	Z.ac->thread_count = 1;
	/* The encoder's quick search: a third of the default's time */
	av_opt_set(Z.ac->priv_data, "aac_coder", "fast", 0);
	if (Z.fmt->oformat->flags & AVFMT_GLOBALHEADER) Z.ac->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
	if ((r = avcodec_open2(Z.ac, codec, NULL)) < 0) return fail("sound", r);
	if ((r = swr_alloc_set_opts2(&Z.swr, &stereo, AV_SAMPLE_FMT_FLTP, Z.ac->sample_rate,
	                             &stereo, AV_SAMPLE_FMT_S16, (int)(Z.rate + 0.5), 0, NULL)) < 0 ||
	    (r = swr_init(Z.swr)) < 0)
		return fail("resampler", r);
	if (!(Z.fifo = av_audio_fifo_alloc(AV_SAMPLE_FMT_FLTP, 2, Z.ac->frame_size * 4)) || !(Z.af = av_frame_alloc()))
		return fail("no memory", 0);
	Z.af->format = AV_SAMPLE_FMT_FLTP;
	Z.af->sample_rate = Z.ac->sample_rate;
	Z.af->nb_samples = Z.ac->frame_size;
	av_channel_layout_copy(&Z.af->ch_layout, &stereo);
	return av_frame_get_buffer(Z.af, 0) >= 0 || fail("no memory", 0);
}

/* The file's three streams, and the list beside it for a cut one (cut.h) */
static bool open_streams(int w, int h)
{
	const uint8_t *head = h264_head(Z.vc, &Z.is.v_head);

	Z.is.rate = Z.ac->sample_rate;
	Z.is.frame = Z.ac->frame_size;
	Z.is.padding = Z.ac->initial_padding;
	Z.is.bits = (int)Z.ac->bit_rate;
	Z.is.profile = Z.ac->profile;
	Z.is.a_head = Z.ac->extradata_size;
	if (avcodec_find_encoder(AV_CODEC_ID_PNG)) {
		Z.is.cover_w = w;
		Z.is.cover_h = h;
	}
	if (!cut_streams(Z.fmt, &Z.is, head, Z.ac->extradata)) return fail("no memory", 0);
	Z.vs = Z.fmt->streams[0];
	Z.as = Z.fmt->streams[1];
	Z.cs = Z.is.cover_w ? Z.fmt->streams[2] : NULL;
	Z.cut = cut_open(Z.part, Z.lock, &Z.is, head, Z.ac->extradata);
	return true;
}

/* At the first frame, whose size is the file's */
static bool open_file(int w, int h)
{
	int r;

	Z.open = true;
	make_dirs(Z.part);
	Z.lock = open(Z.part, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (Z.lock < 0) return fail(strerror(errno), 0);
	flock(Z.lock, LOCK_EX | LOCK_NB);
	if ((r = avformat_alloc_output_context2(&Z.fmt, NULL, "mp4", Z.part)) < 0) return fail("no MP4 writer", r);
	if (!open_video(w, h) || !open_sound() || !open_streams(w, h)) return false;
	if ((r = avio_open(&Z.fmt->pb, Z.part, AVIO_FLAG_WRITE)) < 0) return fail("open", r);
	if ((r = avformat_write_header(Z.fmt, NULL)) < 0) return fail("header", r);
	Z.header = true;
	fprintf(stderr, "zyrec: %dx%d (%d:%d) %.4f fps, %.0f Hz to %d\n", w, h, Z.vs->sample_aspect_ratio.num,
	        Z.vs->sample_aspect_ratio.den, Z.fps, Z.rate, Z.ac->sample_rate);
	return true;
}

/* ---- the picture --------------------------------------------------------- */

static int64_t ticks(int64_t at) { return (int64_t)((double)at * TICKS / Z.rate + 0.5); }

/* A second's bytes against the share: coarser by what brings it back (6 steps
 * halve it), or a step finer again */
static void step_quality(int64_t now)
{
	const double s = (double)(now - Z.q_from) / TICKS;
	double most;

	if (s < 1.0) return;
	most = SHARE_BPP * Z.vf->width * Z.vf->height * Z.fps * s / 8;
	if ((double)Z.q_bytes > most * 1.15) {
		Z.q += (int)ceil(6 * log2((double)Z.q_bytes / most));
		if (Z.q > Q_MAX) Z.q = Q_MAX;
	} else if ((double)Z.q_bytes < most * 0.7 && Z.q > Q_MIN) Z.q--;
	Z.q_from = now;
	Z.q_bytes = 0;
}

/* The picture in Z.vf, shown from `pts` on */
static bool send_picture(int64_t pts)
{
	const uint8_t *p;
	bool key;
	int n;

	if (!h264_put(Z.vc, Z.vf->data, Z.vf->linesize, pts, Z.q, &p, &n, &key)) return fail("video", 0);
	Z.vpts = pts;
	Z.q_bytes += n;
	Z.pkt->data = (uint8_t *)(uintptr_t)p;   /* only read: the write is done with it as it returns */
	Z.pkt->size = n;
	Z.pkt->flags = key ? AV_PKT_FLAG_KEY : 0;
	Z.pkt->pts = Z.pkt->dts = pts;
	/* How long the last one stays: the others' ends are the next one's start */
	Z.pkt->duration = (int64_t)(TICKS / Z.fps + 0.5);
	av_packet_rescale_ts(Z.pkt, (AVRational){ 1, TICKS }, Z.vs->time_base);
	return put_packet(Z.vs);
}

static uint32_t rgb_of(const uint8_t *px, int bpp, size_t i)
{
	unsigned v;

	if (bpp == 4) return ((const uint32_t *)(const void *)px)[i];
	v = ((const uint16_t *)(const void *)px)[i];
	return ((v >> 11) * 255 / 31) << 16 | ((v >> 5 & 63) * 255 / 63) << 8 | (v & 31) * 255 / 31;
}

/* How much there is to see in a frame: how far its pixels are from their mean
 * (the standard deviation of their luma, 0 to 128), over a thousand of them.
 * Black, or any one color, is 0; a game's screen is 30 to 80, and in a fade
 * it goes down with the light. */
static int shows(const uint8_t *px, int w, int h, int bpp)
{
	enum { ACROSS = 37, DOWN = 29 };
	double sum = 0, sq = 0;

	for (int y = 0; y < DOWN; y++) {
		for (int x = 0; x < ACROSS; x++) {
			const uint32_t c = rgb_of(px, bpp, (size_t)(y * h / DOWN) * (size_t)w + (size_t)(x * w / ACROSS));
			const double l = 0.299 * (c >> 16 & 255) + 0.587 * (c >> 8 & 255) + 0.114 * (c & 255);

			sum += l;
			sq += l * l;
		}
	}
	sum /= ACROSS * DOWN;
	sq = sq / (ACROSS * DOWN) - sum * sum;
	return sq > 0 ? (int)sqrt(sq) : 0;
}

/* The least a cover shows, where the recording has any such frame */
#define SHOWS_ENOUGH 20

/* The frames kept for the cover: at 1, 2, 4, 8 ... seconds, the last two, so
 * the older of them is a quarter to a half of the way through whatever the
 * length turns out to be, and the first frame of a shorter recording.
 *
 * A frame taken as the screen was black, or in a fade, makes way for a later
 * one: for any with more to see until it shows enough, and for a second past
 * that, by when a fade is over. */
static void keep_still(const uint8_t *px, int w, int h, int bpp, int64_t now)
{
	const bool due = !Z.still[1].have || now >= Z.still_next;
	const bool poor = Z.still[1].have && Z.still[1].shows < SHOWS_ENOUGH;
	int here;
	uint32_t *d;

	if (!due && !poor && now >= Z.still_until) return;
	here = shows(px, w, h, bpp);
	/* A quarter more each time: a fade is a few copies, not one a frame */
	if (!due && here <= Z.still[1].shows * 5 / 4 + 1) return;
	/* The older one stays where the newer never showed as much */
	if (due && Z.still[1].have && !(poor && Z.still[0].have && Z.still[0].shows > Z.still[1].shows)) {
		uint32_t *was = Z.still[0].px;
		const int ww = Z.still[0].w, wh = Z.still[0].h;

		Z.still[0] = Z.still[1];
		Z.still[1].px = was;
		Z.still[1].w = ww;
		Z.still[1].h = wh;
		Z.still[1].have = false;
	}
	d = Z.still[1].px;
	if (!d || Z.still[1].w * Z.still[1].h < w * h) {
		if (!(d = realloc(d, (size_t)w * (size_t)h * 4))) return;
		Z.still[1].px = d;
	}
	for (int i = 0; i < w * h; i++) d[i] = rgb_of(px, bpp, (size_t)i);
	Z.still[1].w = w;
	Z.still[1].h = h;
	Z.still[1].have = true;
	Z.still[1].shows = here;
	if (due) Z.still_next = now < TICKS ? TICKS : now * 2;
	if (due || poor) Z.still_until = now + TICKS;
}

static bool on_frame(const recp_frame *f, const uint8_t *px, int64_t at)
{
	const int bpp = f->fmt == RECP_RGB565 ? 2 : 4;
	int64_t pts = ticks(at);

	if (!Z.open && !open_file((int)f->w, (int)f->h)) return false;
	if (Z.frames && pts <= Z.vpts) pts = Z.vpts + 1;
	pic_make(&Z.pic, px, (int)f->w, (int)f->h, bpp, Z.vf->data[0], Z.vf->linesize[0],
	         Z.vf->data[1], Z.vf->linesize[1], Z.vf->data[2], Z.vf->linesize[2]);
	keep_still(px, (int)f->w, (int)f->h, bpp, pts);
	step_quality(pts);
	Z.frames++;
	return send_picture(pts);
}

/* ---- the sound ----------------------------------------------------------- */

/* `n` more frames of the file's sound encoded, all there is with `rest` */
static bool encode_sound(bool rest)
{
	while (av_audio_fifo_size(Z.fifo) >= (rest ? 1 : Z.ac->frame_size)) {
		const int have = av_audio_fifo_size(Z.fifo), n = have < Z.ac->frame_size ? have : Z.ac->frame_size;
		int r;

		if (av_frame_make_writable(Z.af) < 0) return fail("no memory", 0);
		Z.af->nb_samples = n;
		av_audio_fifo_read(Z.fifo, (void **)Z.af->data, n);
		Z.af->pts = Z.apts;
		Z.apts += n;
		if ((r = avcodec_send_frame(Z.ac, Z.af)) < 0) return fail("sound", r);
		if (!drain_sound()) return false;
	}
	return true;
}

/* The core's sound through the resampler; NULL and 0 for what it still holds */
static bool resample(const int16_t *s, int n)
{
	const int most = swr_get_out_samples(Z.swr, n);
	const uint8_t *in[1] = { (const uint8_t *)s };
	int got;

	if (most > Z.acap) {
		for (int c = 0; c < 2; c++) {
			uint8_t *b = realloc(Z.abuf[c], (size_t)most * sizeof(float));

			if (!b) return fail("no memory", 0);
			Z.abuf[c] = b;
		}
		Z.acap = most;
	}
	if (most <= 0) return true;
	got = swr_convert(Z.swr, Z.abuf, Z.acap, s ? in : NULL, n);
	if (got < 0) return fail("resampler", got);
	return !got || av_audio_fifo_write(Z.fifo, (void **)Z.abuf, got) == got || fail("no memory", 0);
}

/* Silence up to `at`: a piece that was dropped, or the end */
static bool silence_to(int64_t at)
{
	static const int16_t quiet[2 * 1024];

	while (Z.sound_at < at) {
		const int n = at - Z.sound_at > 1024 ? 1024 : (int)(at - Z.sound_at);

		if (!resample(quiet, n)) return false;
		Z.sound_at += n;
	}
	return true;
}

static bool on_sound(const int16_t *s, int n, int64_t at)
{
	/* Before the first frame: there is no file yet, and its place is
	 * silence once there is */
	if (!Z.open) return true;
	if (!silence_to(at)) return false;
	if (at < Z.sound_at) {
		const int64_t over = Z.sound_at - at;

		if (over >= n) return true;
		s += over * 2;
		n -= (int)over;
	}
	if (!resample(s, n)) return false;
	Z.sound_at += n;
	return encode_sound(false);
}

/* ---- the card ------------------------------------------------------------ */

static bool too_full(const struct statvfs *v)
{
	return (unsigned long long)v->f_bavail * v->f_frsize < Z.min_free;
}

/* The folder the file goes in, open; -1 for none */
static int folder(void)
{
	char d[sizeof Z.part];
	char *slash;

	snprintf(d, sizeof d, "%s", Z.part);
	slash = strrchr(d, '/');
	if (slash) slash[1] = '\0';
	return open(slash ? d : ".", O_RDONLY | O_CLOEXEC);
}

/* Before there is a file: a card with no room for one gets none, not one of
 * a single frame */
static void look_first(void)
{
	struct statvfs v;
	int fd;

	make_dirs(Z.part);
	if ((fd = folder()) < 0) return;     /* the file's open says why */
	if (fstatvfs(fd, &v) == 0 && too_full(&v)) {
		Z.full = true;
		say("FULL");
	}
	close(fd);
}

static void look_at_card(int64_t now)
{
	struct statvfs v;

	if (now < Z.space_next) return;
	Z.space_next = now + TICKS;
	avio_flush(Z.fmt->pb);
	cut_give(Z.cut);
#ifdef __linux__
	/* What is written goes to the card as it comes, not all at the end */
	sync_file_range(Z.lock, 0, 0, SYNC_FILE_RANGE_WRITE);
#endif
	if (fstatvfs(Z.lock, &v) == 0 && too_full(&v)) {
		Z.full = true;
		say("FULL");
	}
}

/* ---- the end ------------------------------------------------------------- */

static bool put_cover(void)
{
	/* The older, but for one with less to see than it takes and than the
	 * newer has */
	const int i = Z.still[0].have && (Z.still[0].shows >= SHOWS_ENOUGH || Z.still[0].shows >= Z.still[1].shows) ? 0 : 1;
	bool ok;

	if (!Z.cs || !Z.still[i].have) return true;
	if (!cut_png(Z.still[i].px, Z.still[i].w, Z.still[i].h, Z.pkt)) return fail("cover", 0);
	Z.pkt->stream_index = Z.cs->index;
	Z.pkt->pts = Z.pkt->dts = 0;
	Z.pkt->flags |= AV_PKT_FLAG_KEY;
	ok = av_write_frame(Z.fmt, Z.pkt) >= 0;
	av_packet_unref(Z.pkt);
	return ok || fail("cover", 0);
}

/* The file whole and in its place */
static bool finish(void)
{
	const int64_t one = (int64_t)(TICKS / Z.fps + 0.5);
	int64_t end;
	int r, dir;

	if (Z.failed) return false;
	if (!Z.open) return fail(Z.full ? "the card is nearly full" : "no picture came", 0);
	/* Never shorter than its last picture stays */
	if (ticks(Z.end) < Z.vpts + one) Z.end = (int64_t)ceil((double)(Z.vpts + one) * Z.rate / TICKS);
	end = ticks(Z.end);
	/* A game that stands still sends no frame: the last one is said again at
	 * the end, so the picture lasts as long as the sound */
	if (end - Z.vpts > one + one / 2 && !send_picture(end - one)) return false;
	if (!silence_to(Z.end) || !resample(NULL, 0) || !encode_sound(true)) return false;
	/* The picture's encoder holds none back (h264.h) */
	if ((r = avcodec_send_frame(Z.ac, NULL)) < 0) return fail("flush", r);
	if (!drain_sound() || !put_cover()) return false;
	if ((r = av_write_trailer(Z.fmt)) < 0) return fail("trailer", r);
	Z.header = false;
	r = avio_closep(&Z.fmt->pb);
	if (r < 0) return fail("close", r);
	if (fsync(Z.lock) != 0 || rename(Z.part, Z.out) != 0) return fail(strerror(errno), 0);
	cut_close(Z.cut, true);
	Z.cut = NULL;
	/* Its name on the card too, before SAVED says it is there. A file
	 * system that syncs no folder is no failure. */
	if ((dir = folder()) >= 0) {
		(void)fsync(dir);
		close(dir);
	}
	return true;
}

/* `n` bytes, all of them; false at the end of them */
static bool take(void *to, size_t n)
{
	uint8_t *p = to;

	while (n) {
		const ssize_t got = read(RECP_FD, p, n);

		if (got < 0 && errno == EINTR) continue;
		if (got <= 0) return false;
		p += got;
		n -= (size_t)got;
	}
	return true;
}

static void run(void)
{
	uint8_t *buf = NULL;
	size_t cap = 0;
	recp_head h;

	while (take(&h, sizeof h)) {
		if (h.bytes > RECP_MAX_BYTES || h.at < 0) { fail("a message that is none", 0); break; }
		if (h.bytes > cap) {
			uint8_t *b = realloc(buf, h.bytes);

			if (!b) { fail("no memory", 0); break; }
			buf = b;
			cap = h.bytes;
		}
		if (h.bytes && !take(buf, h.bytes)) break;
		if (h.kind == RECP_END) {
			if (!Z.full && h.at > Z.end) Z.end = h.at;
			break;
		}
		/* Full: read on, so Diatom's end of it never fills, and keep nothing */
		if (Z.full) continue;
		if (h.kind == RECP_FRAME) {
			recp_frame f;

			if (h.bytes < sizeof f) { fail("a frame that is none", 0); break; }
			memcpy(&f, buf, sizeof f);
			if (!f.w || !f.h || f.w > RECP_MAX_SIDE || f.h > RECP_MAX_SIDE || f.fmt > RECP_XRGB8888 ||
			    (size_t)f.w * f.h * (f.fmt == RECP_RGB565 ? 2 : 4) != h.bytes - sizeof f) {
				fail("a frame that is none", 0);
				break;
			}
			if (h.at > Z.end) Z.end = h.at;
			on_frame(&f, buf + sizeof f, h.at);
			if (!Z.failed) look_at_card(ticks(h.at));
		} else if (h.kind == RECP_SOUND) {
			const int n = (int)(h.bytes / 4);

			if (h.at + n > Z.end) Z.end = h.at + n;
			on_sound((const int16_t *)(const void *)buf, n, h.at);
		}
		/* Over: what there is of it is seen to at once (save_rest), and
		 * this end closed, by which Diatom knows */
		if (Z.failed) break;
	}
	free(buf);
}

static long cpu_ms(void)
{
	struct rusage u;

	if (getrusage(RUSAGE_SELF, &u) != 0) return -1;
	return (long)(u.ru_utime.tv_sec + u.ru_stime.tv_sec) * 1000 + (long)(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1000;
}

/* The recording that failed, made whole from what is on the card and named, as
 * finish() would have. As cut_finish. */
static int save_rest(void)
{
	long ms = 0, frames = 0;
	struct stat st;
	int r, dir;

	cut_close(Z.cut, false);
	Z.cut = NULL;
	close(Z.lock);
	if ((r = cut_finish(Z.part, &ms, &frames))) return r;
	/* Never over a file that has the name */
	if (access(Z.out, F_OK) == 0 || rename(Z.part, Z.out) != 0) return 2;
	cut_none(Z.part);
	if ((dir = folder()) >= 0) {
		(void)fsync(dir);
		close(dir);
	}
	fprintf(stderr, "zyrec: ended by a fault, and saved: %s\n", Z.why);
	say("SAVED\tms=%ld\tframes=%ld\tbytes=%lld\tcpu_ms=%ld", ms, frames, stat(Z.out, &st) == 0 ? (long long)st.st_size : 0LL, cpu_ms());
	return 0;
}

int main(int argc, char **argv)
{
	struct stat st;
	int r = 1;

	/* What Diatom had open and exec kept is let go of: its socket to the
	 * launcher among it, whose end the launcher waits for */
	for (int fd = RECP_FD + 1; fd < 1024; fd++) close(fd);
	/* A power-off ends Diatom, and that ends this, with the file whole; a
	 * signal of its own would cut it short */
	signal(SIGTERM, SIG_IGN);
	signal(SIGINT, SIG_IGN);
	signal(SIGHUP, SIG_IGN);
	signal(SIGPIPE, SIG_IGN);
	setpriority(PRIO_PROCESS, 0, 5);
	av_log_set_level(AV_LOG_ERROR);
	if (argc == 3 && !strcmp(argv[1], "--finish")) return cut_finish(argv[2], NULL, NULL);
	for (int i = 1; i + 1 < argc; i += 2) {
		if (!strcmp(argv[i], "--out")) Z.out = argv[i + 1];
		else if (!strcmp(argv[i], "--rate")) Z.rate = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--fps")) Z.fps = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--aspect")) Z.aspect = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--min-free")) Z.min_free = strtoull(argv[i + 1], NULL, 10);
	}
	if (!Z.out || !part_name() || Z.rate < 4000 || Z.rate > 400000 || Z.fps < 1 || Z.fps > 240) {
		fprintf(stderr, "usage: zyrec --out FILE.mp4 --rate HZ --fps N --aspect A [--min-free BYTES]\n");
		return 2;
	}
	if (!(Z.pkt = av_packet_alloc())) return 1;
	look_first();
	run();
	if (finish()) {
		say("SAVED\tms=%lld\tframes=%ld\tbytes=%lld\tcpu_ms=%ld", (long long)(ticks(Z.end) * 1000 / TICKS),
		    Z.frames, stat(Z.out, &st) == 0 ? (long long)st.st_size : 0LL, cpu_ms());
		return 0;
	}
	/* Minutes of it may be there, and one write that failed is no reason to
	 * lose them. What cannot be made whole now waits for the next look at
	 * the card (src/album.c); too little to be a recording goes. */
	if (Z.open && (r = save_rest()) == 1) {
		unlink(Z.part);
		cut_none(Z.part);
	}
	if (r) say("FAILED\twhy=%s", Z.why);
	return r != 0;
}
