/* SPDX-License-Identifier: GPL-3.0-only */
/* The sticks' calibration (src/stickcal.h) on the R36S's stick reader
 * (src/device/rocknix_sticks.c), against a folder standing for the joypad
 * driver's (plastron's 8-px2-joypad-stick-tuning):
 *
 *   - the gain: a reach measured at gain 100 meets full scale at 98% of
 *     it, so my R36S-V21's X to the left, 652 at gain 100 (1304 at
 *     the board's 200), gets 282; a full reach of 1800 gets 102; a reach
 *     whose gain the driver does not take (outside 1..1000) gets none;
 *   - at the start: only the directions the database keeps are written,
 *     each its gain and a line end, into its own file; a kept value with
 *     no gain is left out; nothing kept, nothing written (the device
 *     tree's gains, as before);
 *   - for the measure: every direction at 100;
 *   - the gains in force read back, and written back (a cancel);
 *   - the device tree's gains from the joypad's of_node, a missing one the
 *     driver's 180, each reported direction the tree's same side unless its
 *     axis is inverted (invert-abs*), then the other side's, as the driver
 *     applies the gain before the invert; Reset deleting what is kept and
 *     writing those;
 *   - the unit: a driver that says it reads millivolts (abs_unit, plastron's
 *     9-px2-joypad-stick-millivolts) has reaches with keys of their own
 *     (stick.mv.*): the ADC's count's are converted into them once and stay
 *     as they were for an older version, and Reset deletes both; one that
 *     does not say it (an older system's, on the same device tree, and
 *     brick-pad) is given the first keys as before and nothing is converted,
 *     after a Roll Back from the other too;
 *   - the measure (the lab's rules): no spin before both sticks rest, a
 *     stick held pushed never rests; the left stick spun round its edge
 *     done once every way counts and the outline has held still 1 s, then
 *     the right; its reaches each axis's furthest each way at gain 100; a
 *     reach further starts the hold again; a spin under 60% never ends;
 *   - a reader whose sticks take no gains now (no folder): nothing written,
 *     read or measured, and Reset only deletes what is kept; a reader that
 *     learns a direction as it goes (its gain negative) measured on the
 *     scale that gain comes to.
 *
 *   - a stick skipped (a broken one never ends its spin): the left
 *     skipped, the right measured and kept alone, the left's reaches
 *     unchanged and its gains what they were; the right skipped after the
 *     left measured; both skipped keep nothing and put the gains back; no
 *     skip before the spin (the rest has no stick);
 *
 * Each case from before the stick readers had a file each runs as it
 * did, through the shared calibration and the R36S's reader. The shared
 * files naming no handheld and no reader: tools/stickcal-modular-check.py,
 * which make check-stickcal runs too.
 *
 *   make check-stickcal
 */
#include "../src/stickcal.h"
#include "../src/device/rocknix_sticks.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int fails;

#define CHECK(c, ...) do { if (!(c)) { fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); fails++; } } while (0)

static char dir[64];

/* The shared calibration (src/stickcal.c) on the R36S's reader, its folder
 * `at` */
static int apply_at(db *d, const char *at)
{
	rocknix_sticks_at(at);
	return stickcal_apply(d);
}

static int measure_at(const char *at)
{
	rocknix_sticks_at(at);
	return stickcal_measure();
}

static bool read_at(const char *at, int g[STICKCAL_DIRS])
{
	rocknix_sticks_at(at);
	return stickcal_read(g);
}

static int write_at(const char *at, const int g[STICKCAL_DIRS])
{
	rocknix_sticks_at(at);
	return stickcal_write(g);
}

static int reset_at(db *d, const char *at)
{
	rocknix_sticks_at(at);
	return stickcal_reset(d);
}

/* The file of direction i: its text, "" when absent */
static const char *file(int i)
{
	static char text[32];
	char path[128];
	FILE *f;
	size_t n;

	snprintf(path, sizeof path, "%s/%s_tuning", dir, stickcal_name(i));
	text[0] = '\0';
	if (!(f = fopen(path, "r"))) return text;
	n = fread(text, 1, sizeof text - 1, f);
	text[n] = '\0';
	fclose(f);
	return text;
}

/* The eight files, empty, as the driver has them (the launcher opens them
 * to write, never makes them) */
static void files_fresh(void)
{
	int i;

	for (i = 0; i < STICKCAL_DIRS; i++) {
		char path[128];
		FILE *f;

		snprintf(path, sizeof path, "%s/%s_tuning", dir, stickcal_name(i));
		if ((f = fopen(path, "w"))) fclose(f);
	}
}

