/* SPDX-License-Identifier: GPL-3.0-only */
/* Try It's stand-in game (src/stickhero.h), the stick calibration's
 * (DESIGN.md 11.74):
 *
 *   - the hills: a pair keeps its two greens for as long as it is on the
 *     strip, walked either way, and the pairs stand a gap apart from before
 *     the strip's left edge on. The rule before (a pair's greens from its
 *     place across the strip) is run beside it and must be caught: every
 *     pair swapped each time the strip had gone one gap along.
 *   - the hero: a push up or down under the run line turns his head by
 *     the push (zyper-follow) and moves no leg; past the line up he jumps a
 *     whole jump in zyper-hop and waits quick on the ground before the next;
 *     past it down he lies down, and stands again as the stick comes back.
 *     Left and right he walks and runs as before. The rule before (his
 *     legs' beat from the push's length, whatever its way) is run beside it
 *     and must be caught: a push straight up ran on the spot.
 *   - the crawl: past the line down with a left or right share (a thumb's
 *     push down drifts 10 to 30% to a side) he crawls, one pose: lying,
 *     his legs at the crawl's slow beat, the ground going by at the
 *     crawl's pace, facing the share's way; under the share he lies still,
 *     and under the line he walks as before. Never lying and walking or
 *     running at once: before this, at a push of -0.3, 0.95 he lay down
 *     and ran left at 600 units a second (his gait came from the push's
 *     length, his lying from its down share).
 *   - the ways: each of a stick's four counts once, when its own share
 *     passes the line (a full push between two counts neither); the fourth
 *     makes him glad, once a stick, with a hop and a pant that end; the
 *     other stick has its own count, and the other gains start it again.
 *   - his word: at every push on a grid of them, the word for what he
 *     does and what he does agree (Jump: he left the ground; Lie Down: he
 *     lies, his legs still; Crawl: he lies, his legs crawling; Walk and
 *     Run: his legs at that gait, on the ground, standing up; Look Up and
 *     Look Down: his head that way and no leg; Still: nothing), nothing he
 *     does goes by another word, and at no push does he lie with his legs
 *     walking or running.
 *   - his secret, on the step's own clock (each step says when it is): a
 *     push held past the line down for hold-egg less a step leaves him
 *     awake, one more puts him to sleep; a dip under the line starts the
 *     count again, and a crawl counts; his eyes shut at 60% of zyper-doze,
 *     he curls up at its end, his z's begin, he snores at SH_SNORE_AT into
 *     each breath of zyper-sleep and at no other step; let go he sleeps on,
 *     and the push that put him to sleep, drifting to a side, never wakes
 *     him; any new push does, or that push turned another way: his z's go
 *     in exit, he bows and yawns, stretches his hind legs, and stands at
 *     zyper-stretch, then does what the push says. Held up for hold-egg he
 *     waits to land, his cape unfurls in move, he crouches after hold-cape
 *     and takes off after press (the whoosh), is away after zyper-fly at
 *     SH_FLY_ALONG along and SH_FLY_UP up, stays away while the stick is held
 *     and for hold-away, comes back once it is let go (the softer whoosh),
 *     and lands after zyper-return where he took off, squashed, glad, his
 *     cape folding in exit. All the while his word is the push's (only
 *     Zyper changes), the four ways go on counting and he is glad on the
 *     fourth, and a stick's pushes count the same ways and the same glads
 *     with his secret as without it.
 *   - his z's: z, z and Z, 4, 5 and 6 cells high, the beard's white with
 *     the cell round them; each fades in and out over zyper-z, a third of it
 *     after the last, in a lane of its own that no other z's crosses, and
 *     comes in over its first 900 ms.
 *   - his drawing: he stands on the ground row whole, within the grid, in
 *     his six colors; a jump lifts all of him clear and still within it;
 *     lying he is low and long, and crawling too, at every beat, his legs
 *     moving; his tongue shows only as he pants. Asleep he is curled up,
 *     low, his eyes a dash; in his bow his rump is up and his head down; in
 *     his hind stretch his paws are on the ground; his cape is in its own
 *     two colors; flying he is whole within the grid. Each pose whole, at
 *     every step through his secret.
 *
 *   make check-stickhero
 */
#include "../src/stickhero.h"

#include <stdio.h>
#include <string.h>

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

/* ---- the hills ----------------------------------------------------------- */

/* The rule before: where a pair is, and its greens by its place */
static float hill_before(float off, int i, bool *swapped)
{
	const float hill = fmodf(fmodf(off * 0.35f, 360.0f) + 360.0f, 360.0f);

	*swapped = i % 2 != 0;
	return (float)i * 360.0f - hill;
}

/* A pair's own number, from where it stands and how far the hero is */
static long pair_of(float x, float off)
{
	return lroundf((x + off * SH_HILL_SLOW) / SH_HILL_EVERY);
}

#define SEEN 64

/* The hero walked from `from` to `to` in steps of `by`: how many times a
 * pair on the strip changed its greens from one frame to the next */
static int swaps(float (*hill)(float, int, bool *), float from, float to, float by)
{
	const long base = pair_of(0, from < to ? from : to) - 4;
	int was[SEEN], now[SEEN], n = 0, k, i;
	float off;

	for (k = 0; k < SEEN; k++) was[k] = -1;
	for (off = from; by > 0 ? off <= to : off >= to; off += by) {
		for (k = 0; k < SEEN; k++) now[k] = -1;
		for (i = -1; i < 4; i++) {
			bool sw;
			const float x = hill(off, i, &sw);
			const long p = pair_of(x, off) - base;

			if (p < 0 || p >= SEEN) continue;
			now[p] = sw;
			if (was[p] >= 0 && was[p] != (int)sw) n++;
		}
		for (k = 0; k < SEEN; k++) was[k] = now[k];
	}
	return n;
}

static void hills(void)
{
	float off;

	/* 4000 units each way is 1400 of the hills' own: three gaps and more */
	CHECK(swaps(sh_hill_x, 0, 4000, 3.7f) == 0, "a pair changed its greens, walking right");
	CHECK(swaps(sh_hill_x, 0, -4000, -3.7f) == 0, "a pair changed its greens, walking left");
	CHECK(swaps(sh_hill_x, -900, 900, 10.0f) == 0, "a pair changed its greens across the start");
	CHECK(swaps(hill_before, 0, 4000, 3.7f) > 0, "the rule before is not caught: this check proves nothing");
	/* A gap apart, the first one before the left edge, and next pairs swapped */
	for (off = -3000; off <= 3000; off += 61.3f) {
		bool a, b;
		const float x0 = sh_hill_x(off, -1, &a), x1 = sh_hill_x(off, 0, &b);

		CHECK(fabsf(x1 - x0 - SH_HILL_EVERY) < 0.01f, "pairs %.1f apart at %.1f", x1 - x0, off);
		CHECK(x1 <= 0.01f && x1 > -SH_HILL_EVERY - 0.01f, "the first pair on the strip at %.1f (hero at %.1f)", x1, off);
		CHECK(a != b, "two pairs side by side with the same greens at %.1f", off);
	}
}

