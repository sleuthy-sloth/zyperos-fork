/* SPDX-License-Identifier: GPL-3.0-or-later */
/* usbdrive's rules (src/drive.h): never exported while mounted or held; and
 * the export's end: ejected, the cable out, POWER, nobody taking it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../src/drive.h"
#include "../src/drivestat.h"
#include "../src/atlas.h"
#include "../src/panel.h"

static int fails;

/* A button with the gadget's counters read (sure) and nothing dirty: the
 * question is the last write's age alone */
static drv_act key(drv_keys *k, int which, bool down, unsigned now, bool wrote, unsigned last)
{
	return drv_key(k, which, down, drv_copying(true, wrote, now, last, 0));
}

/* drivestat counts bytes; these cases were written in 512-byte sectors */
static bool step(dst_state *d, unsigned long long rd, unsigned long long wr, unsigned now)
{
	return dst_step(d, rd * 512, wr * 512, now);
}

/* A number as the page would show it, '.' for the mark */
static const char *total(unsigned long long b)
{
	static char out[4][32];
	static int k;
	int tok[DST_FMT_MAX], n = dst_fmt_total(b, tok, DST_FMT_MAX);

	k = (k + 1) % 4;
	dst_tokens_text(tok, n, '.', out[k], sizeof out[k]);
	return out[k];
}

static const char *rate(unsigned long long b)
{
	static char out[4][32];
	static int k;
	int tok[DST_FMT_MAX], n = dst_fmt_rate(b, tok, DST_FMT_MAX);

	k = (k + 1) % 4;
	dst_tokens_text(tok, n, '.', out[k], sizeof out[k]);
	return out[k];
}
#define CHECK(c, ...) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