/* A device tree property, a big-endian u32, into dir/of_node */
static void prop(const char *name, unsigned v)
{
	char path[160];
	unsigned char b[4] = { (unsigned char)(v >> 24), (unsigned char)(v >> 16), (unsigned char)(v >> 8),
	                       (unsigned char)v };
	FILE *f;

	snprintf(path, sizeof path, "%s/of_node/%s", dir, name);
	if ((f = fopen(path, "wb"))) {
		if (v != ~0u) fwrite(b, 1, sizeof b, f);
		fclose(f);
	}
}

/* What the driver says it reads in, NULL for one that has no such file */
static void unit_said(const char *said)
{
	char path[128];
	FILE *f;

	snprintf(path, sizeof path, "%s/abs_unit", dir);
	unlink(path);
	if (said && (f = fopen(path, "w"))) {
		fputs(said, f);
		fclose(f);
	}
}

/* ---- the measure, on a stick modelled as my R36S-V21's ---------------------
 *
 * At gain 100, each axis's ends (#558's log at the board's 200, halved; a
 * side that met 1800 there modelled 10% past it, as the lab does): a push is
 * a point in the round gate, each axis mapped to its own ends. */
static const int ENDS[2][2][2] = {
	{ { -652, 995 }, { -831, 707 } },   /* left: x, y */
	{ { -995, 615 }, { -817, 788 } },   /* right: rx, ry */
};

static void model(int stick, float px, float py, int out[2])
{
	const float p[2] = { px, py };
	int k;

	for (k = 0; k < 2; k++)
		out[k] = (int)lroundf(p[k] >= 0 ? p[k] * (float)ENDS[stick][k][1] : -p[k] * (float)ENDS[stick][k][0]);
}

/* Reads every 16 ms from `t0` for `ms`: stick `stick` turned round at `reach`
 * of its gate, a turn in 1.1 s (the lab's Spin), the other let go; the
 * last event that was not SC_EV_NONE, and when */
static sc_event spin(stickcal_run *r, int stick, float reach, uint32_t t0, int ms, uint32_t *at)
{
	sc_event last = SC_EV_NONE;
	int t;

	for (t = 0; t <= ms; t += 16) {
		const float a = (float)t / 1100.0f * 6.2831853f;
		int l[2] = { 0, 0 }, rr[2] = { 0, 0 };
		sc_event e;

		model(stick, reach * cosf(a), reach * sinf(a), stick ? rr : l);
		e = stickcal_step(r, l, rr, t0 + (uint32_t)t);
		if (e != SC_EV_NONE) {
			last = e;
			if (at) *at = t0 + (uint32_t)t;
			if (e == SC_EV_NEXT || e == SC_EV_DONE) break;
		}
	}
	return last;
}

/* Both sticks let go from `t0` until the rest is read; when it was */
static uint32_t rest(stickcal_run *r, uint32_t t0)
{
	const int zero[2] = { 0, 0 };
	uint32_t t;

	for (t = t0; t < t0 + 5000; t += 16)
		if (stickcal_step(r, zero, zero, t) == SC_EV_RESTED) return t;
	return t;
}