/* ---- the hero ------------------------------------------------------------ */

#define DT 16u

static uint32_t now_ms;

/* `ms` of a push held; the events of it, how many steps answered each, and
 * the highest he was */
typedef struct { unsigned ways, glads, airs; float top; } held;

static held hold(sh_hero *h, int stick, float x, float y, unsigned ms)
{
	held r = { 0, 0, 0, 0.0f };
	unsigned t;

	for (t = 0; t < ms; t += DT) {
		const bool was = h->air;
		const unsigned ev = sh_step(h, stick, x, y, DT, now_ms += DT);

		r.ways += (ev & SH_EV_WAY) != 0;
		r.glads += (ev & SH_EV_GLAD) != 0;
		r.airs += h->air && !was;
		if (h->jy > r.top) r.top = h->jy;
	}
	return r;
}

/* The rule before: his legs' beat, from the push's length alone */
static float beat_before(float x, float y, unsigned ms)
{
	float m = sqrtf(x * x + y * y), phase = 0.0f;
	unsigned t;

	if (m > 1.0f) m = 1.0f;
	for (t = 0; t < ms; t += DT)
		phase += (float)DT * (m < SH_STILL ? 0.0f : m < SH_RUN ? 0.0045f : 0.012f);
	return phase;
}

static void up_and_down(void)
{
	sh_hero h;
	held r;
	float y;

	/* Under the line: his head by the push, no leg, no jump, not lying */
	for (y = -0.85f; y <= 0.86f; y += 0.17f) {
		const float want = fabsf(y) < SH_STILL ? 0.0f : -y;

		sh_begin(&h);
		r = hold(&h, 0, 0.0f, y, 600);
		CHECK(fabsf(h.pitch - want) < 0.01f, "a push of %.2f: his head at %.3f, not %.3f", y, h.pitch, want);
		CHECK(r.airs == 0 && r.top == 0.0f, "a push of %.2f made him jump", y);
		CHECK(h.duck < 0.01f, "a push of %.2f laid him down (%.2f)", y, h.duck);
		CHECK(h.phase == 0.0f && h.off == 0.0f && h.gait == SH_STAND, "a push of %.2f moved his legs", y);
		CHECK(r.ways == 0 && r.glads == 0, "a push of %.2f counted a way", y);
	}
	CHECK(beat_before(0.0f, -0.5f, 600) > 0.0f && beat_before(0.0f, 1.0f, 600) > 0.0f,
	      "the rule before is not caught: this check proves nothing");
	/* zyper-follow: after one tau, 1 - 1/e of the way */
	sh_begin(&h);
	sh_step(&h, 0, 0.0f, -0.5f, DS_MS_ZYPER_FOLLOW, now_ms += DS_MS_ZYPER_FOLLOW);
	CHECK(fabsf(h.pitch - 0.5f * 0.6321f) < 0.002f, "his head after zyper-follow at %.3f", h.pitch);

	/* Past it, up: a whole jump, zyper-hop long, quick before the next */
	sh_begin(&h);
	{
		uint32_t left = 0, landed = 0, again = 0;
		unsigned t;
		float top = 0.0f;

		for (t = DT; t <= 1200; t += DT) {
			const bool was = h.air;

			sh_step(&h, 0, 0.0f, -1.0f, DT, now_ms += DT);
			if (h.air && !was) { if (!left) left = t; else if (!again) again = t; }
			if (!h.air && was && !landed) landed = t;
			if (!landed && h.jy > top) top = h.jy;
			CHECK(h.phase == 0.0f && h.off == 0.0f, "a jump moved his legs along");
			CHECK(h.duck < 0.01f, "a jump laid him down");
		}
		CHECK(left == DT, "the jump began at %u ms", left);
		CHECK(top > SH_JUMP - 1.0f && top <= SH_JUMP, "the jump's top at %.1f, not %.0f", top, SH_JUMP);
		CHECK(landed >= DS_MS_ZYPER_HOP && landed < DS_MS_ZYPER_HOP + 2 * DT, "he landed at %u ms, not zyper-hop", landed);
		CHECK(again >= landed + DS_MS_QUICK && again < landed + DS_MS_QUICK + 2 * DT,
		      "the next jump %u ms after the landing, not quick", again - landed);
	}
	/* ...and from 90% on, not under it */
	sh_begin(&h);
	CHECK(hold(&h, 0, 0.0f, -0.89f, 400).airs == 0, "a jump under the line");
	sh_begin(&h);
	CHECK(hold(&h, 0, 0.0f, -0.9f, 100).airs == 1, "no jump at the line");
	/* the landing: squashed, then whole again within press */
	sh_begin(&h);
	hold(&h, 0, 0.0f, -1.0f, 2 * DT);
	r = hold(&h, 0, 0.0f, 0.0f, DS_MS_ZYPER_HOP);
	CHECK(!h.air && h.squash < 1.0f && h.squash >= 0.94f, "no squash as he lands (%.3f)", h.squash);
	hold(&h, 0, 0.0f, 0.0f, DS_MS_PRESS + DT);
	CHECK(h.squash == 1.0f, "he stays squashed (%.3f)", h.squash);

	/* Past it, down: he lies down, no jump, no leg; and stands again */
	sh_begin(&h);
	r = hold(&h, 0, 0.0f, 1.0f, 600);
	CHECK(h.duck > 0.99f, "a full push down: lying %.2f", h.duck);
	CHECK(r.airs == 0 && h.phase == 0.0f && h.off == 0.0f, "lying down moved him");
	CHECK(h.wag > 0.9f, "lying, his tail still (%.2f)", h.wag);
	hold(&h, 0, 0.0f, 0.0f, 600);
	CHECK(h.duck < 0.01f, "the stick back: still lying %.2f", h.duck);
	sh_begin(&h);
	hold(&h, 0, 0.0f, 0.89f, 600);
	CHECK(h.duck < 0.01f, "lying under the line");
}

static void along(void)
{
	sh_hero h;

	sh_begin(&h);
	hold(&h, 0, 0.5f, 0.0f, 1000);
	CHECK(h.gait == SH_WALK && h.face == 1, "half a push right: gait %d face %d", h.gait, h.face);
	CHECK(fabsf(h.off - 190.0f) < 4.0f, "a second's walk at half a push: %.1f units", h.off);
	CHECK(h.phase > 0.0f, "walking, his legs still");
	sh_begin(&h);
	hold(&h, 0, -1.0f, 0.0f, 1000);
	CHECK(h.gait == SH_RUNS && h.face == -1, "a full push left: gait %d face %d", h.gait, h.face);
	CHECK(fabsf(h.off + 600.0f) < 12.0f, "a second's run: %.1f units", h.off);
	CHECK(h.pant > 0.4f, "running, no pant (%.2f)", h.pant);
	hold(&h, 0, 0.05f, 0.05f, 600);
	CHECK(h.gait == SH_STAND && h.face == -1 && h.pant < 0.05f, "at rest: gait %d face %d pant %.2f", h.gait, h.face, h.pant);
	/* a jump on the run: both at once */
	sh_begin(&h);
	{
		const held r = hold(&h, 0, 0.6f, -0.95f, 200);

		CHECK(r.airs == 1 && h.off > 0.0f, "up and right: %u jumps, %.1f along", r.airs, h.off);
	}
}