int main(void)
{
	drv_wait w;
	unsigned t;

	/* Fail closed */
	CHECK(!drv_may_export(true, 0, false), "exported while mounted");
	CHECK(!drv_may_export(false, 1, false), "exported while a program holds the card");
	CHECK(!drv_may_export(true, 3, true), "exported mounted and held");
	CHECK(!drv_may_export(false, 0, true), "exported while the kernel has a file system on the card");
	CHECK(drv_may_export(false, 0, false), "not exported, unmounted and free");

	/* A Mac takes it, writes, ejects */
	memset(&w, 0, sizeof w);
	CHECK(drv_wait_step(&w, true, true, false, false, 1000) == DRV_STAY, "at once: ended");
	CHECK(drv_wait_step(&w, true, true, true, false, 3000) == DRV_STAY, "configured: ended");
	CHECK(drv_wait_step(&w, true, true, true, false, 60000) == DRV_STAY, "a minute in use: ended");
	CHECK(drv_wait_step(&w, true, false, true, false, 61000) == DRV_EJECTED, "the file cleared: not ejected");

	/* No file ever (the LUN refused it): not an eject */
	memset(&w, 0, sizeof w);
	CHECK(drv_wait_step(&w, true, false, true, false, 0) == DRV_STAY, "no file at the start read as an eject");

	/* The cable out: a dip is not it, 1.5 s of no power is */
	memset(&w, 0, sizeof w);
	drv_wait_step(&w, true, true, true, false, 0);
	CHECK(drv_wait_step(&w, false, true, true, false, 5000) == DRV_STAY, "unplugged at once");
	CHECK(drv_wait_step(&w, true, true, true, false, 5400) == DRV_STAY, "power back: ended");
	CHECK(drv_wait_step(&w, false, true, true, false, 6000) == DRV_STAY, "the dip's start counted on");
	CHECK(drv_wait_step(&w, false, true, true, false, 6000 + DRV_UNPLUG_MS - 1) == DRV_STAY, "unplugged early");
	CHECK(drv_wait_step(&w, false, true, true, false, 6000 + DRV_UNPLUG_MS) == DRV_UNPLUGGED, "not unplugged");

	/* POWER: at once, whatever else */
	memset(&w, 0, sizeof w);
	drv_wait_step(&w, true, true, true, false, 0);
	CHECK(drv_wait_step(&w, true, true, true, true, 100) == DRV_POWER, "POWER not taken");

	/* A charger, or a cable that only charges: nobody configures it */
	memset(&w, 0, sizeof w);
	for (t = 0; t < DRV_NOHOST_MS; t += 200)
		CHECK(drv_wait_step(&w, true, true, false, false, t) == DRV_STAY, "no computer: ended at %u", t);
	CHECK(drv_wait_step(&w, true, true, false, false, DRV_NOHOST_MS) == DRV_NOHOST, "no computer: never given up");
	/* ...but one that took it a moment before keeps it */
	memset(&w, 0, sizeof w);
	drv_wait_step(&w, true, true, false, false, 0);
	drv_wait_step(&w, true, true, true, false, 59000);
	CHECK(drv_wait_step(&w, true, true, false, false, DRV_NOHOST_MS + 1) == DRV_STAY,
	      "a computer that took it, given up");

	/* The clock's wrap */
	memset(&w, 0, sizeof w);
	drv_wait_step(&w, true, true, true, false, 0xfffffe00u);
	drv_wait_step(&w, false, true, true, false, 0xffffff00u);
	CHECK(drv_wait_step(&w, false, true, true, false, 0xffffff00u + DRV_UNPLUG_MS) == DRV_UNPLUGGED,
	      "unplugged across the wrap");

	/* A port that reads no power coming in (the R36S's): the cable's end is
	 * the gadget's bus suspended once the computer had it awake */
	memset(&w, 0, sizeof w);
	CHECK(drv_wait_bus(&w, false, true, false, false, 0) == DRV_STAY, "bus: at once: ended");
	CHECK(drv_wait_bus(&w, false, true, true, false, 300) == DRV_STAY, "bus: configured: ended");
	CHECK(drv_wait_bus(&w, false, true, true, false, 60000) == DRV_STAY, "bus: a minute in use: ended");
	CHECK(drv_wait_bus(&w, false, false, true, false, 61000) == DRV_EJECTED, "bus: the file cleared: not ejected");
	/* The cable out: the state stays "configured" (the driver's B session
	 * override), the bus suspended: ended at once, on that look */
	memset(&w, 0, sizeof w);
	drv_wait_bus(&w, false, true, false, false, 0);
	drv_wait_bus(&w, false, true, true, false, 200);
	CHECK(drv_wait_bus(&w, true, true, true, false, 400) == DRV_SUSPENDED, "bus: the cable out, not ended at once");
	/* A bus suspended before the computer had it awake: not an end, and a
	 * suspend left from then (none clears it on Rockchip but a reset) is
	 * not one when the computer configures it: only a suspend after the
	 * computer drove the bus */
	memset(&w, 0, sizeof w);
	CHECK(drv_wait_bus(&w, true, true, false, false, 0) == DRV_STAY, "bus: suspended before any computer, ended");
	CHECK(drv_wait_bus(&w, true, true, true, false, 200) == DRV_STAY, "bus: an old suspend at the configuration, ended");
	CHECK(drv_wait_bus(&w, false, true, true, false, 400) == DRV_STAY, "bus: awake, ended");
	CHECK(drv_wait_bus(&w, true, true, true, false, 600) == DRV_SUSPENDED, "bus: suspended after awake, not ended");
	/* A computer that resets the bus and configures it again keeps it */
	memset(&w, 0, sizeof w);
	drv_wait_bus(&w, false, true, true, false, 0);
	CHECK(drv_wait_bus(&w, false, true, false, false, 200) == DRV_STAY, "bus: a reset (not attached), ended");
	CHECK(drv_wait_bus(&w, false, true, true, false, 400) == DRV_STAY, "bus: configured again, ended");
	CHECK(drv_wait_bus(&w, true, true, true, false, 600) == DRV_SUSPENDED, "bus: the cable out after a reset, not ended");
	/* The computer's eject and POWER come first, on the same look */
	memset(&w, 0, sizeof w);
	drv_wait_bus(&w, false, true, true, false, 0);
	CHECK(drv_wait_bus(&w, true, false, true, false, 200) == DRV_EJECTED, "bus: an eject and a suspend, not the eject");
	memset(&w, 0, sizeof w);
	drv_wait_bus(&w, false, true, true, false, 0);
	CHECK(drv_wait_bus(&w, true, true, true, true, 200) == DRV_POWER, "bus: POWER and a suspend, not POWER");
	/* Unreadable is not suspended: the drive stays until an eject, B or
	 * POWER, never ended by a guess */
	memset(&w, 0, sizeof w);
	for (t = 0; t < 3 * DRV_NOHOST_MS; t += 200)
		CHECK(drv_wait_bus(&w, false, true, true, false, t) == DRV_STAY, "bus: awake, ended at %u", t);
	/* Nobody takes it: given up in a minute, suspended or not */
	memset(&w, 0, sizeof w);
	for (t = 0; t < DRV_NOHOST_MS; t += 200)
		CHECK(drv_wait_bus(&w, (t / 200) % 2, true, false, false, t) == DRV_STAY, "bus: no computer: ended at %u", t);
	CHECK(drv_wait_bus(&w, true, true, false, false, DRV_NOHOST_MS) == DRV_NOHOST, "bus: no computer: never given up");

	/* The Flash Drive page's numbers (drivestat.h) */
	{
		static const struct { unsigned long long b; const char *want; } T[] = {
			{ 0, "0 B" }, { 999, "999 B" }, { 1000, "1 KB" }, { 999499, "999 KB" },
			{ 999500, "1 MB" }, { 312000000ull, "312 MB" }, { 999499999ull, "999 MB" },
			{ 999500000ull, "1.00 GB" }, { 1240000000ull, "1.24 GB" }, { 1235000000ull, "1.24 GB" },
			{ 999990000000ull, "999.99 GB" }, { 999995000000ull, "1000 GB" },
		};
		static const struct { unsigned long long b; const char *want; } R[] = {
			{ 0, "0 MB/s" }, { 1, "0 KB/s" }, { 512000, "512 KB/s" }, { 999499, "999 KB/s" },
			{ 999500, "1.0 MB/s" }, { 23400000ull, "23.4 MB/s" }, { 23449999ull, "23.4 MB/s" },
			{ 23450000ull, "23.5 MB/s" }, { 999949999ull, "999.9 MB/s" }, { 999950000ull, "1.00 GB/s" },
		};
		dst_state d;
		size_t i;
		char dec[32];
		int tok[DST_FMT_MAX], n;

		for (i = 0; i < sizeof T / sizeof T[0]; i++)
			CHECK(!strcmp(total(T[i].b), T[i].want), "%llu bytes: \"%s\", not \"%s\"", T[i].b, total(T[i].b), T[i].want);
		for (i = 0; i < sizeof R / sizeof R[0]; i++)
			CHECK(!strcmp(rate(R[i].b), R[i].want), "%llu B/s: \"%s\", not \"%s\"", R[i].b, rate(R[i].b), R[i].want);
		/* The language's mark is a token of its own */
		n = dst_fmt_total(1240000000ull, tok, DST_FMT_MAX);
		dst_tokens_text(tok, n, ',', dec, sizeof dec);
		CHECK(!strcmp(dec, "1,24 GB"), "the mark: %s", dec);
		/* The widest the page has room for */
		n = dst_fmt_rate(999949999ull, tok, DST_FMT_MAX);
		CHECK(n == 8, "999.9 MB/s: %d tokens", n);

		/* Both idle at the start */
		memset(&d, 0, sizeof d);
		CHECK(step(&d, 1000, 5000, 10000), "the first look shows nothing");
		CHECK(!d.in.active && !d.out.active && d.in.total == 0 && d.out.total == 0, "the first look moved");
		CHECK(!step(&d, 1000, 5000, 11000), "nothing moved, but it changed");
		/* To the card: 23.4 MB in a second, as sectors; a few reads with it */
		CHECK(step(&d, 1000 + 64, 5000 + 45703, 12000), "a copy did not change the page");
		CHECK(d.in.active && !strcmp(rate(d.in.rate), "23.4 MB/s"), "in: %d %s", d.in.active, rate(d.in.rate));
		CHECK(d.out.active && d.out.total == 64 * 512, "out with it: %d %llu", d.out.active, d.out.total);
		CHECK(d.in.total == 45703ull * 512, "in total: %llu", d.in.total);
		/* A second with nothing: both still moving at their last speed (a
		 * pause between two files) */
		CHECK(!step(&d, 1064, 50703, 13000), "a pause redrew");
		CHECK(d.in.active && !strcmp(rate(d.in.rate), "23.4 MB/s"), "a pause: %d %s", d.in.active,
		      rate(d.in.rate));
		/* Two seconds with nothing: idle at 0, the totals kept */
		CHECK(step(&d, 1064, 50703, 14000), "idle did not change the page");
		CHECK(!d.in.active && d.in.rate == 0 && !d.out.active && d.out.rate == 0, "idle: %d %llu",
		      d.in.active, d.in.rate);
		CHECK(d.in.total == 45703ull * 512, "idle lost the total");
		CHECK(!step(&d, 1064, 50703, 15000), "idle redrew");
		CHECK(!step(&d, 1064, 50703, 60000), "idle redrew a minute on");
		/* From the card alone: out moves, in stays idle */
		step(&d, 1064 + 2000, 50703, 61000);
		CHECK(d.out.active && !strcmp(rate(d.out.rate), "1.0 MB/s") && !d.in.active, "out alone: %d %s %d",
		      d.out.active, rate(d.out.rate), d.in.active);
		/* Both ways at once, each at its own speed */
		step(&d, 3064 + 9766, 50703 + 19532, 62000);
		CHECK(d.in.active && d.out.active && !strcmp(rate(d.in.rate), "10.0 MB/s") &&
		      !strcmp(rate(d.out.rate), "5.0 MB/s"), "both: %s %s", rate(d.in.rate), rate(d.out.rate));
		/* A counter that goes back: a new start for it, nothing negative */
		{
			unsigned long long in = d.in.total, out = d.out.total;

			step(&d, 10, 20, 63000);
			CHECK(d.in.total == in && d.out.total == out, "went back: %llu %llu", d.in.total, d.out.total);
			step(&d, 10 + 2, 20 + 2, 64000);
			CHECK(d.in.total == in + 1024 && d.out.total == out + 1024, "after going back: %llu %llu",
			      d.in.total - in, d.out.total - out);
		}
		/* The clock's wrap: a second is a second */
		memset(&d, 0, sizeof d);
		step(&d, 0, 0, 0xfffffc00u);
		step(&d, 0, 1954, 0xfffffc00u + 1000u);
		CHECK(!strcmp(rate(d.in.rate), "1.0 MB/s"), "across the wrap: %s", rate(d.in.rate));
		step(&d, 0, 1954, 0xfffffc00u + 3000u);
		CHECK(!d.in.active, "idle across the wrap");
	}

	/* The side lights (the gauge's "move IN OUT"): each way's bytes a second
	 * over the last look alone, a way under DST_LIGHTS_MIN still, and
	 * "move 0 0" once when both go still */
	{
		dst_state d;
		char line[64] = "";

		memset(&d, 0, sizeof d);
		dst_step(&d, 0, 0, 1000);
		CHECK(!dst_lights_line(&d, line, sizeof line), "the first look said %s", line);
		dst_step(&d, 0, 0, 2000);
		CHECK(!dst_lights_line(&d, line, sizeof line), "nothing moved, and it said %s", line);
		dst_step(&d, 0, 18000000, 3000);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 18000000 0"), "a copy to the card: %s", line);
		dst_step(&d, 5000000, 36000000, 4000);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 18000000 5000000"), "both ways: %s", line);
		dst_step(&d, 5004000, 54000000, 5000);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 18000000 0"),
		      "4 KB of reads beside a copy: still (%s)", line);
		/* A look with nothing: the page keeps the speed for 2 s, the
		 * lights rest at once */
		dst_step(&d, 5004000, 54000000, 6000);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 0 0"), "a still look: %s", line);
		CHECK(d.in.active, "the page lost its pause");
		dst_step(&d, 5004000, 54000000, 7000);
		CHECK(!dst_lights_line(&d, line, sizeof line), "move 0 0 said twice");
		/* Under 64 KB a second, a computer's own small writes: still */
		dst_step(&d, 5004000, 54000000 + 65535, 8000);
		CHECK(!dst_lights_line(&d, line, sizeof line), "bookkeeping lit the lights: %s", line);
		dst_step(&d, 5004000, 54065535 + 65536, 9000);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 65536 0"), "64 KB a second: %s", line);
		/* A short look counts its own length */
		dst_step(&d, 5004000, 54131071 + 1000000, 9500);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 2000000 0"), "half a second: %s", line);
		/* Two looks in the same ms, and a counter that went back: nothing
		 * moved, nothing divided by zero */
		dst_step(&d, 5004000, 54131071 + 2000000, 9500);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 0 0"), "the same ms: %s", line);
		dst_step(&d, 10, 20, 10500);
		CHECK(!dst_lights_line(&d, line, sizeof line), "a counter going back said %s", line);
		/* Reads alone */
		dst_step(&d, 10 + 21000000, 20, 11500);
		CHECK(dst_lights_line(&d, line, sizeof line) && !strcmp(line, "move 0 21000000"), "a copy from the card: %s", line);
		/* A line too long for its room is not said */
		dst_step(&d, 10 + 42000000, 20, 12500);
		CHECK(!dst_lights_line(&d, line, 8), "a cut line said");
	}

	/* A picture's way onto a DRM panel (panel.h): the Pixel 2's and the
	 * Smart Pro S's portrait ones turned, a landscape one not, a square one
	 * as the handheld's facts say, one of another size not at all */
	CHECK(panel_way(480, 640, 640, 480, true) == 1, "the Pixel 2's panel not turned");
	CHECK(panel_way(720, 1280, 1280, 720, true) == 1, "the Smart Pro S's panel not turned");
	CHECK(panel_way(1024, 768, 1024, 768, false) == 0, "a landscape panel turned");
	CHECK(panel_way(720, 720, 720, 720, false) == 0, "a square panel turned against its facts");
	CHECK(panel_way(720, 720, 720, 720, true) == 1, "a square panel mounted turned not turned");
	CHECK(panel_way(720, 1280, 854, 480, true) == -1, "a picture not the panel's size taken");

	/* The atlas (atlas.h): read, and a row drawn into its slot */
	{
		static const char *const TOK[] = { "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "dec", "sp",
		                                   "B", "KB", "MB", "GB", "ps" };
		static const char *const MK[] = { "in_on", "in_off", "out_on", "out_off" };
		/* 64 x 48: the speeds' slots 10 tall, the totals' 6, the marks' 8;
		 * the big glyphs on row 30 (10 tall), small on 40 (6), marks on 20 */
		static const char HEAD[] =
			"zyperos-drive-atlas 2\nsize 64 48\n"
			"slot speed_in 0 0 30 10 left\nslot speed_out 32 0 62 10 left\n"
			"slot total_in 0 10 30 16 left\nslot total_out 32 10 62 16 left\n"
			"slot mark_in 0 16 8 24 left\nslot mark_out 32 16 40 24 left\n";
		char text[3000];
		size_t at = 0, k;
		at_layout l;
		uint32_t *atl = calloc(64 * 48, 4), *out = calloc(64 * 48, 4);
		int g[3] = { AT_BIG + 1, AT_BIG + DST_T_DEC, AT_BIG + 2 }, x, y;

		at += (size_t)snprintf(text + at, sizeof text - at, "%s", HEAD);
		for (k = 0; k < DST_TOKENS; k++) {
			at += (size_t)snprintf(text + at, sizeof text - at, "glyph b%s %d 30 3 10\n", TOK[k], (int)k * 3);
			at += (size_t)snprintf(text + at, sizeof text - at, "glyph s%s %d 40 3 6\n", TOK[k], (int)k * 3);
		}
		for (k = 0; k < 4; k++)
			at += (size_t)snprintf(text + at, sizeof text - at, "glyph %s %d 20 8 8\n", MK[k], (int)k * 8);
		CHECK(at_parse(text, &l), "a good atlas refused");
		{
			char bad[3200];
			const char *const BAD[] = {
				"glyph s0 0 30 3 10\n",                         /* a small one as tall as a speed */
				"glyph in_on 0 0 8 9\n",                        /* a mark taller than its slot */
				"glyph b1 2147483000 0 2147483000 8\n",         /* x + w overflows */
				"glyph b2 0 2147483000 3 2147483000\n",         /* y + h overflows */
				"glyph b3 -5 0 3 8\n",                          /* off the left */
				"slot total_out 60 10 30 16 left\n",            /* X1 < X0 */
				"slot total_out 32 16 62 10 left\n",            /* Y1 < Y0 */
				"slot total_out 32 10 2147483647 16 left\n",    /* past the picture */
				"slot total_out -2147483647 10 62 16 left\n",   /* a huge negative */
				"size 2147483647 2147483647\n",                 /* a huge picture */
				"zyperos-drive-atlas 1\n",                      /* the one-card page's */
			};
			at_layout lb;

			for (k = 0; k < sizeof BAD / sizeof BAD[0]; k++) {
				snprintf(bad, sizeof bad, "%s%s", text, BAD[k]);   /* the later line wins */
				CHECK(!at_parse(bad, &lb), "a bad atlas taken: %s", BAD[k]);
			}
			/* A speed slot lower than the big glyphs: refused */
			snprintf(bad, sizeof bad, "%sslot speed_out 32 0 62 8 left\n", text);
			CHECK(!at_parse(bad, &lb), "a big glyph taller than a speed slot taken");
			/* A missing glyph */
			snprintf(bad, sizeof bad, "%s", text);
			*strstr(bad, "glyph sKB") = 'x';
			CHECK(!at_parse(bad, &lb), "an atlas missing a glyph taken");
		}
		for (k = 0; k < 64 * 48; k++) atl[k] = 0xAA;   /* the atlas's ground */
		for (k = 0; k < DST_TOKENS; k++)
			for (x = 0; x < 3; x++) {
				for (y = 30; y < 40; y++) atl[y * 64 + (int)k * 3 + x] = 0x100 + (uint32_t)k;
				for (y = 40; y < 46; y++) atl[y * 64 + (int)k * 3 + x] = 0x200 + (uint32_t)k;
			}
		for (k = 0; k < 4; k++)
			for (x = 0; x < 8; x++)
				for (y = 20; y < 28; y++) atl[y * 64 + (int)k * 8 + x] = 0x300 + (uint32_t)k;
		/* "1.2" in the in speed, from the left: big glyphs at 0, 3, 6 */
		at_compose(&l, AT_SLOT_SPEED_IN, g, 3, atl, out);
		CHECK(out[5 * 64 + 0] == 0x101 && out[5 * 64 + 3] == 0x100 + DST_T_DEC && out[5 * 64 + 6] == 0x102 &&
		      out[5 * 64 + 9] == 0xAA, "from the left: %x %x %x %x", out[5 * 64], out[5 * 64 + 3],
		      out[5 * 64 + 6], out[5 * 64 + 9]);
		CHECK(out[5 * 64 + 31] == 0 && out[11 * 64 + 1] == 0, "drawn outside its slot");
		/* A mark moving, then idle: the slot holds the other picture */
		{
			int m = AT_G_OUT_ON;

			at_compose(&l, AT_SLOT_MARK_OUT, &m, 1, atl, out);
			CHECK(out[20 * 64 + 32] == 0x302, "out moving: %x", out[20 * 64 + 32]);
			m = AT_G_OUT_OFF;
			at_compose(&l, AT_SLOT_MARK_OUT, &m, 1, atl, out);
			CHECK(out[20 * 64 + 32] == 0x303, "out idle: %x", out[20 * 64 + 32]);
		}
		/* A right-aligned slot, a row cut at it, and a shorter row clearing
		 * the longer one before it */
		{
			int many[12], two[2] = { AT_SMALL + 7, AT_SMALL + 7 };

			for (k = 0; k < 12; k++) many[k] = AT_SMALL + 0;
			l.right[AT_SLOT_TOTAL_IN] = true;
			at_compose(&l, AT_SLOT_TOTAL_IN, many, 12, atl, out);
			CHECK(out[12 * 64 + 29] == 0x200 && out[12 * 64 + 30] == 0, "a wide row ran past its slot");
			at_compose(&l, AT_SLOT_TOTAL_IN, two, 2, atl, out);
			CHECK(out[12 * 64 + 29] == 0x207 && out[12 * 64 + 24] == 0x207 && out[12 * 64 + 23] == 0xAA,
			      "right-aligned and cleared: %x %x %x", out[12 * 64 + 29], out[12 * 64 + 24], out[12 * 64 + 23]);
		}
		/* A layout that never went through at_parse: a glyph taller than
		 * its slot at the picture's top edge draws only inside the slot */
		{
			at_layout raw = l;
			int g0 = AT_BIG;

			raw.slot[AT_SLOT_SPEED_IN] = (at_rect){ 0, 0, 30, 4 };
			raw.glyph[AT_BIG] = (at_rect){ 0, 0, 3, 48 };
			for (k = 0; k < 64 * 48; k++) out[k] = 0x11;
			at_compose(&raw, AT_SLOT_SPEED_IN, &g0, 1, atl, out);
			CHECK(out[4 * 64] == 0x11 && out[47 * 64] == 0x11, "drawn past a slot's rows");
		}
		free(atl);
		free(out);
	}

	/* The handheld's buttons on the page (drv_key) */
	{
		drv_keys k = { .level = 5, .max = 11 };

		CHECK(key(&k, DRV_K_VOLUP, true, 1000, false, 0) == DRV_A_NONE && k.level == 5,
		      "volume alone changed the brightness");
		key(&k, DRV_K_FN, true, 1000, false, 0);
		CHECK(key(&k, DRV_K_VOLUP, true, 1000, false, 0) == DRV_A_BRIGHT && k.level == 6, "FN+up: %d", k.level);
		CHECK(key(&k, DRV_K_VOLUP, false, 1000, false, 0) == DRV_A_NONE, "a release did something");
		CHECK(key(&k, DRV_K_VOLDN, true, 1000, false, 0) == DRV_A_BRIGHT && k.level == 5, "FN+down: %d", k.level);
		k.level = 11;
		CHECK(key(&k, DRV_K_VOLUP, true, 1000, false, 0) == DRV_A_NONE && k.level == 11, "past the top");
		k.level = 0;
		CHECK(key(&k, DRV_K_VOLDN, true, 1000, false, 0) == DRV_A_NONE && k.level == 0, "past the bottom");
		key(&k, DRV_K_FN, false, 1000, false, 0);
		CHECK(key(&k, DRV_K_VOLDN, true, 1000, false, 0) == DRV_A_NONE, "FN let go, still brightness");
		/* The rung on the side lights, as ZyperOS says its own */
		{
			char l[48] = "";

			CHECK(drv_bright_line(l, sizeof l, 6, 11) > 0 && !strcmp(l, "level brightness 6 11"), "the line: %s", l);
			CHECK(drv_bright_line(l, sizeof l, 0, 11) > 0 && !strcmp(l, "level brightness 0 11"), "the bottom: %s", l);
		}
		/* B: nothing written, or long ago: eject at once */
		CHECK(key(&k, DRV_K_B, true, 10000, false, 0) == DRV_A_EJECT, "B with nothing written did not eject");
		CHECK(key(&k, DRV_K_B, true, 10000, true, 10000 - DRV_ASK_MS) == DRV_A_EJECT, "B 5 s after a write asked");
		/* Written just now: asked; B keeps it, the page back */
		CHECK(key(&k, DRV_K_B, true, 10000, true, 9000) == DRV_A_ASK && k.asking, "B 1 s after a write: not asked");
		CHECK(key(&k, DRV_K_B, false, 10050, true, 9000) == DRV_A_NONE && k.asking, "B's release answered");
		CHECK(key(&k, DRV_K_B, true, 10500, true, 9000) == DRV_A_KEEP && !k.asking, "B on the question did not keep it");
		/* Asked again; A ejects */
		CHECK(key(&k, DRV_K_A, true, 11000, true, 9000) == DRV_A_NONE, "A with no question did something");
		CHECK(key(&k, DRV_K_B, true, 11000, true, 9000) == DRV_A_ASK, "not asked again");
		CHECK(key(&k, DRV_K_A, true, 11500, true, 9000) == DRV_A_EJECT && !k.asking, "A on the question did not eject");
		/* The clock's wrap: a write just before it is just now */
		memset(&k, 0, sizeof k);
		CHECK(key(&k, DRV_K_B, true, 500, true, 0xfffffe00u) == DRV_A_ASK, "a write across the wrap");
	}

	/* bright.txt (at_parse_bright), read as untrusted */
	{
		static const char GOOD[] = "zyperos-drive-bright 1\nlevel 7\n"
		                           "ladder 17 22 28 36 46 58 74 95 122 156 199 255\nbar 171 6 298 58\n";
		static const char WIDE[] = "zyperos-drive-bright 1\nlevel 7\n"
		                           "ladder 17 22 28 36 46 58 74 95 122 156 199 255\nbar 491 6 298 58\n";
		const char *const BAD[] = {
			"zyperos-drive-bright 2\nlevel 1\nladder 1 2\nbar 0 0 10 10\n",                 /* another format */
			"zyperos-drive-bright 1\nlevel 12\nladder 17 22 28 36 46 58 74 95 122 156 199 255\nbar 171 6 298 58\n",
			"zyperos-drive-bright 1\nlevel -1\nladder 17 22\nbar 0 0 10 10\n",
			"zyperos-drive-bright 1\nlevel 0\nladder 17\nbar 0 0 10 10\n",                  /* one rung */
			"zyperos-drive-bright 1\nlevel 0\nladder 0 22\nbar 0 0 10 10\n",                /* 0 is dark */
			"zyperos-drive-bright 1\nlevel 0\nladder 17 256\nbar 0 0 10 10\n",
			"zyperos-drive-bright 1\nlevel 0\nladder 22 17\nbar 0 0 10 10\n",               /* going down */
			"zyperos-drive-bright 1\nlevel 0\nladder 17 22\nbar 600 0 100 10\n",            /* past the edge */
			"zyperos-drive-bright 1\nlevel 0\nladder 17 22\nbar 2147483000 0 2147483000 10\n",
			"zyperos-drive-bright 1\nlevel 0\nladder 17 22\n",                              /* no bar */
			("zyperos-drive-bright 1\nlevel 0\nladder 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20 21 22 "
			 "23 24 25 26 27 28 29 30 31 32 33\nbar 0 0 10 10\n"),                         /* too many */
		};
		at_bright b;
		size_t i;

		CHECK(at_parse_bright(GOOD, 640, 480, &b) && b.level == 7 && b.rungs == 12 && b.ladder[11] == 255 &&
		      b.bar.w == 298, "a good bright.txt refused");
		for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++)
			CHECK(!at_parse_bright(BAD[i], 640, 480, &b), "a bad bright.txt taken: %zu", i);

		/* A 1280x720 panel's bar: held to the live page where there is one;
		 * with none (0 x 0) the ladder still steps the brightness, and what is
		 * broken in the text is still refused */
		CHECK(at_parse_bright(WIDE, 1280, 720, &b) && b.bar.x == 491, "a 1280x720 page's bar refused");
		CHECK(!at_parse_bright(WIDE, 640, 480, &b), "a bar past a 640x480 page taken");
		CHECK(at_parse_bright(WIDE, 0, 0, &b) && b.level == 7 && b.rungs == 12 && b.ladder[11] == 255,
		      "no live page: no brightness on a 1280x720 panel");
		CHECK(!at_parse_bright(WIDE, 1280, 0, &b), "half a page size taken");
		for (i = 0; i < sizeof BAD / sizeof BAD[0]; i++)
			if (!strstr(BAD[i], "bar 600 ") && !strstr(BAD[i], "bar 2147483000 "))
				CHECK(!at_parse_bright(BAD[i], 0, 0, &b), "no live page: a bad bright.txt taken: %zu", i);
	}

	/* B's question fails safe (drv_copying), and what it reads */
	{
		unsigned long long rc = 0, wc = 0;
		unsigned long kb = 0;
		drv_keys k = { .max = 11 };

		/* The gadget's counters not readable: always asked, never skipped */
		CHECK(drv_copying(false, false, 100000, 0, 0), "not sure, but not asked");
		CHECK(drv_key(&k, DRV_K_B, true, drv_copying(false, false, 100000, 0, 0)) == DRV_A_ASK,
		      "not sure: B ejected without asking");
		CHECK(drv_key(&k, DRV_K_A, true, true) == DRV_A_EJECT, "A after the not-sure question");
		/* Sure, nothing written, little dirty: B ejects; much dirty: asked */
		CHECK(!drv_copying(true, false, 100000, 0, 1024), "1 MB dirty asked");
		CHECK(drv_copying(true, false, 100000, 0, 1025), "past 1 MB dirty, not asked");
		CHECK(drv_copying(true, true, 100000, 96000, 0), "a write 4 s ago, not asked");
		CHECK(!drv_copying(true, true, 100000, 95000, 0), "a write 5 s ago asked");
		/* /proc/<pid>/io, as the kernel writes it */
		CHECK(dst_parse_io("rchar: 1234\nwchar: 56789\nsyscr: 0\nsyscw: 0\nread_bytes: 0\n"
		                   "write_bytes: 4096\ncancelled_write_bytes: 0\n", &rc, &wc) &&
		      rc == 1234 && wc == 56789, "io: %llu %llu", rc, wc);
		CHECK(!dst_parse_io("rchar: 1\n", &rc, &wc), "io without wchar taken");
		CHECK(!dst_parse_io("xrchar: 1\nxwchar: 2\n", &rc, &wc), "io with other names taken");
		CHECK(!dst_parse_io("", &rc, &wc), "empty io taken");
		/* And the kernel's own, where the computer running this has one
		 * (Linux with task I/O accounting): this process's /proc/self/io
		 * read, then 4 KB written to a file and seen in its wchar */
		{
			char text[512];
			FILE *io = fopen("/proc/self/io", "r");
			unsigned long long rc2, wc2;

			if (io) {
				size_t n = fread(text, 1, sizeof text - 1, io);
				FILE *t = tmpfile();
				static const char block[4096];

				text[n] = '\0';
				fclose(io);
				CHECK(dst_parse_io(text, &rc, &wc), "this kernel's /proc/self/io not read: %s", text);
				CHECK(t && fwrite(block, 1, sizeof block, t) == sizeof block && fflush(t) == 0,
				      "4 KB not written to a file");
				if (t) fclose(t);
				io = fopen("/proc/self/io", "r");
				n = io ? fread(text, 1, sizeof text - 1, io) : 0;
				text[n] = '\0';
				if (io) fclose(io);
				CHECK(dst_parse_io(text, &rc2, &wc2) && wc2 >= wc + sizeof block,
				      "a 4 KB write not in this kernel's wchar: %llu then %llu", wc, wc2);
			} else {
				printf("usbdrive drive-check: no /proc/self/io on this computer, the kernel's own not read\n");
			}
		}
		/* A partition's /sys stat, the fallback; two drives' added up,
		 * as the page counts both when the thread cannot be read */
		{
			unsigned long long r2, w2;

			CHECK(dst_parse_stat("    1200        0    96000      800     4000        0    81920     2100"
			                     "        0     1300     2900\n", &rc, &wc) &&
			      rc == 96000ull * 512 && wc == 81920ull * 512, "stat: %llu %llu", rc, wc);
			CHECK(dst_parse_stat("10 0 2048 5 20 0 4096 9 0 14 14\n", &r2, &w2) &&
			      rc + r2 == (96000ull + 2048) * 512 && wc + w2 == (81920ull + 4096) * 512,
			      "two drives' stats: %llu %llu", rc + r2, wc + w2);
			CHECK(!dst_parse_stat("1 2 3 4 5 6\n", &rc, &wc), "a stat with 6 fields taken");
			CHECK(!dst_parse_stat("", &rc, &wc), "an empty stat taken");
		}
		/* /proc/meminfo's Dirty */
		CHECK(drv_parse_dirty("MemTotal: 1000 kB\nDirty:            4160 kB\nWriteback: 0 kB\n", &kb) && kb == 4160,
		      "dirty: %lu", kb);
		CHECK(drv_parse_dirty("Dirty: 8 kB\n", &kb) && kb == 8, "dirty first: %lu", kb);
		CHECK(!drv_parse_dirty("MemTotal: 1000 kB\nNotDirty: 5 kB\n", &kb), "no Dirty taken");
	}

	if (fails) {
		fprintf(stderr, "usbdrive drive-check: %d failed\n", fails);
		return 1;
	}
	printf("usbdrive drive-check: never exported mounted or held; ejected, unplugged (1.5 s), POWER, "
	       "no computer in a minute; on a port with no power to read, the bus suspended after the computer had it "
	       "awake, at once, never before; the page's numbers each way, idle in 2 s, a counter going back; the side lights' line, still under 64 KB/s; the atlas and bright.txt, read as untrusted; B's eject and its question, failing safe; the gadget's counters; FN + volume, its rung on the side lights\n");
	return 0;
}