static void measure_checks(void)
{
	static const int board[STICKCAL_DIRS] = { 200, 200, 200, 200, 200, 200, 200, 200 };
	const int zero[2] = { 0, 0 }, held[2] = { 700, 0 };
	stickcal_run r;
	uint32_t at = 0, t;
	int reach[4], i, k;
	sc_event e;

	/* No spin before both sticks rest: 600 ms of still reads */
	stickcal_begin(&r, board, 1000);
	for (t = 1000; t < 1000 + STICKCAL_REST_MS; t += 16)
		CHECK(stickcal_step(&r, zero, zero, t) == SC_EV_NONE, "rested before %d ms", STICKCAL_REST_MS);
	CHECK(stickcal_step(&r, zero, zero, 1000 + STICKCAL_REST_MS) == SC_EV_RESTED, "no rest after %d ms",
	      STICKCAL_REST_MS);
	CHECK(r.stage == SC_GO && r.stick == 0, "the left stick first");

	/* A stick held pushed (700 at 100 is 1400 on the board's scale) never
	 * rests */
	stickcal_begin(&r, board, 1000);
	for (t = 1000; t < 4000; t += 16) stickcal_step(&r, held, zero, t);
	CHECK(r.stage == SC_REST, "a stick held pushed taken as rest");

	/* The left stick spun: done once every way counts and the outline
	 * held still 1 s; then the right one */
	stickcal_begin(&r, board, 0);
	rest(&r, 0);
	CHECK(r.stage == SC_GO, "not spinning after the rest");
	e = spin(&r, 0, 1.0f, 1000, 12000, &at);
	CHECK(e == SC_EV_NEXT, "the left stick's spin did not end (%d)", (int)e);
	for (k = 0; k < STICKCAL_WAYS; k++) CHECK(stickcal_way_steady(&r, 0, k), "left way %d not counted", k);
	/* Past a turn for every way's second visit, and the hold after */
	CHECK(at >= 1000 + 1100 + STICKCAL_HOLD_MS && at < 1000 + 3 * 1100 + STICKCAL_HOLD_MS,
	      "ended %u ms in, not after a second visit each way and the hold", (unsigned)(at - 1000));
	CHECK(r.stick == 1 && r.stage == SC_GO, "not on the right stick after the left");
	stickcal_reaches(&r, 0, reach);
	for (i = 0; i < 4; i++) {
		const int want = i % 2 ? ENDS[0][i / 2][1] : -ENDS[0][i / 2][0];

		CHECK(reach[i] <= want && reach[i] >= want * 99 / 100, "left reach %d: %d, not %d", i, reach[i], want);
	}
	/* The short side's outline at 72% of full scale, the long one past it */
	CHECK(fabsf(r.rec[0].bins[STICKCAL_BINS / 2] - 0.724f) < 0.02f, "the outline's left %.3f, not 0.72",
	      (double)r.rec[0].bins[STICKCAL_BINS / 2]);
	CHECK(r.rec[0].bins[0] > 1.0f, "the outline's right %.3f, not past the end", (double)r.rec[0].bins[0]);
	e = spin(&r, 1, 1.0f, at + 16, 12000, &at);
	CHECK(e == SC_EV_DONE && r.stage == SC_DONE, "the right stick's spin did not end (%d)", (int)e);
	stickcal_reaches(&r, 1, reach);
	CHECK(reach[1] <= 615 && reach[1] >= 609, "right stick's rx pos %d, not 615", reach[1]);
	CHECK(stickcal_hold_fill(&r, at) == 1.0f, "done, the ring not full");

	/* A reach further starts the hold again */
	stickcal_begin(&r, board, 0);
	rest(&r, 0);
	at = 0;
	spin(&r, 0, 0.9f, 1000, 4400, NULL);
	CHECK(r.stage == SC_HOLD || r.stage == SC_GO, "stage %d after a short spin", (int)r.stage);
	if (r.stage == SC_HOLD) {
		const uint32_t t0 = r.hold_t0;
		int l[2];

		model(0, 1.0f, 0.0f, l);
		stickcal_step(&r, l, zero, t0 + 500);
		CHECK(r.hold_t0 == t0 + 500, "a reach 10%% further did not start the hold again");
	}

	/* A spin under 60% never ends */
	stickcal_begin(&r, board, 0);
	rest(&r, 0);
	e = spin(&r, 0, 0.27f, 1000, 15000, NULL);
	CHECK(r.stage == SC_GO && r.stick == 0, "a gentle spin ended the measure (%d)", (int)e);
	CHECK(stickcal_hold_fill(&r, 16000) == 0.0f, "a gentle spin filled the ring");
}

/* A stick skipped (src/stickcal.h's stickcal_skip, stickcal_finish): the
 * card's database `d` and the reader's folder `dir` as a player's, the
 * gains before the measure `was` (a calibrated left, the right as the
 * device tree has it) */