static void crawl(void)
{
	/* A full push down drifting to a side, as a thumb's does: the share
	 * under the line down's own, the length past the run line */
	static const float SIDE[][2] = { { -0.15f, 0.99f }, { -0.3f, 0.95f }, { -0.45f, 0.9f },
	                                 { 0.15f, 0.99f }, { 0.3f, 0.95f }, { 0.45f, 0.9f } };
	sh_hero h;
	held r;
	unsigned i;

	for (i = 0; i < sizeof SIDE / sizeof SIDE[0]; i++) {
		const float x = SIDE[i][0], y = SIDE[i][1], pace = 50.0f + 110.0f * fabsf(x);
		const float ms = (float)((600 + DT - 1) / DT * DT);

		sh_begin(&h);
		r = hold(&h, 0, x, y, 600);
		CHECK(h.duck > 0.99f, "down with %.2f to a side: lying %.2f", x, h.duck);
		CHECK(h.gait != SH_RUNS && h.gait != SH_WALK,
		      "down with %.2f to a side: lying and %s at once", x, h.gait == SH_RUNS ? "running" : "walking");
		CHECK(h.gait == SH_CRAWL, "down with %.2f to a side: gait %d, not a crawl", x, h.gait);
		CHECK(fabsf(fabsf(h.off) - pace * ms / 1000.0f) < 0.5f && (h.off < 0) == (x < 0),
		      "down with %.2f to a side: %.1f units in %.0f ms, not the crawl's %.1f", x, h.off, ms, pace * ms / 1000.0f);
		CHECK(fabsf(h.phase - 0.006f * ms) < 0.01f, "down with %.2f to a side: his legs' beat %.2f, not a crawl's",
		      x, h.phase);
		CHECK(h.face == (x < 0 ? -1 : 1), "down with %.2f to a side: facing %d", x, h.face);
		CHECK(r.airs == 0, "down with %.2f to a side: a jump", x);
		CHECK(h.doing == SH_DO_CRAWL, "down with %.2f to a side: the word %d, not Crawl", x, h.doing);
		/* ...and lying still again as the share goes */
		hold(&h, 0, 0.0f, 1.0f, 300);
		CHECK(h.duck > 0.99f && h.gait == SH_STAND && h.doing == SH_DO_LIE, "straight down after the crawl: gait %d", h.gait);
	}
	/* Under the side line, lying still: no leg, no ground */
	sh_begin(&h);
	hold(&h, 0, 0.1f, 0.99f, 600);
	CHECK(h.duck > 0.99f && h.gait == SH_STAND && h.phase == 0.0f && h.off == 0.0f && h.doing == SH_DO_LIE,
	      "down with 0.1 to a side: gait %d, %.1f along", h.gait, h.off);
	/* Under the line down, a left or right push walks as before */
	sh_begin(&h);
	hold(&h, 0, 0.5f, 0.5f, 600);
	CHECK(h.duck < 0.01f && h.gait == SH_WALK, "down and right under the line: lying %.2f, gait %d", h.duck, h.gait);
	/* The rule before: the gait from the push's length, the lying from its
	 * down share, both at once */
	{
		const float x = -0.3f, y = 0.95f, len = sqrtf(x * x + y * y);
		const bool lay = y >= SH_RUN, ran = (len < 1.0f ? len : 1.0f) >= SH_RUN && fabsf(x) >= SH_STILL;

		CHECK(lay && ran, "the rule before is not caught: this check proves nothing");
	}
}

static void ways(void)
{
	sh_hero h;
	held r;

	sh_begin(&h);
	r = hold(&h, 0, 0.0f, -1.0f, 500);
	CHECK(r.ways == 1 && h.got[0][SH_UP], "up held: %u ways counted", r.ways);
	/* between two ways, full: neither's share passes the line */
	r = hold(&h, 0, 0.7f, 0.7f, 300);
	CHECK(r.ways == 0 && !h.got[0][SH_DOWN] && !h.got[0][SH_RIGHT], "a push between two ways counted");
	r = hold(&h, 0, 0.0f, 0.95f, 300);
	CHECK(r.ways == 1 && h.got[0][SH_DOWN], "down: %u", r.ways);
	r = hold(&h, 0, -0.95f, 0.0f, 300);
	CHECK(r.ways == 1 && h.got[0][SH_LEFT] && r.glads == 0, "left: %u ways, %u glad", r.ways, r.glads);
	/* the other stick's push counts for it alone */
	r = hold(&h, 1, 1.0f, 0.0f, 300);
	CHECK(r.ways == 1 && r.glads == 0 && h.got[1][SH_RIGHT] && !h.got[0][SH_RIGHT], "the other stick's way");
	hold(&h, 0, 0.0f, 0.0f, 600);
	/* the fourth: glad, with the hop */
	r = hold(&h, 0, 1.0f, 0.0f, 16);
	CHECK(r.ways == 1 && r.glads == 1, "the fourth way: %u ways, %u glad", r.ways, r.glads);
	CHECK(h.air && h.jump_h == SH_GLAD_HOP, "glad with no hop");
	r = hold(&h, 0, 1.0f, 0.0f, 400);
	CHECK(h.pant > 0.4f && h.wag > 0.9f, "glad: pant %.2f wag %.2f", h.pant, h.wag);
	hold(&h, 0, 0.0f, 0.0f, DS_MS_ZYPER_HOP + DS_MS_ZYPER_PANT + 600);
	CHECK(!h.glad && h.pant < 0.05f && h.wag < 0.05f && !h.air, "glad with no end: pant %.2f wag %.2f", h.pant, h.wag);
	/* once: all four again are nothing new */
	r = hold(&h, 0, 0.0f, -1.0f, 200);
	r.ways += hold(&h, 0, 1.0f, 0.0f, 200).ways + hold(&h, 0, 0.0f, 1.0f, 200).ways + hold(&h, 0, -1.0f, 0.0f, 200).ways;
	CHECK(r.ways == 0 && r.glads == 0, "counted twice: %u", r.ways);
	/* the other gains: counted again, glad again */
	sh_recount(&h);
	CHECK(!h.got[0][SH_UP] && !h.got[1][SH_RIGHT], "the other gains kept the count");
	hold(&h, 0, 0.0f, 0.0f, 600);
	r = hold(&h, 0, 0.0f, 1.0f, 200);
	r.ways += hold(&h, 0, -1.0f, 0.0f, 200).ways + hold(&h, 0, 1.0f, 0.0f, 200).ways;
	CHECK(r.ways == 3 && r.glads == 0, "after the other gains: %u ways", r.ways);
	hold(&h, 0, 0.0f, 0.0f, 600);
	r = hold(&h, 0, 0.0f, -1.0f, 100);
	/* the fourth is up: the jump is his hop */
	CHECK(r.ways == 1 && r.glads == 1 && r.airs == 1 && h.jump_h == SH_JUMP, "glad on a jump: %u ways %u glad %u jumps", r.ways, r.glads, r.airs);
}

