/* SPDX-License-Identifier: GPL-3.0-only */
/* A picture made small for Album (src/albumfit.h): a large one comes back
 * no larger than the side asked, a small one as it is, never one of no
 * width; and a file's size read from its first bytes, so one too large for
 * the handheld's memory is never decoded. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <SDL.h>

/* A still's decoder, here the check's own: it counts what reaches it */
#define IMG_LoadTyped_RW decode_counted
#define IMG_Load_RW      decode_counted_any
#include "../src/albumfit.h"
#include "../src/card2io.h"
#include "../src/vidstill_img.h"

static int checks, failures;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) {
		failures++;
		fprintf(stderr, "FAIL: %s\n", what);
	}
}

static SDL_Surface *make(int w, int h)
{
	return SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
}

static char g_dir[512];

/* A file of `n` bytes in the check's own folder; its path in a buffer that
 * the next call writes over */
static const char *file(const char *name, const unsigned char *b, size_t n)
{
	static char p[768];
	FILE *f;

	snprintf(p, sizeof p, "%s/%s", g_dir, name);
	f = fopen(p, "wb");
	if (f) {
		fwrite(b, 1, n, f);
		fclose(f);
	}
	return p;
}

/* A PNG's first 24 bytes: its signature and its IHDR's width and height */
static const char *png(const char *name, unsigned w, unsigned h)
{
	unsigned char b[24] = { 0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n', 0, 0, 0, 13, 'I', 'H', 'D', 'R' };

	b[16] = (unsigned char)(w >> 24), b[17] = (unsigned char)(w >> 16), b[18] = (unsigned char)(w >> 8), b[19] = (unsigned char)w;
	b[20] = (unsigned char)(h >> 24), b[21] = (unsigned char)(h >> 16), b[22] = (unsigned char)(h >> 8), b[23] = (unsigned char)h;
	return file(name, b, sizeof b);
}

/* A JPEG as a camera writes one: its start, a long EXIF part, then the
 * frame's part with its height and width (progressive, SOF2) */
static const char *jpeg(const char *name, unsigned w, unsigned h)
{
	static unsigned char b[2 + 4 + 60000 + 12];
	size_t n = 0;

	memset(b, 0, sizeof b);
	b[n++] = 0xff, b[n++] = 0xd8;
	b[n++] = 0xff, b[n++] = 0xe1, b[n++] = (60002 >> 8) & 0xff, b[n++] = 60002 & 0xff;
	n += 60000;
	b[n++] = 0xff, b[n++] = 0xc2, b[n++] = 0, b[n++] = 17, b[n++] = 8;
	b[n++] = (unsigned char)(h >> 8), b[n++] = (unsigned char)h, b[n++] = (unsigned char)(w >> 8), b[n++] = (unsigned char)w;
	return file(name, b, n);
}

/* A JPEG made to say one size here and another to its decoder: a part
 * with mark `mark`, which is no part a JPEG has before its frame, holds a
 * frame part of 9000 x 7000 that a decoder scanning on would take, and
 * after it comes a small one, 64 x 48 */
static const char *jpeg_two(const char *name, unsigned mark)
{
	unsigned char b[64];
	size_t n = 0;

	memset(b, 0, sizeof b);
	b[n++] = 0xff, b[n++] = 0xd8;
	b[n++] = 0xff, b[n++] = (unsigned char)mark, b[n++] = 0, b[n++] = 11;
	b[n++] = 0xff, b[n++] = 0xc0, b[n++] = 0, b[n++] = 17, b[n++] = 8;
	b[n++] = 9000 >> 8, b[n++] = 9000 & 0xff, b[n++] = 7000 >> 8, b[n++] = 7000 & 0xff;
	b[n++] = 0xff, b[n++] = 0xc0, b[n++] = 0, b[n++] = 17, b[n++] = 8;
	b[n++] = 0, b[n++] = 48, b[n++] = 0, b[n++] = 64;
	return file(name, b, sizeof b);
}

/* A WebP's first bytes: `kind` its first part, `flags` a VP8X's */
static const char *webp(const char *name, const char *kind, unsigned w, unsigned h, unsigned flags)
{
	unsigned char b[40] = "RIFF\x20\0\0\0WEBP", *p = b + 20;
	const unsigned x = w - 1, y = h - 1;

	memcpy(b + 12, kind, 4);
	b[16] = 20;
	if (!strcmp(kind, "VP8 ")) {
		p[3] = 0x9d, p[4] = 0x01, p[5] = 0x2a;
		p[6] = (unsigned char)w, p[7] = (unsigned char)(w >> 8), p[8] = (unsigned char)h, p[9] = (unsigned char)(h >> 8);
	} else if (!strcmp(kind, "VP8L")) {
		const unsigned v = x | y << 14;

		p[0] = 0x2f, p[1] = (unsigned char)v, p[2] = (unsigned char)(v >> 8), p[3] = (unsigned char)(v >> 16), p[4] = (unsigned char)(v >> 24);
	} else {
		p[0] = (unsigned char)flags;
		p[4] = (unsigned char)x, p[5] = (unsigned char)(x >> 8), p[6] = (unsigned char)(x >> 16);
		p[7] = (unsigned char)y, p[8] = (unsigned char)(y >> 8), p[9] = (unsigned char)(y >> 16);
	}
	return file(name, b, sizeof b);
}

/* A file's size read from its first bytes, and whether Album reads it */
static void sizes(void)
{
	const char *tmp = getenv("TMPDIR");
	char tmpl[400];
	int w = 0, h = 0;

	snprintf(tmpl, sizeof tmpl, "%s/zyperos-albumfit-XXXXXX", tmp && *tmp ? tmp : "/tmp");
	if (!mkdtemp(tmpl)) { ck(0, "a folder for the check's files"); return; }
	snprintf(g_dir, sizeof g_dir, "%s", tmpl);
	ck(albumfit_size(png("a.png", 4000, 3000), &w, &h) && w == 4000 && h == 3000, "a PNG's size is read from its first bytes");
	ck(albumfit_size(jpeg("a.jpg", 4032, 3024), &w, &h) && w == 4032 && h == 3024, "a JPEG's after a long EXIF part");
	ck(albumfit_size(jpeg("named.png", 640, 480), &w, &h) && w == 640, "by what the file is, whatever its name says");
	ck(!albumfit_size(file("text.png", (const unsigned char *)"not a picture at all, a note", 28), &w, &h), "a text file is no picture");
	ck(!albumfit_size(file("empty.png", (const unsigned char *)"", 0), &w, &h), "nor a file of no bytes");
	ck(!albumfit_size("/nowhere/at/all.png", &w, &h), "nor a file that is not there");
	ck(albumfit_reads(png("b.png", 4000, 3000)) && albumfit_reads(jpeg("b.jpg", 6000, 4000)), "a photo of 12 megapixels is read, and one of 24");
	ck(!albumfit_reads(jpeg("c.jpg", 9000, 7000)), "one of 63 megapixels is not: it would take the handheld's memory");
	ck(!albumfit_reads(png("d.png", 60000, 60000)) && !albumfit_reads(png("e.png", 0, 10)), "nor a PNG that says it is 60000 a side, or none wide");
	ck(!albumfit_reads(file("text2.png", (const unsigned char *)"not a picture", 13)), "nor a file that is no picture");
	ck(albumfit_size(webp("a.webp", "VP8 ", 1440, 1080, 0), &w, &h) && w == 1440 && h == 1080, "a WebP's");
	ck(albumfit_size(webp("b.webp", "VP8L", 1440, 1081, 0), &w, &h) && w == 1440 && h == 1081, "one with nothing lost");
	ck(albumfit_size(webp("c.webp", "VP8X", 70000, 1080, 0x08), &w, &h) && w == 70000 && h == 1080, "and one of more parts");
	ck(!albumfit_size(webp("d.webp", "VP8X", 640, 480, 0x02), &w, &h), "one that moves is no picture");
	ck(!albumfit_size(webp("e.webp", "ALPH", 640, 480, 0), &w, &h), "nor one that begins with another part");
	ck(!albumfit_reads(webp("f.webp", "VP8 ", 16000, 16000, 0)), "nor is one of 256 megapixels read");
	ck(albumfit_kind_of(webp("g.jpg", "VP8 ", 64, 48, 0)) == ALBUMFIT_WEBP && albumfit_kind_of(jpeg("g2.jpg", 64, 48)) == ALBUMFIT_JPEG &&
	   albumfit_kind_of("/nowhere/at/all.jpg") == ALBUMFIT_NONE, "which of them a file is, by what is in it");
	/* Only the parts a JPEG has before its frame are stepped over: a file
	 * that hides a large frame in any other is no picture here, so its
	 * decoder never gets it */
	ck(!albumfit_size(jpeg_two("zero.jpg", 0x00), &w, &h), "a JPEG with a part marked FF 00 before its frame is not read");
	ck(!albumfit_size(jpeg_two("odd.jpg", 0x02), &w, &h), "nor with a part of a mark no JPEG has there");
	ck(!albumfit_size(jpeg_two("rst.jpg", 0xd0), &w, &h), "nor with a restart mark before its frame");
	ck(albumfit_size(jpeg_two("com.jpg", 0xfe), &w, &h) && w == 64 && h == 48, "a comment part is stepped over, as its decoder does");
	/* On the second card (src/card2io.h) a cover can be a link to anywhere:
	 * the size is read through the same guarded open as the picture is */
	{
		char to[768], link[768];

		snprintf(to, sizeof to, "%s", jpeg("real.jpg", 640, 480));
		snprintf(link, sizeof link, "%s/link.jpg", g_dir);
		ck(symlink(to, link) == 0 && albumfit_size(link, &w, &h), "a link is followed on the system card, as every file there");
		card2io_mount(g_dir);
		ck(!albumfit_size(link, &w, &h) && albumfit_size(to, &w, &h), "on the second card a link is not, and a plain file is read");
		card2io_mount(NULL);
	}
}

/* ---- a recording's still (src/vidstill_img.h) ---- */

static int g_decodes;
static char g_type[8];

SDL_Surface *decode_counted(SDL_RWops *rw, int freesrc, const char *type)
{
	g_decodes++;
	snprintf(g_type, sizeof g_type, "%s", type ? type : "");
	if (freesrc) SDL_RWclose(rw);
	return make(16, 16);
}

SDL_Surface *decode_counted_any(SDL_RWops *rw, int freesrc) { return decode_counted(rw, freesrc, NULL); }

static size_t box_open(unsigned char *b, size_t *n, const char *name)
{
	const size_t at = *n;

	memset(b + at, 0, 4);
	memcpy(b + at + 4, name, 4);
	*n += 8;
	return at;
}

static void box_shut(unsigned char *b, size_t *n, size_t at)
{
	const size_t v = *n - at;

	b[at] = (unsigned char)(v >> 24), b[at + 1] = (unsigned char)(v >> 16), b[at + 2] = (unsigned char)(v >> 8), b[at + 3] = (unsigned char)v;
}

/* An MP4 of a second, 256 x 224, that carries the file at `still` as its cover */
static const char *mp4(const char *name, const char *still)
{
	static unsigned char b[80000];
	size_t n = 0, moov, k, u, m, i, c, d;
	FILE *f;

	moov = box_open(b, &n, "moov");
	k = box_open(b, &n, "mvhd"); memset(b + n, 0, 100); b[n + 14] = 3, b[n + 15] = 232, b[n + 18] = 3, b[n + 19] = 232; n += 100; box_shut(b, &n, k);
	u = box_open(b, &n, "trak");
	k = box_open(b, &n, "tkhd"); memset(b + n, 0, 84); b[n + 76] = 1, b[n + 81] = 224; n += 84; box_shut(b, &n, k);
	box_shut(b, &n, u);
	u = box_open(b, &n, "udta"); m = box_open(b, &n, "meta"); memset(b + n, 0, 4); n += 4;
	i = box_open(b, &n, "ilst"); c = box_open(b, &n, "covr"); d = box_open(b, &n, "data");
	memset(b + n, 0, 8); n += 8;
	if ((f = fopen(still, "rb"))) {
		n += fread(b + n, 1, sizeof b - n, f);
		fclose(f);
	}
	box_shut(b, &n, d); box_shut(b, &n, c); box_shut(b, &n, i); box_shut(b, &n, m); box_shut(b, &n, u);
	box_shut(b, &n, moov);
	return file(name, b, n);
}

/* What a file says it carries is anyone's word: the picture is decoded only
 * when it is one of the two kinds a still is, of a video frame's size */
static void stills(void)
{
	const struct { const char *what, *still; int ok; const char *type; } T[] = {
		{ "a PNG of a game's frame is a still", strdup(png("s1.png", 256, 224)), 1, "PNG" },
		{ "a JPEG too", strdup(jpeg("s2.jpg", 640, 480)), 1, "JPG" },
		{ "one as large as a video's frame can be", strdup(png("s3.png", 1920, 1088)), 1, "PNG" },
		{ "one row more is none", strdup(png("s4.png", 1920, 1089)), 0, "" },
		{ "a PNG that says it is 30000 a side is none", strdup(png("s5.png", 30000, 30000)), 0, "" },
		{ "nor one that says it is 60000 by 1, whose sides are no frame's", strdup(png("s6.png", 60000, 1)), 0, "" },
		{ "nor a JPEG with a second, large frame in a part no JPEG has there", strdup(jpeg_two("s7.jpg", 0x02)), 0, "" },
		{ "nor a WebP, which no recording of ours has", strdup(webp("s10.webp", "VP8 ", 256, 224, 0)), 0, "" },
		{ "nor a BMP", strdup(file("s8.bmp", (const unsigned char *)"BM\x36\0\0\0\0\0\0\0\x36\0\0\0\x28\0\0\0\x10\0\0\0\x10\0\0\0\1\0\x18\0", 30)), 0, "" },
		{ "nor a few bytes of nothing", strdup(file("s9", (const unsigned char *)"nothing", 7)), 0, "" },
	};

	for (size_t i = 0; i < sizeof T / sizeof *T; i++) {
		SDL_Surface *s;

		g_decodes = 0;
		g_type[0] = '\0';
		s = vidstill_load(mp4("rec.mp4", T[i].still));
		ck(!!s == T[i].ok && g_decodes == T[i].ok && !strcmp(g_type, T[i].type), T[i].what);
		SDL_FreeSurface(s);
	}
	g_decodes = 0;
	ck(!vidstill_load("/nowhere/at/all.mp4") && !vidstill_load(png("no.mp4", 16, 16)) && !g_decodes, "a file with none decodes nothing");
}

/* The one reader, over bytes in memory: what it says of a file, it says of
 * the file's bytes, and never reads past them */
static void in_memory(void)
{
	static unsigned char b[70000];
	const char *F[] = { strdup(png("m1.png", 4000, 3000)), strdup(jpeg("m2.jpg", 4032, 3024)), strdup(jpeg_two("m3.jpg", 0xfe)),
	                    strdup(jpeg_two("m4.jpg", 0xd0)), strdup(file("m5", (const unsigned char *)"text", 4)),
	                    strdup(webp("m6.webp", "VP8 ", 1440, 1080, 0)), strdup(webp("m7.webp", "VP8L", 1440, 1080, 0)) };

	for (size_t i = 0; i < sizeof F / sizeof *F; i++) {
		int w = 0, h = 0, mw = 0, mh = 0;
		bool on, in;
		FILE *f = fopen(F[i], "rb");
		size_t n = f ? fread(b, 1, sizeof b, f) : 0;

		if (f) fclose(f);
		on = albumfit_size(F[i], &w, &h);
		in = albumfit_size_mem(b, n, &mw, &mh);
		ck(on == in && w == mw && h == mh, "a picture's size is the same from its file and from its bytes");
		/* Cut short of its frame, in a block of just that many bytes */
		for (size_t cut = 0; cut < n && cut < 40; cut++) {
			unsigned char *c = malloc(cut ? cut : 1);

			memcpy(c, b, cut);
			if (cut < 24) ck(!albumfit_size_mem(c, cut, &mw, &mh), "and cut short of it there is none");
			else albumfit_size_mem(c, cut, &mw, &mh);
			free(c);
		}
	}
	ck(!albumfit_size_mem(NULL, 0, &(int){ 0 }, &(int){ 0 }), "no bytes, no size");
}

int main(void)
{
	SDL_Surface *s, *o;

	sizes();
	in_memory();
	stills();

	s = make(4000, 3000);
	o = albumfit_shrink(s, 256);
	ck(o && o != s && o->w == 256 && o->h == 192, "a 12-megapixel photo comes back 256 x 192");
	SDL_FreeSurface(o);
	s = make(256, 224);
	o = albumfit_shrink(s, 256);
	ck(o == s, "a screenshot is left as it is");
	SDL_FreeSurface(o);
	s = make(10, 4000);
	o = albumfit_shrink(s, 256);
	ck(o && o->w == 1 && o->h == 256, "a sliver keeps one pixel of width");
	SDL_FreeSurface(o);
	ck(albumfit_shrink(NULL, 256) == NULL, "nothing in, nothing out");
	/* For a tile, which is cut square from the middle: enough of the
	 * shorter side, whatever the shape */
	o = albumfit_tile(make(4000, 3000), 256);
	ck(o && o->w == 256 && o->h == 192, "a photo for a tile is the same");
	SDL_FreeSurface(o);
	o = albumfit_tile(make(6000, 1000), 256);
	ck(o && o->h == 170 && o->w == 1024, "a panorama keeps more of its height, to four times the side wide");
	SDL_FreeSurface(o);
	o = albumfit_tile(make(2000, 800), 256);
	ck(o && o->h == 192 && o->w == 480, "a wide one as much height as any photo");
	SDL_FreeSurface(o);
	o = albumfit_tile(make(1000, 1000), 256);
	ck(o && o->h == 256 && o->w == 256, "a square one the whole side");
	SDL_FreeSurface(o);
	s = make(256, 224);
	o = albumfit_tile(s, 256);
	ck(o == s && albumfit_tile(NULL, 256) == NULL, "and a screenshot is left as it is");
	SDL_FreeSurface(o);
	printf("albumfit: %d checks, %d failed\n", checks, failures);
	return failures ? 1 : 0;
}