static void skip_checks(db *d)
{
	static const int board[STICKCAL_DIRS] = { 200, 200, 200, 200, 200, 200, 200, 200 };
	static const int left_kept[4] = { 700, 900, 800, 750 };
	static const int was[STICKCAL_DIRS] = { 257, 200, 225, 240, 180, 180, 180, 180 };
	const int zero[2] = { 0, 0 };
	stickcal_run r;
	uint32_t at = 0;
	int g[STICKCAL_DIRS], reach[4], i, n;
	sc_event e;

	/* The rest has no stick: a skip there does nothing */
	stickcal_begin(&r, board, 0);
	CHECK(stickcal_skip(&r, 0) == SC_EV_NONE && r.stage == SC_REST && !stickcal_skipped(&r, 0),
	      "a skip in the rest took effect");

	/* The left skipped, the right measured: the right kept alone, the left
	 * as it was (kept: the same reaches and gains) */
	for (i = 0; i < STICKCAL_DIRS; i++) db_del(d, stickcal_key(i));
	stickcal_keep(d, 0, left_kept);
	rocknix_sticks_at(dir);
	files_fresh();
	write_at(dir, was);
	CHECK(read_at(dir, g), "the gains before not read");
	measure_at(dir);
	stickcal_begin(&r, g, 0);
	rest(&r, 0);
	spin(&r, 0, 0.5f, 1000, 800, NULL);
	e = stickcal_skip(&r, 2000);
	CHECK(e == SC_EV_NEXT && r.stick == 1 && r.stage == SC_GO && stickcal_skipped(&r, 0) &&
	      !stickcal_skipped(&r, 1), "the left skipped did not give the right's turn (%d)", (int)e);
	e = spin(&r, 1, 1.0f, 2016, 12000, &at);
	CHECK(e == SC_EV_DONE && r.stage == SC_DONE, "the right stick's spin did not end after the left's skip (%d)", (int)e);
	n = stickcal_finish(&r, d, g);
	CHECK(n == 1, "left skipped, right measured: %d kept, not 1", n);
	for (i = 0; i < 4; i++) {
		CHECK(db_get_int(d, stickcal_key(i), 0) == left_kept[i], "the skipped left's %s changed: %d, not %d",
		      stickcal_key(i), db_get_int(d, stickcal_key(i), 0), left_kept[i]);
		stickcal_reaches(&r, 1, reach);
		CHECK(db_get_int(d, stickcal_key(4 + i), 0) == reach[i] && reach[i] > 500, "the right's %s: %d, not its reach %d",
		      stickcal_key(4 + i), db_get_int(d, stickcal_key(4 + i), 0), reach[i]);
	}
	CHECK(read_at(dir, g), "the gains after not read");
	for (i = 0; i < 4; i++) {
		char want[16];

		snprintf(want, sizeof want, "%d\n", stickcal_gain(left_kept[i]));
		CHECK(!strcmp(file(i), want), "the skipped left's %s: \"%s\", not %s", stickcal_name(i), file(i), want);
	}
	for (i = 4; i < STICKCAL_DIRS; i++) {
		char want[16];

		stickcal_reaches(&r, 1, reach);
		snprintf(want, sizeof want, "%d\n", stickcal_gain(reach[i - 4]));
		CHECK(!strcmp(file(i), want), "the right's %s: \"%s\", not %s", stickcal_name(i), file(i), want);
	}

	/* The left skipped with none kept: the left is Default, the gains it
	 * had, not the measure's 100 */
	for (i = 0; i < STICKCAL_DIRS; i++) db_del(d, stickcal_key(i));
	files_fresh();
	write_at(dir, was);
	read_at(dir, g);
	measure_at(dir);
	stickcal_begin(&r, g, 0);
	rest(&r, 0);
	spin(&r, 0, 0.5f, 1000, 800, NULL);
	stickcal_skip(&r, 2000);
	spin(&r, 1, 1.0f, 2016, 12000, &at);
	n = stickcal_finish(&r, d, g);
	CHECK(n == 1 && !db_has(d, "stick.x.neg") && !db_has(d, "stick.y.pos") && db_has(d, "stick.rx.neg"),
	      "left skipped with none kept: %d kept, left %d", n, (int)db_has(d, "stick.x.neg"));
	for (i = 0; i < 4; i++) {
		char want[16];

		snprintf(want, sizeof want, "%d\n", was[i]);
		CHECK(!strcmp(file(i), want), "Default left's %s: \"%s\", not %s (the gains it had)", stickcal_name(i),
		      file(i), want);
	}
	CHECK(stickcal_kept(d), "the right not kept");

	/* The left measured, the right skipped: the left alone */
	for (i = 0; i < STICKCAL_DIRS; i++) db_del(d, stickcal_key(i));
	files_fresh();
	write_at(dir, was);
	read_at(dir, g);
	measure_at(dir);
	stickcal_begin(&r, g, 0);
	rest(&r, 0);
	e = spin(&r, 0, 1.0f, 1000, 12000, &at);
	CHECK(e == SC_EV_NEXT, "the left stick's spin did not end (%d)", (int)e);
	e = stickcal_skip(&r, at + 100);
	CHECK(e == SC_EV_DONE && r.stage == SC_DONE && stickcal_skipped(&r, 1), "the right skipped did not end it (%d)", (int)e);
	n = stickcal_finish(&r, d, g);
	CHECK(n == 1 && db_has(d, "stick.x.neg") && !db_has(d, "stick.rx.neg") && !db_has(d, "stick.ry.pos"),
	      "left measured, right skipped: %d kept, the right %d", n, (int)db_has(d, "stick.rx.neg"));
	for (i = 4; i < STICKCAL_DIRS; i++) {
		char want[16];

		snprintf(want, sizeof want, "%d\n", was[i]);
		CHECK(!strcmp(file(i), want), "Default right's %s: \"%s\", not %s", stickcal_name(i), file(i), want);
	}

	/* Both skipped: nothing kept, every gain as it was; a calibration
	 * that was kept stays as it was too */
	for (i = 0; i < STICKCAL_DIRS; i++) db_del(d, stickcal_key(i));
	stickcal_keep(d, 1, left_kept);
	files_fresh();
	write_at(dir, was);
	read_at(dir, g);
	measure_at(dir);
	stickcal_begin(&r, g, 0);
	rest(&r, 0);
	spin(&r, 0, 0.5f, 1000, 800, NULL);
	CHECK(stickcal_skip(&r, 2000) == SC_EV_NEXT, "the left not skipped");
	CHECK(stickcal_skip(&r, 2100) == SC_EV_DONE, "the right not skipped");
	n = stickcal_finish(&r, d, g);
	CHECK(n == 0, "both skipped, %d kept", n);
	CHECK(!db_has(d, "stick.x.neg") && db_get_int(d, "stick.rx.neg", 0) == 700,
	      "both skipped changed the database");
	for (i = 0; i < 4; i++) {
		char want[16];

		snprintf(want, sizeof want, "%d\n", was[i]);
		CHECK(!strcmp(file(i), want), "both skipped, %s: \"%s\", not %s", stickcal_name(i), file(i), want);
	}
	for (i = 4; i < STICKCAL_DIRS; i++) {
		char want[16];

		snprintf(want, sizeof want, "%d\n", stickcal_gain(left_kept[i - 4]));
		CHECK(!strcmp(file(i), want), "both skipped, the kept right's %s: \"%s\", not %s", stickcal_name(i), file(i), want);
	}
	(void)zero;
	for (i = 0; i < STICKCAL_DIRS; i++) db_del(d, stickcal_key(i));
}