/* ---- his secret ------------------------------------------------------------ */

/* Steps of DT at (x, y) until he is in `mode` (or `most` ms go by): the ms it
 * took, and the events on the way */
static unsigned until_mode(sh_hero *h, float x, float y, sh_mode mode, unsigned most, unsigned *evs)
{
	unsigned t;

	for (t = 0; t < most && h->mode != mode; t += DT) *evs |= sh_step(h, 0, x, y, DT, now_ms += DT);
	return t;
}

static void asleep(void)
{
	sh_hero h;
	unsigned ev = 0, t, snores, at;
	float z;

	/* The count: hold-egg less a step, awake; one more, asleep */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG - DT);
	CHECK(h.mode == SH_PLAY, "asleep after %u ms down, before hold-egg", DS_MS_HOLD_EGG - DT);
	sh_step(&h, 0, 0.0f, 1.0f, DT, now_ms += DT);
	CHECK(h.mode == SH_SLEEP, "awake after hold-egg down (mode %d)", h.mode);
	/* a dip under the line starts it again */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG - 400);
	hold(&h, 0, 0.0f, 0.85f, DT);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG - 400);
	CHECK(h.mode == SH_PLAY, "a dip under the line did not start the count again");
	hold(&h, 0, 0.0f, 1.0f, 400 + DT);
	CHECK(h.mode == SH_SLEEP, "no sleep a whole hold-egg after the dip");
	/* a crawl counts: it is the push, not the pose */
	sh_begin(&h);
	hold(&h, 0, -0.3f, 0.95f, DS_MS_HOLD_EGG);
	CHECK(h.mode == SH_SLEEP && h.gait == SH_STAND, "crawling down for hold-egg: mode %d gait %d", h.mode, h.gait);
	CHECK(h.off < -100.0f, "the crawl went nowhere before he slept (%.1f)", h.off);

	/* Dozing off: his eyes shut at 60%, curled up at its end, his z's then */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG);
	CHECK(h.mode == SH_SLEEP && h.mode_ms < DT, "asleep at %u ms", h.mode_ms);
	for (t = h.mode_ms; t + DT < DS_MS_ZYPER_DOZE * 6 / 10; t += DT) {
		sh_step(&h, 0, 0.0f, 1.0f, DT, now_ms += DT);
		CHECK(!h.shut && !h.curled && sh_zees(&h, now_ms) == 0.0f, "his eyes shut at %u ms", h.mode_ms);
	}
	hold(&h, 0, 0.0f, 1.0f, 2 * DT);
	CHECK(h.shut && !h.curled, "his eyes at 60%% of zyper-doze: shut %d curled %d", h.shut, h.curled);
	CHECK(h.sleep > 0.9f, "his head not down at 60%% of zyper-doze (%.2f)", h.sleep);
	while (h.mode_ms + DT < DS_MS_ZYPER_DOZE) sh_step(&h, 0, 0.0f, 1.0f, DT, now_ms += DT);
	CHECK(!h.curled, "curled up before zyper-doze's end (%u ms)", h.mode_ms);
	sh_step(&h, 0, 0.0f, 1.0f, DT, now_ms += DT);
	CHECK(h.curled && sh_zees(&h, now_ms) == 1.0f && h.zees_ms < DT, "at zyper-doze: curled %d, z's %.2f from %u ms",
	      h.curled, sh_zees(&h, now_ms), h.zees_ms);
	/* his snores: SH_SNORE_AT into each breath, and no other step */
	snores = 0;
	at = 0;
	for (t = 0; t < 3 * DS_MS_ZYPER_SLEEP; t += DT) {
		const unsigned e = sh_step(&h, 0, 0.0f, 1.0f, DT, now_ms += DT);

		if (e & SH_EV_SNORE) {
			const unsigned into = (h.zees_ms - SH_SNORE_AT) % DS_MS_ZYPER_SLEEP;

			snores++;
			CHECK(into < DT, "a snore %u ms past SH_SNORE_AT into his breath", into);
			if (snores == 1) at = h.zees_ms;
		}
	}
	CHECK(snores == 3 && at >= SH_SNORE_AT && at < SH_SNORE_AT + DT, "%u snores in three breaths, the first at %u ms",
	      snores, at);
	CHECK(h.breath >= 0.0f && h.breath <= 1.0f, "his breath at %.2f", h.breath);
	/* Let go: he sleeps on */
	hold(&h, 0, 0.0f, 0.0f, 2000);
	CHECK(h.mode == SH_SLEEP && h.doing == SH_DO_STILL, "let go: mode %d, the word %d", h.mode, h.doing);

	/* The push that put him to sleep, still on and drifting to a side, never
	 * wakes him; turned another way, it does */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG + DS_MS_ZYPER_DOZE + 100);
	hold(&h, 0, 0.3f, 0.95f, 1000);
	CHECK(h.mode == SH_SLEEP && h.doing == SH_DO_CRAWL, "the held push drifting: mode %d, the word %d", h.mode, h.doing);
	hold(&h, 0, 1.0f, 0.2f, DT);
	CHECK(h.mode == SH_WAKE, "the held push turned right: still asleep");
	/* a new push down, once let go, wakes him */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG + DS_MS_ZYPER_DOZE + 100);
	hold(&h, 0, 0.0f, 0.0f, 300);
	hold(&h, 0, 0.0f, 0.5f, DT);
	CHECK(h.mode == SH_WAKE, "a new push down: still asleep");

	/* Waking: the z's go in exit, the bow and the yawn, the hind legs, up */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG + DS_MS_ZYPER_DOZE + 1000);
	hold(&h, 0, 0.0f, 0.0f, 300);
	sh_step(&h, 0, 1.0f, 0.0f, DT, now_ms += DT);
	CHECK(h.mode == SH_WAKE && !h.curled, "a push right: mode %d", h.mode);
	z = sh_zees(&h, now_ms);
	CHECK(z > 0.8f, "his z's gone at once (%.2f)", z);
	CHECK(sh_zees(&h, now_ms + DS_MS_EXIT / 2) > 0.4f && sh_zees(&h, now_ms + DS_MS_EXIT / 2) < 0.6f &&
	      sh_zees(&h, now_ms + DS_MS_EXIT) == 0.0f, "his z's not gone in exit");
	{
		float bow = 0.0f, yawn = 0.0f, reach = 0.0f;
		unsigned bow_at = 0, reach_at = 0;

		while (h.mode == SH_WAKE) {
			sh_step(&h, 0, 1.0f, 0.0f, DT, now_ms += DT);
			if (h.mode != SH_WAKE) break;
			CHECK(h.gait == SH_STAND && h.off == 0.0f, "stretching, he ran (%.1f)", h.off);
			if (h.bow > bow) { bow = h.bow; bow_at = h.mode_ms; }
			if (h.reach > reach) { reach = h.reach; reach_at = h.mode_ms; }
			if (h.yawn > yawn) yawn = h.yawn;
			CHECK(!(h.bow > 0.5f && h.reach > 0.5f), "the bow and the hind stretch at once");
		}
		CHECK(bow > 0.99f && yawn > 0.9f && reach > 0.99f, "the stretch: bow %.2f, yawn %.2f, hind legs %.2f", bow, yawn, reach);
		CHECK(bow_at < reach_at, "his hind legs before his bow");
	}
	CHECK(h.mode == SH_PLAY && h.bow == 0.0f && h.reach == 0.0f && h.yawn == 0.0f, "after the stretch: mode %d", h.mode);
	CHECK(h.mode_ms <= DT, "the stretch ended %u ms late", h.mode_ms);
	hold(&h, 0, 1.0f, 0.0f, 300);
	CHECK(h.gait == SH_RUNS && h.off > 100.0f, "after the stretch, a push right: gait %d, %.1f along", h.gait, h.off);
	{
		/* ...which took zyper-stretch */
		sh_hero w;
		unsigned took = 0;

		sh_begin(&w);
		hold(&w, 0, 0.0f, 1.0f, DS_MS_HOLD_EGG + DS_MS_ZYPER_DOZE + 100);
		hold(&w, 0, 0.0f, 0.0f, 300);
		sh_step(&w, 0, 0.0f, -0.5f, DT, now_ms += DT);
		while (w.mode == SH_WAKE && took < 5000) { sh_step(&w, 0, 0.0f, -0.5f, DT, now_ms += DT); took += DT; }
		CHECK(took >= DS_MS_ZYPER_STRETCH && took < DS_MS_ZYPER_STRETCH + DT, "the stretch took %u ms", took);
	}
	(void)ev;
}

