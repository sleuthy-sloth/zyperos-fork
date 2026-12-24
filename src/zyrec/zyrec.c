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
 *     zyrec --capture SOCKET --out FILE.mp4 --fps N [--half 0|1] [--core 1] [--min-free BYTES]
 *           [--ctl SOCKET] [--most MS]
 *     zyrec --finish .FILE.mp4.part     (one that was cut short, cut.h)
 *     zyrec --finish .FILE.mp4.part --as FILE.mp4     (and it gets its name, and SAVED is said)
 *
 * With --capture it records the whole system instead: the picture and the
 * sound are zycap's (capture.h), --fps the most a second it asks for, and
 * descriptor 3 has the RECP_END alone, and the answers.
 *
 * ITS SIZE is the panel's, or half of each side and 20 a second where a game
 * has the GPU full as it starts: a file has one size, and at the panel's such
 * a game loses a tenth of its pictures to it (God of War, Pixel 2, 640x480;
 * 4 of 100 at half, 2026-12-23). What says so is the capture's wait for the
 * GPU (cap_head.waited), a quarter of a second after it began; the sound of
 * that time is kept, and the first picture stands for it. --half 1 and 0 do not
 * look. --core 1 holds the encoder to one core (core.h).
 *
 * With --ctl there is no descriptor 3, and it is heard and stopped at a socket
 * of its own (ctl.h), or by SIGTERM; --most ends it after that long.
 *
 * It ends by itself as the card is nearly full (--min-free), and before the
 * file is larger than any card's file system takes (MP4_MOST; --most-bytes is
 * the checks').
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
#include "capture.h"
#include "core.h"
#include "ctl.h"
#include "cut.h"
#include "h264.h"
#include "mp4.h"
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

/* Between two looks at its size a file grows by less than this */
#define ROOM (4 * 1024 * 1024)
/* And its lengths have 32 bits of TICKS, a little more than a day */
#define DAY ((int64_t)24 * 3600 * TICKS)

static struct {
	/* asked for */
	const char *out;
	char        part[1200];
	double      rate, fps, aspect;
	unsigned long long min_free;
	int64_t     most_bytes;   /* the largest file */
	const char *capture;      /* zycap's socket, for a recording of the system */
	int         half;         /* -1: by the GPU's wait */
	bool        small;        /* half, by that */
	bool        hidden;       /* the last picture was the card */
	bool        core;
	const char *at_door;      /* --ctl */
	ctl         ctl;
	char        last[2048];   /* what was said last */
	int64_t     most;         /* ms, 0 for no end */

	mp4_out          to;      /* the file */
	h264            *vc;
	AVCodecContext  *ac;
	mp4_is           is;      /* what the streams are */
	cut             *cut;
	AVPacket        *pkt;
	bool             open;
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
	bool    big;              /* `full` by the file's own size, not the card's */
	char    why[160];
} Z = { .lock = -1, .half = -1 };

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
	if (Z.at_door) {
		line[n] = '\0';
		/* The last word stands alone: whose it is, and why it ended */
		if (strcmp(line, "FULL") && strcmp(line, "BIG") && strcmp(line, "HALF") && strncmp(line, "HIDDEN", 6))
			snprintf(Z.last, sizeof Z.last, "%s%s%s\tfull=%d\tbig=%d\tpath=%s", line,
			         Z.failed && !strncmp(line, "SAVED", 5) ? "\twhy=" : "", Z.failed && !strncmp(line, "SAVED", 5) ? Z.why : "",
			         Z.full, Z.big, Z.out);
		ctl_say(&Z.ctl, line);
		return;
	}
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

/* Z.pkt into the file, and into the list */
static bool put_packet(uint32_t stream)
{
	const mp4_row r = { .at = Z.to.at, .pts = Z.pkt->pts, .size = (uint32_t)Z.pkt->size, .dur = (uint32_t)Z.pkt->duration,
	                    .stream = stream, .key = (Z.pkt->flags & AV_PKT_FLAG_KEY) != 0 };

	mp4_put(&Z.to, Z.pkt->data, (size_t)Z.pkt->size);
	cut_row(Z.cut, &r);
	av_packet_unref(Z.pkt);
	return !Z.to.bad || fail("write", 0);
}