int main(void)
{
	char dbpath[96];
	db *d;
	int i, n;

	/* The gain */
	CHECK(stickcal_gain(652) == 282, "652 at 100: %d, not 282", stickcal_gain(652));
	CHECK(stickcal_gain(1800) == 102, "1800 at 100: %d, not 102", stickcal_gain(1800));
	CHECK(stickcal_gain(900) == 204, "900 at 100: %d, not 204", stickcal_gain(900));
	CHECK(stickcal_gain(0) == 0 && stickcal_gain(-5) == 0, "no reach given a gain");
	CHECK(stickcal_gain(150) == 0, "a reach of 150 needs 1224%%, past the driver's 1000: %d", stickcal_gain(150));
	CHECK(stickcal_gain(184) == 998, "184 at 100: %d, not 998", stickcal_gain(184));
	for (i = 0; i < STICKCAL_DIRS; i++)
		CHECK(!strncmp(stickcal_key(i), "stick.", 6) && !strncmp(stickcal_name(i), "abs_", 4),
		      "direction %d: %s, %s", i, stickcal_key(i), stickcal_name(i));
	CHECK(!strcmp(stickcal_name(0), "abs_x_neg") && !strcmp(stickcal_key(7), "stick.ry.pos"),
	      "the directions' order");

	snprintf(dir, sizeof dir, "/tmp/stickcal-check-XXXXXX");
	if (!mkdtemp(dir)) return 2;
	snprintf(dbpath, sizeof dbpath, "%s/zyperos.db", dir);
	if (!(d = db_open(dbpath, DB_DEVICE))) { fprintf(stderr, "FAIL no database\n"); return 1; }

	/* Nothing kept: nothing written */
	files_fresh();
	n = apply_at(d, dir);
	CHECK(n == 0, "nothing kept, %d written", n);
	for (i = 0; i < STICKCAL_DIRS; i++) CHECK(!*file(i), "nothing kept, %s says \"%s\"", stickcal_name(i), file(i));

	/* Two kept, one with no gain: the one written alone */
	db_set_int(d, "stick.x.neg", 652);
	db_set_int(d, "stick.rx.pos", 20);
	n = apply_at(d, dir);
	CHECK(n == 1, "one of two kept written: %d", n);
	CHECK(!strcmp(file(0), "282\n"), "abs_x_neg: \"%s\", not 282", file(0));
	CHECK(!*file(5), "a reach of 20 written: \"%s\"", file(5));
	for (i = 1; i < STICKCAL_DIRS; i++) if (i != 5) CHECK(!*file(i), "%s written: \"%s\"", stickcal_name(i), file(i));

	/* All eight: my R36S, at gain 100 (half its log's values at 200;
	 * the full sides clamped there, 900 standing in) */
	{
		static const int reach[STICKCAL_DIRS] = { 652, 900, 831, 707, 900, 615, 817, 788 };

		files_fresh();
		for (i = 0; i < STICKCAL_DIRS; i++) db_set_int(d, stickcal_key(i), reach[i]);
		n = apply_at(d, dir);
		CHECK(n == STICKCAL_DIRS, "eight kept, %d written", n);
		for (i = 0; i < STICKCAL_DIRS; i++) {
			char want[16];

			snprintf(want, sizeof want, "%d\n", stickcal_gain(reach[i]));
			CHECK(!strcmp(file(i), want), "%s: \"%s\", not %s", stickcal_name(i), file(i), want);
		}
	}

	/* A driver without the files (an older kernel): none written, said */
	{
		char none[96];

		snprintf(none, sizeof none, "%s/none", dir);
		CHECK(apply_at(d, none) == 0, "files that are not there written");
		CHECK(measure_at(none) == 0, "measure into files that are not there");
	}

	/* The measure: all eight at 100 */
	files_fresh();
	n = measure_at(dir);
	CHECK(n == STICKCAL_DIRS, "the measure wrote %d", n);
	for (i = 0; i < STICKCAL_DIRS; i++) CHECK(!strcmp(file(i), "100\n"), "measure: %s \"%s\"", stickcal_name(i), file(i));

	/* The gains in force read back, and a cancel writing them back */
	{
		static const int was[STICKCAL_DIRS] = { 282, 102, 204, 255, 102, 293, 220, 228 };
		int g[STICKCAL_DIRS];

		CHECK(write_at(dir, was) == STICKCAL_DIRS, "eight not written");
		CHECK(read_at(dir, g), "eight not read back");
		for (i = 0; i < STICKCAL_DIRS; i++) CHECK(g[i] == was[i], "%s read %d, not %d", stickcal_name(i), g[i], was[i]);
		files_fresh();
		CHECK(!read_at(dir, g), "empty files read as gains");
	}

	/* The device tree's gains, by reported direction: x inverted (as the
	 * R36S's left stick is), y not in the tree at all, rx plain, ry
	 * inverted */
	{
		char node[96];
		int g[STICKCAL_DIRS];
		static const int want[STICKCAL_DIRS] = { 200, 150, 180, 180, 190, 210, 220, 170 };

		CHECK(!rocknix_sticks_tree(dir, g), "a tree read with no of_node");
		snprintf(node, sizeof node, "%s/of_node", dir);
		mkdir(node, 0755);
		prop("abs_x-p-tuning", 200);
		prop("abs_x-n-tuning", 150);
		prop("invert-absx", ~0u);
		prop("abs_rx-p-tuning", 210);
		prop("abs_rx-n-tuning", 190);
		prop("abs_ry-p-tuning", 220);
		prop("abs_ry-n-tuning", 170);
		prop("invert-absry", ~0u);
		CHECK(rocknix_sticks_tree(dir, g), "the tree not read");
		for (i = 0; i < STICKCAL_DIRS; i++)
			CHECK(g[i] == want[i], "the tree's %s: %d, not %d", stickcal_name(i), g[i], want[i]);

		/* Reset: what is kept goes, the tree's gains written */
		for (i = 0; i < STICKCAL_DIRS; i++) db_set_int(d, stickcal_key(i), 700);
		CHECK(stickcal_kept(d), "eight kept and none seen");
		files_fresh();
		n = reset_at(d, dir);
		CHECK(n == STICKCAL_DIRS, "reset wrote %d", n);
		CHECK(!stickcal_kept(d), "kept after the reset");
		for (i = 0; i < STICKCAL_DIRS; i++) {
			char w[16];

			snprintf(w, sizeof w, "%d\n", want[i]);
			CHECK(!strcmp(file(i), w), "reset: %s \"%s\", not %d", stickcal_name(i), file(i), want[i]);
		}
		/* A stick's four kept by stickcal_keep, under their names */
		{
			const int four[4] = { 652, 995, 831, 707 };

			stickcal_keep(d, 1, four);
			CHECK(db_get_int(d, "stick.rx.neg", 0) == 652 && db_get_int(d, "stick.ry.pos", 0) == 707 &&
			      !db_has(d, "stick.x.neg"), "the right stick's four not kept as stick.rx/ry");
		}
	}

	/* The unit (rocknix_sticks.c's unit and mv_of_count) */
	{
		static const int reach[STICKCAL_DIRS] = { 652, 900, 831, 707, 900, 615, 817, 788 };
		static const int four[4] = { 1150, 1580, 1460, 1240 };
		static const int redone[4] = { 700, 860, 790, 750 };
		/* The driver's own numbers for these pushes read in millivolts
		 * (its integer arithmetic, dead zone 64), to 1 in 100 */
		static const int mv[STICKCAL_DIRS] = { 1196, 1632, 1511, 1293, 1632, 1131, 1486, 1435 };
		static const char *const mvkey[STICKCAL_DIRS] = {
			"stick.mv.x.neg", "stick.mv.x.pos", "stick.mv.y.neg", "stick.mv.y.pos",
			"stick.mv.rx.neg", "stick.mv.rx.pos", "stick.mv.ry.neg", "stick.mv.ry.pos",
		};
		char path[128];

		files_fresh();
		for (i = 0; i < STICKCAL_DIRS; i++) db_set_int(d, stickcal_key(i), reach[i]);
		n = apply_at(d, dir);
		CHECK(n == STICKCAL_DIRS && stickcal_kept(d), "no abs_unit: the first unit's reaches given to %d", n);
		for (i = 0; i < STICKCAL_DIRS; i++)
			CHECK(!db_has(d, mvkey[i]), "no abs_unit: %s kept", mvkey[i]);

		/* An older system's driver: the same device tree, no abs_unit. The
		 * count's gains, as that version gives them, and a calibration made
		 * there is the count's */
		prop("io-channels", 1);
		prop("button-adc-deadzone", 64);
		files_fresh();
		n = apply_at(d, dir);
		CHECK(n == STICKCAL_DIRS, "an older driver: the count's reaches given to %d", n);
		for (i = 0; i < STICKCAL_DIRS; i++)
			CHECK(!db_has(d, mvkey[i]) && atoi(file(i)) == stickcal_gain(reach[i]),
			      "an older driver: %s given %s, not %d", stickcal_name(i), file(i), stickcal_gain(reach[i]));
		stickcal_keep(d, 0, reach);
		CHECK(!db_has(d, mvkey[0]) && db_get_int(d, stickcal_key(0), 0) == reach[0],
		      "an older driver: a calibration kept in millivolts");

		/* A unit this version does not know is not millivolts */
		unit_said("uv\n");
		CHECK(!strcmp(plat_stick_gains()->unit() ? "one" : "none", "none"), "abs_unit uv taken for a known unit");

		unit_said("mv\n");
		files_fresh();
		n = apply_at(d, dir);
		CHECK(n == STICKCAL_DIRS && stickcal_kept(d), "abs_unit: the count's reaches given to %d", n);
		for (i = 0; i < STICKCAL_DIRS; i++) {
			int now = db_get_int(d, mvkey[i], 0);

			CHECK(abs(now - mv[i]) * 100 <= mv[i], "abs_unit: %s %d became %d, not %d",
			      stickcal_name(i), reach[i], now, mv[i]);
			CHECK(atoi(file(i)) == stickcal_gain(now), "abs_unit: %s given %s", stickcal_name(i), file(i));
			CHECK(db_get_int(d, stickcal_key(i), 0) == reach[i],
			      "abs_unit: %s changed, which an older version reads", stickcal_key(i));
		}

		/* A calibration made now is the one given, at every start after */
		stickcal_keep(d, 0, four);
		stickcal_keep(d, 1, four);
		for (int again = 0; again < 2; again++) {
			files_fresh();
			n = apply_at(d, dir);
			CHECK(n == STICKCAL_DIRS, "abs_unit: reaches kept in millivolts given to %d", n);
			for (i = 0; i < STICKCAL_DIRS; i++)
				CHECK(db_get_int(d, mvkey[i], 0) == four[i % 4] && atoi(file(i)) == stickcal_gain(four[i % 4]),
				      "abs_unit: %s kept as %d, given %s", mvkey[i], db_get_int(d, mvkey[i], 0), file(i));
		}

		/* Roll Back to the older system: its own reaches and gains again, the
		 * others kept for the way back */
		unit_said(NULL);
		files_fresh();
		n = apply_at(d, dir);
		CHECK(n == STICKCAL_DIRS && atoi(file(0)) == stickcal_gain(reach[0]) && atoi(file(1)) == stickcal_gain(reach[1]),
		      "Roll Back: %d given, %s to x neg", n, file(0));
		CHECK(db_get_int(d, mvkey[0], 0) == four[0], "Roll Back: %s changed", mvkey[0]);
		unit_said("mv\n");
		files_fresh();
		apply_at(d, dir);
		CHECK(atoi(file(0)) == stickcal_gain(four[0]), "back on the newer system: %s to x neg", file(0));

		/* The left stick calibrated on the older system meanwhile: it is the
		 * newer one there, so it counts here too; the right one was not, and
		 * keeps this system's. Once: a calibration made here after it stays. */
		unit_said(NULL);
		stickcal_keep(d, 0, redone);
		unit_said("mv\n");
		files_fresh();
		n = apply_at(d, dir);
		for (i = 0; i < 4; i++) {
			const int now = db_get_int(d, mvkey[i], 0);

			CHECK(now > 0 && now == plat_stick_gains()->from_first(redone[i]) && atoi(file(i)) == stickcal_gain(now),
			      "calibrated after a Roll Back: %s is %d, given %s", mvkey[i], now, file(i));
			CHECK(db_get_int(d, stickcal_key(i), 0) == redone[i], "calibrated after a Roll Back: %s changed",
			      stickcal_key(i));
			CHECK(db_get_int(d, mvkey[4 + i], 0) == four[i], "calibrated after a Roll Back: the other stick's %s is %d",
			      mvkey[4 + i], db_get_int(d, mvkey[4 + i], 0));
		}
		stickcal_keep(d, 0, four);
		apply_at(d, dir);
		CHECK(db_get_int(d, mvkey[0], 0) == four[0], "a newer calibration here went for the older system's");

		/* Reset on the older system is the newer word too */
		unit_said(NULL);
		reset_at(d, dir);
		unit_said("mv\n");
		files_fresh();
		n = apply_at(d, dir);
		CHECK(n == 0 && !stickcal_kept(d), "Reset after a Roll Back: %d given", n);

		/* The first calibration made here, then one on the older system */
		stickcal_keep(d, 0, four);
		apply_at(d, dir);
		unit_said(NULL);
		stickcal_keep(d, 0, redone);
		unit_said("mv\n");
		apply_at(d, dir);
		CHECK(db_get_int(d, mvkey[1], 0) == plat_stick_gains()->from_first(redone[1]),
		      "the older system's first calibration: %s is %d", mvkey[1], db_get_int(d, mvkey[1], 0));

		/* Reset takes both away, so the next start converts nothing */
		reset_at(d, dir);
		files_fresh();
		n = apply_at(d, dir);
		CHECK(n == 0 && !stickcal_kept(d) && !db_has(d, stickcal_key(0)), "Reset came back: %d given", n);

		/* Past full scale is full scale; no reach is left out alone */
		db_set_int(d, stickcal_key(0), 1100);
		db_set_int(d, stickcal_key(1), 0);
		apply_at(d, dir);
		CHECK(db_get_int(d, mvkey[0], 0) == STICKCAL_FULL && !db_has(d, mvkey[1]),
		      "abs_unit: 1100 became %d, and 0 %d", db_get_int(d, mvkey[0], 0), db_get_int(d, mvkey[1], -1));
		reset_at(d, dir);

		snprintf(path, sizeof path, "%s/of_node/button-adc-deadzone", dir);
		unlink(path);
		snprintf(path, sizeof path, "%s/of_node/io-channels", dir);
		unlink(path);
		unit_said(NULL);
	}

	/* A reader whose sticks take no gains now: no folder found */
	{
		int g[STICKCAL_DIRS];
		static const int some[STICKCAL_DIRS] = { 282, 102, 204, 255, 102, 293, 220, 228 };

		files_fresh();
		for (i = 0; i < STICKCAL_DIRS; i++) db_set_int(d, stickcal_key(i), 700);
		rocknix_sticks_at("");
		CHECK(!stickcal_here(), "no folder, and the sticks said calibrated here");
		CHECK(apply_at(d, "") == 0 && measure_at("") == 0 && write_at("", some) == 0 && !read_at("", g),
		      "no folder, and something given or read");
		for (i = 0; i < STICKCAL_DIRS; i++) CHECK(!g[i], "no folder, %s read %d", stickcal_name(i), g[i]);
		CHECK(reset_at(d, "") == 0 && !stickcal_kept(d), "no folder, Reset left what is kept");
		for (i = 0; i < STICKCAL_DIRS; i++) CHECK(!*file(i), "no folder, %s written: \"%s\"", stickcal_name(i), file(i));
		rocknix_sticks_at(dir);
		CHECK(stickcal_here(), "the folder there, and the sticks not said calibrated here");
		rocknix_sticks_at(NULL);
	}

	/* A reader that learns a direction as it goes says minus the gain its
	 * reach so far comes to: the measure's scale is that gain's size */
	{
		stickcal_run r;
		const int learning[STICKCAL_DIRS] = { -270, -270, -300, -300, 150, 150, -270, 0 };

		stickcal_begin(&r, learning, 0);
		CHECK(r.scale[0] == 270 && r.scale[2] == 300 && r.scale[4] == 150 && r.scale[7] == STICKCAL_SCALE_DEFAULT,
		      "the scale of a learning reader: %d %d %d %d", r.scale[0], r.scale[2], r.scale[4], r.scale[7]);
	}

	measure_checks();
	rocknix_sticks_at(dir);
	skip_checks(d);

	db_close(d);
	{
		char cmd[96];

		snprintf(cmd, sizeof cmd, "rm -rf %s", dir);
		if (system(cmd) != 0) fprintf(stderr, "stickcal-check: %s left\n", dir);
	}
	if (fails) {
		fprintf(stderr, "check-stickcal: %d failed\n", fails);
		return 1;
	}
	printf("check-stickcal: each stick direction's gain from its calibration, written only where kept, "
	       "100 for the measure\n");
	return 0;
}