static void flies(void)
{
	sh_hero h;
	unsigned ev = 0, t;
	int jumps = 0;
	bool was;

	/* Held up: jumping, then once he lands, the cape */
	sh_begin(&h);
	for (t = 0; t < DS_MS_HOLD_EGG; t += DT) {
		was = h.air;
		sh_step(&h, 0, 0.0f, -1.0f, DT, now_ms += DT);
		jumps += h.air && !was;
		CHECK(h.mode == SH_PLAY, "up: his cape before hold-egg");
	}
	CHECK(jumps >= 10, "up for hold-egg: %d jumps", jumps);
	t = until_mode(&h, 0.0f, -1.0f, SH_CAPE, 1000, &ev);
	CHECK(h.mode == SH_CAPE && !h.air && h.up_ms >= DS_MS_HOLD_EGG, "no cape after landing (mode %d)", h.mode);
	CHECK(t <= DS_MS_ZYPER_HOP, "the cape %u ms after hold-egg: not at the landing", t);
	CHECK(h.doing == SH_DO_JUMP, "in his cape, up held: the word %d", h.doing);
	hold(&h, 0, 0.0f, -1.0f, DS_MS_MOVE);
	CHECK(h.cape > 0.99f && h.squash == 1.0f, "his cape at move: %.2f", h.cape);
	hold(&h, 0, 0.0f, -1.0f, DS_MS_HOLD_CAPE);
	CHECK(h.mode == SH_CAPE && h.squash < 1.0f, "no crouch after hold-cape (squash %.2f)", h.squash);
	ev = 0;
	t = until_mode(&h, 0.0f, -1.0f, SH_FLY, 1000, &ev);
	CHECK(h.mode == SH_FLY && (ev & SH_EV_OFF) && t <= DS_MS_PRESS, "no take-off after press (%u ms, ev %u)", t, ev);
	CHECK(h.side == h.face, "flying off his way");
	/* zyper-fly, away at SH_FLY_ALONG along and SH_FLY_UP up */
	ev = 0;
	t = until_mode(&h, 0.0f, -1.0f, SH_AWAY, 5000, &ev);
	CHECK(h.mode == SH_AWAY && t >= DS_MS_ZYPER_FLY && t < DS_MS_ZYPER_FLY + DT, "away after %u ms, not zyper-fly", t);
	CHECK(fabsf(h.sx - SH_FLY_ALONG) < 1.0f && fabsf(h.fy - SH_FLY_UP) < 1.0f, "away at %.0f, %.0f", h.sx, h.fy);
	CHECK(!sh_seen(&h), "away, and still on the strip");
	/* Held: away. Let go: back after hold-away, with the softer whoosh */
	ev = 0;
	hold(&h, 0, 0.0f, -1.0f, 3000);
	CHECK(h.mode == SH_AWAY && h.doing == SH_DO_JUMP, "the stick held: back (mode %d)", h.mode);
	ev = 0;
	sh_step(&h, 0, 0.0f, 0.0f, DT, now_ms += DT);
	CHECK(h.mode == SH_BACK, "let go: not back");
	/* landing where he took off, in zyper-return */
	ev = 0;
	t = until_mode(&h, 0.0f, 0.0f, SH_PLAY, 5000, &ev);
	CHECK(t >= DS_MS_ZYPER_RETURN && t < DS_MS_ZYPER_RETURN + DT, "back in %u ms, not zyper-return", t);
	CHECK(h.sx == 0.0f && h.fy == 0.0f && h.fly == 0.0f && h.squash < 1.0f && h.glad,
	      "landed at %.0f, %.0f, squash %.2f, glad %d", h.sx, h.fy, h.squash, h.glad);
	hold(&h, 0, 0.0f, 0.0f, DS_MS_EXIT + DT);
	CHECK(h.cape == 0.0f && !h.folding, "his cape not folded in exit (%.2f)", h.cape);
	hold(&h, 0, 0.0f, 0.0f, DS_MS_ZYPER_PANT);
	CHECK(!h.glad, "proud with no end");
	/* let go early: away for hold-away, then back */
	sh_begin(&h);
	until_mode(&h, 0.0f, -1.0f, SH_FLY, DS_MS_HOLD_EGG + 2000, &ev);
	ev = 0;
	t = until_mode(&h, 0.0f, 0.0f, SH_BACK, 5000, &ev);
	CHECK((ev & SH_EV_BACK) && t >= DS_MS_ZYPER_FLY + DS_MS_HOLD_AWAY && t < DS_MS_ZYPER_FLY + DS_MS_HOLD_AWAY + 2 * DT,
	      "let go in flight: back after %u ms, not zyper-fly and hold-away", t);
}

/* The same pushes count the same ways and the same glads with his secret as
 * without: a script whose holds are 5.5 s (he sleeps, wakes, flies off and
 * comes back) against the same with 4.5 s holds (he never does) */