/* Every packet the sound's encoder has, into the file */
static bool drain_sound(void)
{
	for (;;) {
		int r = avcodec_receive_packet(Z.ac, Z.pkt);

		if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return true;
		if (r < 0) return fail("sound", r);
		if (!put_packet(MP4_SOUND)) return false;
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
	Z.ac->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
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

/* What the file's streams are, in the list beside it (cut.h) */
static bool open_list(void)
{
	const uint8_t *head = h264_head(Z.vc, &Z.is.v_head);

	Z.is.rate = Z.ac->sample_rate;
	Z.is.frame = Z.ac->frame_size;
	Z.is.padding = Z.ac->initial_padding;
	Z.is.bits = (int)Z.ac->bit_rate;
	Z.is.profile = Z.ac->profile;
	Z.is.a_head = Z.ac->extradata_size;
	Z.cut = cut_open(Z.part, Z.lock, &Z.is, head, Z.ac->extradata);
	return Z.cut || fail("no list beside it", 0);
}

/* At the first frame, whose size is the file's */
static bool open_file(int w, int h)
{
	Z.open = true;
	make_dirs(Z.part);
	Z.lock = open(Z.part, O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
	if (Z.lock < 0) return fail(strerror(errno), 0);
	flock(Z.lock, LOCK_EX | LOCK_NB);
	if (!open_video(w, h) || !open_sound() || !open_list()) return false;
	mp4_to(&Z.to, Z.lock, 0);
	mp4_begin(&Z.to);
	fprintf(stderr, "zyrec: %dx%d (%d:%d) %.4f fps, %.0f Hz to %d\n", w, h, Z.is.sar_n, Z.is.sar_d, Z.fps, Z.rate, Z.ac->sample_rate);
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
	return put_packet(MP4_PICTURE);
}

/* A frame as it came, from either way in */
typedef struct {
	const uint8_t *px;
	int            w, h;
	uint32_t       fmt;       /* CAP_RGB565 and on (src/capshare.h) */
	bool           hidden;    /* a card, in place of what may not be seen */
} shot;

static uint32_t byte(double v) { return v < 0 ? 0 : v > 255 ? 255 : (uint32_t)(v + 0.5); }

/* 0xRRGGBB */
static uint32_t rgb_of(const shot *f, int x, int y)
{
	const size_t w = (size_t)f->w, i = (size_t)y * w + (size_t)x, n = w * (size_t)f->h;
	const size_t c = (size_t)(y / 2) * (w / 2) + (size_t)(x / 2);
	double l, u, v;

	if (f->fmt == CAP_XRGB8888) return ((const uint32_t *)(const void *)f->px)[i];
	if (f->fmt == CAP_RGB565) {
		const unsigned p = ((const uint16_t *)(const void *)f->px)[i];

		return ((p >> 11) * 255 / 31) << 16 | ((p >> 5 & 63) * 255 / 63) << 8 | (p & 31) * 255 / 31;
	}
	l = 1.164 * (f->px[i] - 16);
	u = f->px[f->fmt == CAP_NV12 ? n + 2 * c : n + c] - 128;
	v = f->px[f->fmt == CAP_NV12 ? n + 2 * c + 1 : n + n / 4 + c] - 128;
	return byte(l + 1.596 * v) << 16 | byte(l - 0.392 * u - 0.813 * v) << 8 | byte(l + 2.017 * u);
}

/* How much there is to see in a frame: how far its pixels are from their mean
 * (the standard deviation of their luma, 0 to 128), over a thousand of them.
 * Black, or any one color, is 0; a game's screen is 30 to 80, and in a fade
 * it goes down with the light. */
static int shows(const shot *f)
{
	enum { ACROSS = 37, DOWN = 29 };
	double sum = 0, sq = 0;

	if (f->hidden) return 0;
	for (int y = 0; y < DOWN; y++) {
		for (int x = 0; x < ACROSS; x++) {
			const uint32_t c = rgb_of(f, x * f->w / ACROSS, y * f->h / DOWN);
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
static void keep_still(const shot *f, int64_t now)
{
	const int w = f->w, h = f->h;
	const bool due = !Z.still[1].have || now >= Z.still_next;
	const bool poor = Z.still[1].have && Z.still[1].shows < SHOWS_ENOUGH;
	int here;
	uint32_t *d;

	if (!due && !poor && now >= Z.still_until) return;
	here = shows(f);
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
	for (int y = 0; y < h; y++)
		for (int x = 0; x < w; x++) d[(size_t)y * (size_t)w + (size_t)x] = rgb_of(f, x, y);
	Z.still[1].w = w;
	Z.still[1].h = h;
	Z.still[1].have = true;
	Z.still[1].shows = here;
	if (due) Z.still_next = now < TICKS ? TICKS : now * 2;
	if (due || poor) Z.still_until = now + TICKS;
}

static bool on_frame(const shot *f, int64_t at)
{
	uint8_t *const *to;
	const int *row;
	int64_t pts = ticks(at);

	if (!Z.open && !(Z.small ? open_file(pic_even(f->w / 2), pic_even(f->h / 2)) : open_file(f->w, f->h))) return false;
	if (Z.frames && pts <= Z.vpts) pts = Z.vpts + 1;
	to = Z.vf->data;
	row = Z.vf->linesize;
	if (f->fmt == CAP_NV12 || f->fmt == CAP_I420)
		pic_yuv(&Z.pic, f->px, f->w, f->h, f->fmt == CAP_NV12, to[0], row[0], to[1], row[1], to[2], row[2]);
	else pic_make(&Z.pic, f->px, f->w, f->h, f->fmt == CAP_RGB565 ? 2 : 4, to[0], row[0], to[1], row[1], to[2], row[2]);
	keep_still(f, pts);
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
	if (!mp4_flush(&Z.to) || !cut_give(Z.cut)) {
		fail("write", 0);
		return;
	}
#ifdef __linux__
	/* What is written goes to the card as it comes, not all at the end */
	sync_file_range(Z.lock, 0, 0, SYNC_FILE_RANGE_WRITE);
#endif
	if (fstatvfs(Z.lock, &v) == 0 && too_full(&v)) {
		Z.full = true;
		say("FULL");
	/* With the index and the cover, and what a slow card is behind with */
	} else if (Z.to.at + MP4_AFTER(cut_rows(Z.cut), (int64_t)Z.is.w * Z.is.h * 3) > Z.most_bytes - ROOM || now > DAY) {
		Z.full = Z.big = true;
		say("BIG");
	}
}

/* ---- the end ------------------------------------------------------------- */

/* The cover, a PNG, in Z.pkt: empty where there is none to be had */
static void make_cover(void)
{
	/* The older, but for one with less to see than it takes and than the
	 * newer has */
	const int i = Z.still[0].have && (Z.still[0].shows >= SHOWS_ENOUGH || Z.still[0].shows >= Z.still[1].shows) ? 0 : 1;

	if (Z.still[i].have && !cut_png(Z.still[i].px, Z.still[i].w, Z.still[i].h, Z.pkt)) av_packet_unref(Z.pkt);
}

/* The file whole and in its place */
static bool finish(void)
{
	const int64_t one = (int64_t)(TICKS / Z.fps + 0.5);
	mp4_rows rows;
	int64_t end;
	int r, dir, n;
	bool ok;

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
	if (!drain_sound()) return false;
	if (!mp4_flush(&Z.to) || !cut_all(Z.cut, &rows)) return fail("write", 0);
	make_cover();
	ok = mp4_end(Z.lock, &rows, &Z.is, h264_head(Z.vc, &n), Z.ac->extradata, Z.pkt->size ? Z.pkt->data : NULL, (size_t)Z.pkt->size);
	av_packet_unref(Z.pkt);
	if (!ok) return fail("index", 0);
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
		/* Full, or failed: read on, so Diatom's end of it never fills, and
		 * keep nothing */
		if (Z.full || Z.failed) continue;
		if (h.kind == RECP_FRAME) {
			recp_frame f;

			if (h.bytes < sizeof f) { fail("a frame that is none", 0); continue; }
			memcpy(&f, buf, sizeof f);
			if (!f.w || !f.h || f.w > RECP_MAX_SIDE || f.h > RECP_MAX_SIDE || f.fmt > RECP_XRGB8888 ||
			    (size_t)f.w * f.h * (f.fmt == RECP_RGB565 ? 2 : 4) != h.bytes - sizeof f) {
				fail("a frame that is none", 0);
				continue;
			}
			if (h.at > Z.end) Z.end = h.at;
			on_frame(&(shot){ buf + sizeof f, (int)f.w, (int)f.h, f.fmt == RECP_RGB565 ? CAP_RGB565 : CAP_XRGB8888, false }, h.at);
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

/* The capture's sound from where it is to the last there is */
static void take_sound(capture *c, int64_t from)
{
	const int16_t *pcm;
	int64_t at;
	int n;

	while (!Z.full && !Z.failed && (n = capture_sound(c, &pcm, &at)) > 0) {
		if (at + n - from > Z.end) Z.end = at + n - from;
		on_sound(pcm, n, at - from);
	}
}

static void on_picture(const uint8_t *px, const cap_slot *is, int64_t from)
{
	const int64_t at = is->at < from ? 0 : is->at - from;
	const bool hidden = (is->flags & CAP_HIDDEN) != 0;

	if (at > Z.end) Z.end = at;
	on_frame(&(shot){ px, (int)is->w, (int)is->h, is->fmt, hidden }, at);
	/* For the pill: what the file has, not what a screen meant */
	if (hidden != Z.hidden) {
		Z.hidden = hidden;
		if (Z.at_door) say("HIDDEN\t%d", hidden);
	}
}

static volatile sig_atomic_t g_stop;
static void on_stop(int s) { (void)s; g_stop = 1; }

/* Whether it is to end, by whoever may say so; `what` is the wait's */
static bool told(int what, int64_t shown)
{
	char hello[1300];

	if (!Z.at_door) return (what & CAPTURE_ALSO) != 0;
	if (g_stop || (Z.most && shown >= Z.most)) return true;
	if (!(what & CAPTURE_ALSO)) return false;
	snprintf(hello, sizeof hello, "REC\tms=%lld\thalf=%d\thidden=%d\tpath=%s", (long long)shown, Z.small, Z.hidden, Z.out);
	return ctl_turn(&Z.ctl, hello);
}

/* How long the GPU's wait may take to be known, the time in it that the screen's
 * program has not said a word yet: the sound kept is longer (CAP_RING) */
#define LOOK_MS 800
/* For a full GPU */
#define SMALL_FPS 20

/* Whether the file's size is known, `from` its start. One that hides, or
 * stands dark, is waited for by nobody and says nothing: the panel's size. */
static bool sized(capture *c, int64_t from)
{
	const uint32_t waited = capture_waited(c);

	if (Z.half >= 0) return true;
	if (!waited && capture_now(c) - from < (int64_t)(Z.rate * LOOK_MS / 1000)) return false;
	Z.half = 0;
	if (waited > CAP_FULL) {
		Z.small = true;
		if (Z.fps > SMALL_FPS) Z.fps = SMALL_FPS;
		capture_want(c, SMALL_FPS, true);
		say("HALF");
	}
	fprintf(stderr, "zyrec: the GPU is waited for %.1f ms: %s size\n", waited / 1000.0, Z.small ? "half" : "the panel's");
	return true;
}

/* The system's recording: from when it came until it is told to end, or
 * to the capture's own end, which saves what there is as well */
static void run_capture(void)
{
	const char *err;
	capture *c = capture_open(Z.capture, (int)(Z.fps + 0.5), Z.half == 1, &err);
	const uint8_t *first = NULL;
	cap_slot first_is = { 0 };
	int64_t from = -1, join;
	bool over = false;
	int what = 0;

	if (!c) {
		fail(err, 0);
		return;
	}
	join = capture_now(c);
	while (!over && !(what & CAPTURE_OVER)) {
		struct pollfd also[CTL_FDS] = { { RECP_FD, POLLIN, 0 } };
		const uint8_t *px;
		cap_slot is;

		_Static_assert(CTL_FDS <= CAPTURE_FDS, "all of them are waited for");
		what = capture_wait(c, also, Z.at_door ? ctl_wait(&Z.ctl, also) : 1);
		over = told(what, ticks(Z.end) * 1000 / TICKS);
		/* Full: said. Who holds descriptor 3 ends it then; with nobody it
		 * ends itself. */
		if (Z.full || Z.failed) {
			over |= Z.failed || Z.at_door != NULL;
			continue;
		}
		if (Z.core) core_turn((long)(capture_now(c) / 48));
		/* The first one is this handle's until the next is asked for */
		if (first && (over || (what & CAPTURE_OVER) || sized(c, from))) {
			on_picture(first, &first_is, from);
			first = NULL;
		}
		if (first) continue;
		if (((what & CAPTURE_PICTURE) || from < 0) && (px = capture_picture(c, &is))) {
			/* The first is the one that showed as it came, however long it
			 * had been there */
			if (from < 0) {
				from = join;
				Z.aspect = is.aspect / 65536.0;
				capture_from(c, from);
				first = px;
				first_is = is;
				continue;
			}
			on_picture(px, &is, from);
		}
		if (from >= 0) take_sound(c, from);
		if (Z.open && !Z.failed) look_at_card(ticks(Z.end));
	}
	/* Told to end before its size was known */
	if (first && !Z.full && !Z.failed) {
		on_picture(first, &first_is, from);
		take_sound(c, from);
	}
	if (what & CAPTURE_OVER) fprintf(stderr, "zyrec: the capture ended\n");
	capture_close(c);
}

static long cpu_ms(void)
{
	struct rusage u;

	if (getrusage(RUSAGE_SELF, &u) != 0) return -1;
	return (long)(u.ru_utime.tv_sec + u.ru_stime.tv_sec) * 1000 + (long)(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1000;
}

/* The recording `part` that its zyrec crashed on, made whole and named, said
 * as finish() says it: for whoever had started that one. As cut_finish. */
static int finish_as(const char *part, const char *out)
{
	long ms = 0, frames = 0;
	struct stat st;
	int r, dir;

	if ((r = cut_finish(part, &ms, &frames))) return r;
	/* Never over a file that has the name */
	if (access(out, F_OK) == 0 || rename(part, out) != 0) return 2;
	cut_none(part);
	if (part != Z.part) snprintf(Z.part, sizeof Z.part, "%s", part);
	if ((dir = folder()) >= 0) {
		(void)fsync(dir);
		close(dir);
	}
	say("SAVED\tms=%ld\tframes=%ld\tbytes=%lld\tcpu_ms=%ld", ms, frames, stat(out, &st) == 0 ? (long long)st.st_size : 0LL, cpu_ms());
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
	if (argc == 5 && !strcmp(argv[1], "--finish") && !strcmp(argv[3], "--as")) return finish_as(argv[2], argv[4]);
	for (int i = 1; i + 1 < argc; i += 2) {
		if (!strcmp(argv[i], "--out")) Z.out = argv[i + 1];
		else if (!strcmp(argv[i], "--rate")) Z.rate = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--fps")) Z.fps = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--aspect")) Z.aspect = atof(argv[i + 1]);
		else if (!strcmp(argv[i], "--capture")) Z.capture = argv[i + 1];
		else if (!strcmp(argv[i], "--ctl")) Z.at_door = argv[i + 1];
		else if (!strcmp(argv[i], "--most")) Z.most = atoll(argv[i + 1]);
		else if (!strcmp(argv[i], "--half")) Z.half = atoi(argv[i + 1]) != 0;
		else if (!strcmp(argv[i], "--core")) Z.core = atoi(argv[i + 1]) != 0;
		else if (!strcmp(argv[i], "--min-free")) Z.min_free = strtoull(argv[i + 1], NULL, 10);
		else if (!strcmp(argv[i], "--most-bytes")) Z.most_bytes = atoll(argv[i + 1]);
	}
	if (Z.capture) Z.rate = 48000;
	if (Z.most_bytes <= 0 || Z.most_bytes > MP4_MOST) Z.most_bytes = MP4_MOST;
	if (!Z.out || !part_name() || Z.rate < 4000 || Z.rate > 400000 || Z.fps < 1 || Z.fps > 240) {
		fprintf(stderr, "usage: zyrec --out FILE.mp4 --rate HZ --fps N --aspect A [--min-free BYTES]\n"
		                "       zyrec --capture SOCKET --out FILE.mp4 --fps N [--half 0|1] [--core 1] [--min-free BYTES]\n");
		return 2;
	}
	if (Z.at_door) {
		struct sigaction sa = { .sa_handler = on_stop };

		close(RECP_FD);
		if (!Z.capture || !ctl_open(&Z.ctl, Z.at_door)) {
			fprintf(stderr, "zyrec: %s is another recording's, or cannot be made\n", Z.at_door);
			return 3;
		}
		/* A power-off gives a moment to save in */
		sigaction(SIGTERM, &sa, NULL);
	}
	if (!(Z.pkt = av_packet_alloc())) return 1;
	look_first();
	if (Z.capture) run_capture();
	else run();
	if (finish()) {
		say("SAVED\tms=%lld\tframes=%ld\tbytes=%lld\tcpu_ms=%ld", (long long)(ticks(Z.end) * 1000 / TICKS),
		    Z.frames, stat(Z.out, &st) == 0 ? (long long)st.st_size : 0LL, cpu_ms());
		if (Z.at_door) ctl_close(&Z.ctl, Z.last);
		return 0;
	}
	/* Hours of it may be there, and one write that failed is no reason to
	 * lose them. What cannot be made whole now waits for the next look at
	 * the card (src/album.c); too little to be a recording goes. */
	if (Z.open) {
		cut_close(Z.cut, false);
		close(Z.lock);
		if ((r = finish_as(Z.part, Z.out)) == 1) {
			unlink(Z.part);
			cut_none(Z.part);
		}
	}
	if (r) say("FAILED\twhy=%s", Z.why);
	if (Z.at_door) ctl_close(&Z.ctl, Z.last);
	return r != 0;
}