static void same_count(void)
{
	static const float SCRIPT[][3] = {
		{ 0.0f, 1.0f, 0 }, { 0.0f, 0.0f, 800 }, { -1.0f, 0.0f, 1600 }, { 0.0f, 0.0f, 400 },
		{ 0.0f, -1.0f, 0 }, { 0.0f, 0.0f, 3000 }, { 1.0f, 0.0f, 600 }, { 0.0f, 0.0f, 400 },
	};
	unsigned ways[2] = { 0, 0 }, glads[2] = { 0, 0 }, seen[2] = { 0, 0 };
	bool got[SH_WAYS];
	int run, i, w;

	for (run = 0; run < 2; run++) {
		sh_hero h;
		const unsigned egg = run ? DS_MS_HOLD_EGG + 500 : DS_MS_HOLD_EGG - 500;

		sh_begin(&h);
		for (i = 0; i < (int)(sizeof SCRIPT / sizeof SCRIPT[0]); i++) {
			const unsigned ms = SCRIPT[i][2] > 0 ? (unsigned)SCRIPT[i][2] : egg;
			unsigned t;

			for (t = 0; t < ms; t += DT) {
				const unsigned e = sh_step(&h, 0, SCRIPT[i][0], SCRIPT[i][1], DT, now_ms += DT);

				ways[run] += (e & SH_EV_WAY) != 0;
				glads[run] += (e & SH_EV_GLAD) != 0;
				seen[run] |= 1u << h.mode;
			}
		}
		for (w = 0; w < SH_WAYS; w++) {
			if (!run) got[w] = h.got[0][w];
			else CHECK(got[w] == h.got[0][w], "way %d counted %d with his secret, %d without", w, h.got[0][w], got[w]);
		}
	}
	CHECK(seen[0] == 1u << SH_PLAY, "the script without his secret reached it (modes %#x)", seen[0]);
	CHECK(seen[1] == ((1u << SH_PLAY) | (1u << SH_SLEEP) | (1u << SH_WAKE) | (1u << SH_CAPE) | (1u << SH_FLY) |
	                  (1u << SH_AWAY) | (1u << SH_BACK)),
	      "the script with his secret missed some of it (modes %#x)", seen[1]);
	CHECK(ways[0] == ways[1] && ways[0] == 4 && glads[0] == glads[1] && glads[0] == 1,
	      "with his secret %u ways and %u glads, without %u and %u", ways[1], glads[1], ways[0], glads[0]);
}

/* ---- his z's ---------------------------------------------------------------- */

static void zees(void)
{
	int i, t, w, h, x, y;

	for (i = 0; i < ZY_ZEES; i++) {
		uint8_t c[ZY_ZEE_MAX][ZY_ZEE_MAX];
		int white = 0, out = 0, other = 0;

		zy_zee(i, c, &w, &h);
		CHECK(h == 4 + i + 2 && w <= ZY_ZEE_MAX && h <= ZY_ZEE_MAX, "z %d: %d x %d cells", i, w, h);
		for (y = 0; y < ZY_ZEE_MAX; y++)
			for (x = 0; x < ZY_ZEE_MAX; x++) {
				white += c[y][x] == ZY_BEARD;
				out += c[y][x] == ZY_OUT;
				other += c[y][x] != ZY_BEARD && c[y][x] != ZY_OUT && c[y][x] != ZY_NONE;
				if (c[y][x] == ZY_BEARD)
					CHECK(x > 0 && y > 0 && x < w - 1 && y < h - 1, "z %d: its white at the edge", i);
			}
		CHECK(white >= 2 * (h - 2) && out > white && other == 0, "z %d: %d white, %d round, %d other", i, white, out, other);
		/* its top and bottom rows whole: a z */
		for (x = 1; x < w - 1; x++) CHECK(c[1][x] == ZY_BEARD && c[h - 2][x] == ZY_BEARD, "z %d is no z", i);
	}
	/* in, over its first 900 ms; out and in again over zyper-z, a third of
	 * it after the last */
	for (i = 0; i < ZY_ZEES; i++) {
		int dx, dy;

		CHECK(zy_zee_at(i, 0, &dx, &dy) == 0.0f, "z %d shows at once", i);
	}
	for (t = 900; t < 900 + 3 * (int)DS_MS_ZYPER_Z; t += 10) {
		float a[ZY_ZEES];
		int dx[ZY_ZEES], dy[ZY_ZEES], ww[ZY_ZEES], hh[ZY_ZEES];

		for (i = 0; i < ZY_ZEES; i++) {
			uint8_t c[ZY_ZEE_MAX][ZY_ZEE_MAX];

			a[i] = zy_zee_at(i, (uint32_t)t, &dx[i], &dy[i]);
			zy_zee(i, c, &ww[i], &hh[i]);
			CHECK(a[i] >= 0.0f && a[i] <= 1.0f, "z %d at %.2f", i, a[i]);
			{
				int dx2, dy2;
				const float later = zy_zee_at(i, (uint32_t)t + DS_MS_ZYPER_Z, &dx2, &dy2);

				CHECK(fabsf(later - a[i]) < 1e-4f && dx2 == dx[i] && dy2 == dy[i], "z %d not the same a zyper-z later", i);
			}
			if (i) {
				int dx2, dy2;
				const float first = zy_zee_at(0, (uint32_t)t + (unsigned)i * DS_MS_ZYPER_Z / ZY_ZEES, &dx2, &dy2);

				CHECK(fabsf(a[i] - first) < 1e-3f, "z %d at %d ms: %.3f, not the first's a third later (%.3f)",
				      i, t, a[i], first);
			}
		}
		/* each in its lane: no z on another's white, an outline on an
		 * outline at most */
		for (i = 1; i < ZY_ZEES; i++)
			CHECK(dx[i] >= dx[i - 1] + ww[i - 1] - 1 || dy[i] >= dy[i - 1] + hh[i - 1] - 1,
			      "z %d over z %d at %d ms", i, i - 1, t);
	}
}

/* ---- his word ------------------------------------------------------------ */

static void word(void)
{
	static const char *const NAME[SH_DOS] = { "Still", "Walk", "Run", "Look Up", "Look Down", "Jump", "Lie Down",
	                                           "Crawl" };
	int seen[SH_DOS] = { 0 }, ix, iy, d;

	for (ix = -10; ix <= 10; ix++)
		for (iy = -10; iy <= 10; iy++) {
			const float x = (float)ix / 10.0f, y = (float)iy / 10.0f;
			sh_hero h;
			held r;
			bool jumps, lies, up, down;

			sh_begin(&h);
			r = hold(&h, 0, x, y, 600);
			jumps = r.airs > 0;
			lies = h.duck > 0.5f;
			up = h.pitch > 0.05f;
			down = h.pitch < -0.05f;
			CHECK(h.doing < SH_DOS, "no word at %.1f, %.1f", x, y);
			if (h.doing >= SH_DOS) continue;
			seen[h.doing]++;
#define SAYS(w, c, what) CHECK((h.doing == (w)) == (c), "at %.1f, %.1f the word is %s and he %s " what, x, y, \
			               NAME[h.doing], (c) ? "does" : "does not")
			SAYS(SH_DO_JUMP, jumps, "jump");
			SAYS(SH_DO_LIE, lies && h.gait == SH_STAND && h.phase == 0.0f, "lie down, still");
			SAYS(SH_DO_CRAWL, lies && h.gait == SH_CRAWL, "crawl");
			CHECK(!lies || (h.gait != SH_WALK && h.gait != SH_RUNS), "at %.1f, %.1f he lies and %s at once", x, y,
			      h.gait == SH_RUNS ? "runs" : "walks");
			SAYS(SH_DO_RUN, h.gait == SH_RUNS && !jumps && !lies, "only run");
			SAYS(SH_DO_WALK, h.gait == SH_WALK && !jumps && !lies, "only walk");
			SAYS(SH_DO_LOOK_UP, up && h.gait == SH_STAND && !jumps, "only look up");
			SAYS(SH_DO_LOOK_DOWN, down && h.gait == SH_STAND && !lies, "only look down");
			SAYS(SH_DO_STILL, !up && !down && h.gait == SH_STAND && !jumps && !lies, "nothing");
#undef SAYS
			if (h.doing == SH_DO_LOOK_UP || h.doing == SH_DO_LOOK_DOWN || h.doing == SH_DO_STILL)
				CHECK(h.phase == 0.0f, "at %.1f, %.1f the word is %s and his legs go", x, y, NAME[h.doing]);
		}
	for (d = 0; d < SH_DOS; d++) CHECK(seen[d] > 0, "no push has him %s", NAME[d]);
	/* the rule before: a word from the push's length alone, "Run" for a jump */
	{
		sh_hero h;

		sh_begin(&h);
		hold(&h, 0, 0.0f, -1.0f, 100);
		CHECK(h.doing != SH_DO_RUN && h.gait != SH_RUNS, "a full push up is still a run");
	}
}

/* ---- his drawing --------------------------------------------------------- */

typedef struct { int top, bottom, left, right, foot, n[ZY_COLORS]; } box;

static box drawn(const sh_hero *h, uint32_t now)
{
	uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
	box b = { ZY_BODY_ROWS, -1, ZY_BODY_COLS, -1, ZY_BODY_COLS, { 0 } };
	int x, y;

	sh_cells(h, now, c);
	for (y = 0; y < ZY_BODY_ROWS; y++)
		for (x = 0; x < ZY_BODY_COLS; x++) {
			CHECK(c[y][x] < ZY_COLORS, "a cell of no color");
			b.n[c[y][x] < ZY_COLORS ? c[y][x] : 0]++;
			if (!c[y][x]) continue;
			if (y < b.top) b.top = y;
			if (y > b.bottom) b.bottom = y;
			if (x < b.left) b.left = x;
			if (x > b.right) b.right = x;
		}
	/* the back of his lowest row: where his hind paws are */
	for (x = 0; b.bottom >= 0 && x < ZY_BODY_COLS; x++)
		if (c[b.bottom][x]) { b.foot = x; break; }
	return b;
}

static void whole(const char *what, const box *b)
{
	CHECK(b->top > 0 && b->left > 0 && b->right < ZY_BODY_COLS - 1, "%s: cut by the grid (top %d, %d to %d)", what, b->top, b->left, b->right);
	CHECK(b->bottom <= ZY_BODY_ROWS - 2, "%s: under the ground (row %d)", what, b->bottom);
}

static void drawing(void)
{
	sh_hero h;
	box stand, b;
	float y;
	int c;

	sh_begin(&h);
	stand = drawn(&h, 0);
	whole("standing", &stand);
	CHECK(stand.bottom == ZY_BODY_ROWS - 2, "standing: his feet on row %d, not the ground's", stand.bottom);
	/* 76 units of him, a cell 3.2 */
	CHECK(stand.bottom - stand.top + 1 >= 22 && stand.bottom - stand.top + 1 <= 25, "standing: %d cells tall", stand.bottom - stand.top + 1);
	for (c = ZY_COAT; c <= ZY_INK; c++) CHECK(stand.n[c] > 0, "standing: color %d not drawn", c);
	CHECK(stand.n[ZY_TONGUE] == 0, "his tongue out at rest");
	CHECK(stand.n[ZY_INK] >= 4, "standing: his eye and nose are %d cells", stand.n[ZY_INK]);
	/* his head each way, whole */
	for (y = -0.85f; y <= 0.86f; y += 0.17f) {
		sh_begin(&h);
		hold(&h, 0, 0.0f, y, 600);
		b = drawn(&h, now_ms);
		whole("his head turned", &b);
		CHECK(b.bottom == ZY_BODY_ROWS - 2, "his head turned: feet on row %d", b.bottom);
	}
	sh_begin(&h);
	hold(&h, 0, 0.0f, -0.85f, 600);
	b = drawn(&h, 0);
	CHECK(b.top < stand.top, "his head up no higher (%d, standing %d)", b.top, stand.top);
	/* the jump's top: all of him 13 cells up, and within the grid */
	sh_begin(&h);
	hold(&h, 0, 0.0f, -1.0f, DS_MS_ZYPER_HOP / 2);
	CHECK(h.air && h.jy > SH_JUMP - 2.0f, "not at the jump's top (%.1f)", h.jy);
	b = drawn(&h, 0);
	whole("jumping", &b);
	CHECK(b.bottom <= ZY_BODY_ROWS - 2 - 8, "jumping: his feet on row %d", b.bottom);
	/* lying: low and long */
	sh_begin(&h);
	hold(&h, 0, 0.0f, 1.0f, 600);
	b = drawn(&h, 0);
	whole("lying", &b);
	CHECK(b.top >= stand.top + 5, "lying: his top on row %d, standing %d", b.top, stand.top);
	/* ...with his back legs back, behind him, as a dog lies: the hind paws
	 * past where they stand, not tucked forward under him */
	CHECK(b.foot <= stand.foot - 4, "lying: his hind paws at column %d, standing at %d: not back",
	      b.foot, stand.foot);
	/* crawling: low and long at every beat, and his legs move */
	sh_begin(&h);
	{
		uint8_t was[ZY_BODY_ROWS][ZY_BODY_COLS], cur[ZY_BODY_ROWS][ZY_BODY_COLS];
		int moved = 0;

		hold(&h, 0, 0.3f, 0.95f, 600);
		sh_cells(&h, now_ms, was);
		for (c = 0; c < 40; c++) {
			hold(&h, 0, 0.3f, 0.95f, 32);
			b = drawn(&h, now_ms);
			whole("crawling", &b);
			CHECK(b.top >= stand.top + 5, "crawling: his top on row %d, standing %d", b.top, stand.top);
			sh_cells(&h, now_ms, cur);
			moved += memcmp(was, cur, sizeof cur) != 0;
			memcpy(was, cur, sizeof cur);
		}
		CHECK(moved >= 10, "crawling: his legs moved in %d of 40 frames", moved);
	}
	/* His secret, each pose whole at every step: asleep, curled up and low,
	 * his eyes a dash; waking, his bow (rump up, head down) and his hind
	 * stretch, his paws on the ground; his cape in its two colors; flying */
	sh_begin(&h);
	{
		static const float WAY[][3] = {
			{ 0.0f, 1.0f, DS_MS_HOLD_EGG + DS_MS_ZYPER_DOZE + 2000 }, { 0.0f, 0.0f, 600 },
			{ 1.0f, 0.0f, DS_MS_ZYPER_STRETCH + 300 }, { 0.0f, 0.0f, 600 },
			{ 0.0f, -1.0f, DS_MS_HOLD_EGG + 2000 }, { 0.0f, -1.0f, 1000 }, { 0.0f, 0.0f, 2500 },
		};
		bool curled = false, bowed = false, reached = false, caped = false, flew = false;
		unsigned i, t;

		for (i = 0; i < sizeof WAY / sizeof WAY[0]; i++)
			for (t = 0; t < (unsigned)WAY[i][2]; t += DT) {
				sh_step(&h, 0, WAY[i][0], WAY[i][1], DT, now_ms += DT);
				if (!sh_seen(&h)) continue;
				b = drawn(&h, now_ms);
				if (b.bottom > ZY_BODY_ROWS - 2 || b.top <= 0 || b.left <= 0 || b.right >= ZY_BODY_COLS - 1)
					fprintf(stderr, "  in mode %d at %u ms: sleep %.2f curled %d bow %.2f reach %.2f cape %.2f fly %.2f\n",
					        h.mode, h.mode_ms, h.sleep, h.curled, h.bow, h.reach, h.cape, h.fly);
				whole("his secret", &b);
				if (h.curled && !curled) {
					curled = true;
					CHECK(b.top >= stand.top + 8, "curled up: his top on row %d, standing %d", b.top, stand.top);
					CHECK(b.bottom == ZY_BODY_ROWS - 2, "curled up: on row %d, not the ground's", b.bottom);
					CHECK(b.n[ZY_INK] < stand.n[ZY_INK], "asleep: his eye open (%d ink, standing %d)",
					      b.n[ZY_INK], stand.n[ZY_INK]);
				}
				if (h.bow > 0.99f && !bowed) {
					uint8_t c[ZY_BODY_ROWS][ZY_BODY_COLS];
					int x, first = -1;

					bowed = true;
					sh_cells(&h, now_ms, c);
					for (x = 0; x < ZY_BODY_COLS && first < 0; x++) if (c[b.top][x]) first = x;
					CHECK(first < ZY_BODY_COLS / 2, "the bow: his top at column %d, not his rump", first);
					CHECK(b.bottom == ZY_BODY_ROWS - 2, "the bow: off the ground (row %d)", b.bottom);
					CHECK(b.n[ZY_TONGUE] > 0, "the bow: no yawn");
				}
				if (h.reach > 0.99f && !reached) {
					reached = true;
					CHECK(b.bottom == ZY_BODY_ROWS - 2, "the hind stretch: off the ground (row %d)", b.bottom);
				}
				if (h.cape > 0.99f && h.mode == SH_CAPE && !caped) {
					caped = true;
					CHECK(b.n[ZY_CAPE] > 20 && b.n[ZY_CAPE_IN] > 0, "his cape: %d cells and %d of lining",
					      b.n[ZY_CAPE], b.n[ZY_CAPE_IN]);
				}
				flew = flew || (h.fly > 0.99f && b.n[ZY_CAPE] > 20);
			}
		CHECK(curled && bowed && reached && caped && flew, "a pose never drawn: curled %d, bow %d, hind %d, cape %d, flying %d",
		      curled, bowed, reached, caped, flew);
		CHECK(h.mode == SH_PLAY && h.cape == 0.0f, "the walk through his secret ended in mode %d", h.mode);
	}
	/* glad: his tongue */
	sh_begin(&h);
	hold(&h, 0, 0.0f, -1.0f, 32); hold(&h, 0, 0.0f, 1.0f, 32); hold(&h, 0, -1.0f, 0.0f, 32);
	CHECK(hold(&h, 0, 1.0f, 0.0f, 600).glads == 1, "not glad");
	b = drawn(&h, now_ms);
	whole("glad", &b);
	CHECK(b.n[ZY_TONGUE] > 0, "glad: no tongue");
	/* running, each beat of his legs */
	sh_begin(&h);
	for (c = 0; c < 40; c++) {
		hold(&h, 0, 1.0f, 0.0f, 32);
		b = drawn(&h, now_ms);
		whole("running", &b);
	}
}

/* Walking and running, a whole step in frames of a cell of ground each: his
 * four legs each in their own time (two legs that swing as one, or a pair
 * against a pair, draw the step's way back as its way out, so frames repeat),
 * and, walking, paws on the ground in every frame that go back a cell with it */
static void gaits(void)
{
	static uint8_t c[ZY_WALK_CELLS][ZY_BODY_ROWS][ZY_BODY_COLS];
	int run, i, j, x, y;

	for (run = 0; run < 2; run++) {
		for (i = 0; i < ZY_WALK_CELLS; i++) {
			const zy_body_pose p = { .phase = (float)i * 2.0f / ZY_WALK_CELLS, .gait = run ? ZY_BODY_RUN : ZY_BODY_WALK, .squash = 1.0f };

			zy_body(&p, 0, c[i]);
			for (j = 0; j < i; j++)
				CHECK(memcmp(c[i], c[j], sizeof c[i]) != 0, "%s: frames %d and %d of a step are one", run ? "running" : "walking", j, i);
		}
		if (run) continue;
		for (i = 0; i < ZY_WALK_CELLS; i++) {
			const int n = (i + 1) % ZY_WALK_CELLS;
			int low = 0, kept = 0;

			for (y = 0; y < ZY_BODY_ROWS; y++)
				for (x = 0; x < ZY_BODY_COLS; x++)
					if (c[i][y][x]) low = y;
			for (x = 1; x < ZY_BODY_COLS; x++) kept += c[i][low][x] && c[n][low][x - 1];
			CHECK(low == ZY_BODY_ROWS - 2 || low == ZY_BODY_ROWS - 3, "walking: his lowest paw on row %d in frame %d", low, i);
			CHECK(kept >= 3, "walking: from frame %d to %d his paws slide on the ground (%d cells kept)", i, n, kept);
		}
	}
}

int main(void)
{
	gaits();
	hills();
	up_and_down();
	along();
	crawl();
	ways();
	asleep();
	flies();
	same_count();
	zees();
	word();
	drawing();
	if (fails) {
		fprintf(stderr, "check-stickhero: %d failed\n", fails);
		return 1;
	}
	printf("check-stickhero: Try It's hills keep their greens; Zyper looks, jumps, lies down, crawls (never lying and running at once), his word says so, he counts a stick's four ways and is glad once; held 5 s he sleeps, wakes with a stretch, flies off in his cape and comes back, on time, his word and the count the same\n");
	return 0;
}
