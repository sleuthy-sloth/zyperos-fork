/* SPDX-License-Identifier: GPL-3.0-only */
/* Each stick direction's calibration: src/stickcal.h */
#include "stickcal.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *const names[STICKCAL_DIRS] = {
	"abs_x_neg", "abs_x_pos", "abs_y_neg", "abs_y_pos",
	"abs_rx_neg", "abs_rx_pos", "abs_ry_neg", "abs_ry_pos",
};
static const char *const keys[STICKCAL_DIRS] = {
	"stick.x.neg", "stick.x.pos", "stick.y.neg", "stick.y.pos",
	"stick.rx.neg", "stick.rx.pos", "stick.ry.neg", "stick.ry.pos",
};

/* What the kept reaches count in, beside them (stickcal_gains' unit):
 * absent for what the first calibrations counted in */
static const char unit_key[] = "stick.unit";

const char *stickcal_name(int i) { return i >= 0 && i < STICKCAL_DIRS ? names[i] : ""; }
const char *stickcal_key(int i)  { return i >= 0 && i < STICKCAL_DIRS ? keys[i] : ""; }

int stickcal_gain(int reach)
{
	long g;

	if (reach <= 0) return 0;
	/* reach * KEEP% * gain / 100 = FULL, rounded */
	g = (100L * STICKCAL_FULL * 100 + (long)reach * STICKCAL_KEEP / 2) / ((long)reach * STICKCAL_KEEP);
	return g >= 1 && g <= STICKCAL_GAIN_MAX ? (int)g : 0;
}

/* The handheld's reader, while its sticks take gains */
static const stickcal_gains *reader(void)
{
	const stickcal_gains *r = plat_stick_gains();

	return r && r->here() ? r : NULL;
}

bool stickcal_here(void)
{
	return reader() != NULL;
}

/* What reader r's reads count in now: "" for the first unit */
static const char *unit_of(const stickcal_gains *r)
{
	const char *u = r && r->unit ? r->unit() : NULL;

	return u ? u : "";
}

/* The kept reaches brought to the unit r's reads count in now: the first
 * unit's converted, once, and any that cannot be deleted, as their gains
 * would be wrong. All in one commit, so a power cut leaves them as they
 * were or done, never converted twice. */
static void same_unit(db *d, const stickcal_gains *r)
{
	const char *now = unit_of(r);
	char kept[32];
	int to[STICKCAL_DIRS] = { 0 }, i;
	bool can = true, one;

	db_get_str(d, unit_key, kept, sizeof kept, "");
	if (strcmp(kept, now) == 0) return;
	for (i = 0; i < STICKCAL_DIRS; i++) {
		if (!db_has(d, keys[i])) continue;
		to[i] = !*kept && r->from_first ? r->from_first(db_get_int(d, keys[i], 0)) : 0;
		if (to[i] <= 0) can = false;
	}
	fprintf(stderr, "stickcal: the kept reaches count in %s, the sticks' reads now in %s: %s\n",
	        *kept ? kept : "the first unit", *now ? now : "the first unit",
	        can ? "converted" : "deleted, the reader's own gains stay until the sticks are calibrated again");
	one = db_begin(d);
	for (i = 0; i < STICKCAL_DIRS; i++) {
		if (!db_has(d, keys[i])) continue;
		if (can) db_set_int(d, keys[i], to[i]);
		else db_del(d, keys[i]);
	}
	if (can && *now) db_set_str(d, unit_key, now);
	else db_del(d, unit_key);
	if (one) db_commit(d);
}

int stickcal_apply(db *d)
{
	const stickcal_gains *r = reader();
	char said[400] = "";
	int g[STICKCAL_DIRS], i, n = 0;

	if (!d || !r) return 0;
	if (stickcal_kept(d)) same_unit(d, r);
	for (i = 0; i < STICKCAL_DIRS; i++) {
		int reach;

		g[i] = 0;
		if (!db_has(d, keys[i])) continue;
		reach = db_get_int(d, keys[i], 0);
		if (!(g[i] = stickcal_gain(reach))) {
			fprintf(stderr, "stickcal: %s kept as %d, which no gain the reader takes meets; left as it is\n",
			        keys[i], reach);
			continue;
		}
		{
			size_t k = strlen(said);

			snprintf(said + k, sizeof said - k, "%s%s %d -> %d%%", n ? ", " : "", names[i] + 4, reach, g[i]);
			n++;
		}
	}
	/* Given even with none kept: a reader left measuring (a launcher that
	 * stopped in the middle of one) ends its measure on any gains, and the
	 * ones not kept are left as they are */
	n = r->write(g);
	if (n) fprintf(stderr, "stickcal: the sticks' gains from their calibration: %s\n", said);
	return n;
}

int stickcal_measure(void)
{
	const stickcal_gains *r = reader();

	return r ? r->measure() : 0;
}

bool stickcal_read(int g[STICKCAL_DIRS])
{
	const stickcal_gains *r = reader();
	int i;

	for (i = 0; i < STICKCAL_DIRS; i++) g[i] = 0;
	return r && r->read(g);
}

int stickcal_write(const int g[STICKCAL_DIRS])
{
	const stickcal_gains *r = reader();

	return r ? r->write(g) : 0;
}

bool stickcal_kept(db *d)
{
	int i;

	for (i = 0; d && i < STICKCAL_DIRS; i++)
		if (db_has(d, keys[i])) return true;
	return false;
}

void stickcal_keep(db *d, int stick, const int reach[4])
{
	const char *u = unit_of(reader());
	int i;

	if (!d || stick < 0 || stick > 1) return;
	for (i = 0; i < 4; i++) db_set_int(d, keys[stick * 4 + i], reach[i]);
	if (*u) db_set_str(d, unit_key, u);
	else db_del(d, unit_key);
}

int stickcal_reset(db *d)
{
	const stickcal_gains *r = reader();
	int i;

	for (i = 0; d && i < STICKCAL_DIRS; i++) db_del(d, keys[i]);
	if (d) db_del(d, unit_key);
	return r ? r->own() : 0;
}

/* ---- the measure ------------------------------------------------------------ */

#define PI_F 3.14159265f

void stickcal_begin(stickcal_run *r, const int scale[STICKCAL_DIRS], uint32_t now)
{
	int i;

	memset(r, 0, sizeof *r);
	for (i = 0; i < STICKCAL_DIRS; i++)
		r->scale[i] = scale && scale[i] ? abs(scale[i]) : STICKCAL_SCALE_DEFAULT;
	r->stage = SC_REST;
	r->rest_t0 = now;
	r->go_t0 = now;
}

/* Axis k (0 x, 1 y) of stick `stick` at `v`, at the measure, on today's scale */
static float today_units(const stickcal_run *r, int stick, int k, int v)
{
	const int dir = stick * 4 + k * 2 + (v < 0 ? 0 : 1);

	return (float)v * (float)r->scale[dir] / 100.0f;
}

void stickcal_today(const stickcal_run *r, int stick, const int raw[2], float *x, float *y)
{
	*x = today_units(r, stick, 0, raw[0]) / STICKCAL_FULL;
	*y = today_units(r, stick, 1, raw[1]) / STICKCAL_FULL;
}

/* The rest: true once the reads have held still long enough */
static bool rest_step(stickcal_run *r, const int left[2], const int right[2], uint32_t now)
{
	int v[4], i;
	bool ok = true;

	for (i = 0; i < 2; i++) {
		v[i] = (int)today_units(r, 0, i, left[i]);
		v[2 + i] = (int)today_units(r, 1, i, right[i]);
	}
	if (r->rest_on) {
		for (i = 0; i < 4; i++) {
			const int lo = v[i] < r->rest_lo[i] ? v[i] : r->rest_lo[i];
			const int hi = v[i] > r->rest_hi[i] ? v[i] : r->rest_hi[i];
			const long mean = (r->rest_sum[i] + v[i]) / (r->rest_n + 1);

			if (hi - lo > STICKCAL_REST_SPREAD || labs(mean) > STICKCAL_REST_FAR) ok = false;
		}
	}
	if (!r->rest_on || !ok) {
		/* Again from this read */
		r->rest_on = true;
		r->rest_t0 = now;
		r->rest_n = 1;
		for (i = 0; i < 4; i++) {
			r->rest_lo[i] = r->rest_hi[i] = v[i];
			r->rest_sum[i] = v[i];
		}
		return false;
	}
	for (i = 0; i < 4; i++) {
		if (v[i] < r->rest_lo[i]) r->rest_lo[i] = v[i];
		if (v[i] > r->rest_hi[i]) r->rest_hi[i] = v[i];
		r->rest_sum[i] += v[i];
	}
	r->rest_n++;
	return now - r->rest_t0 >= STICKCAL_REST_MS;
}

/* The outline's bin b reached as far as rr, if that is further */
static void outline_mark(stickcal_rec *rec, int b, float rr)
{
	if (rr > rec->bins[b]) rec->bins[b] = rr < STICKCAL_OUTLINE_CAP ? rr : STICKCAL_OUTLINE_CAP;
}

/* One read of the measured stick into its record; true when a way began to
 * count */
static bool rec_step(stickcal_run *r, const int raw[2])
{
	stickcal_rec *rec = &r->rec[r->stick];
	float x, y, rr, a;
	int k, w;
	bool became = false;

	for (k = 0; k < 2; k++) {
		if (raw[k] < rec->lo[k]) rec->lo[k] = raw[k];
		if (raw[k] > rec->hi[k]) rec->hi[k] = raw[k];
	}
	stickcal_today(r, r->stick, raw, &x, &y);
	rr = sqrtf(x * x + y * y);
	a = atan2f(y, x);
	k = ((int)floorf(a / (PI_F / 4) + 0.5f) % STICKCAL_WAYS + STICKCAL_WAYS) % STICKCAL_WAYS;
	if (rr > STICKCAL_OUTLINE_MIN) {
		const float t = fmodf(a + 2 * PI_F, 2 * PI_F) / (2 * PI_F);
		const int b = (int)(t * STICKCAL_BINS) % STICKCAL_BINS;

		outline_mark(rec, b, rr);
		/* A spin passes several bins between two reads (a turn in half a
		 * second is some 30 reads for 64 bins): those between the last
		 * read and this one, the shorter way round, take the reach
		 * between theirs, so the outline is one line where the stick went,
		 * not dashes. A jump of more than a quarter turn (a let go, a flick
		 * through the middle) fills none */
		if (rec->last_on && rec->last_bin != b) {
			int d = (b - rec->last_bin + STICKCAL_BINS) % STICKCAL_BINS, s = 1, i;

			if (d > STICKCAL_BINS / 2) {
				d = STICKCAL_BINS - d;
				s = -1;
			}
			if (d <= STICKCAL_BINS / 4)
				for (i = 1; i < d; i++)
					outline_mark(rec, (rec->last_bin + s * i + STICKCAL_BINS) % STICKCAL_BINS,
					             rec->last_rr + (rr - rec->last_rr) * (float)i / (float)d);
		}
		rec->last_bin = b;
		rec->last_rr = rr;
		rec->last_on = true;
	} else {
		rec->last_on = false;
	}
	for (w = 0; w < STICKCAL_WAYS; w++) {
		stickcal_way *q = &rec->way[w];

		if (w == k && rr >= STICKCAL_WAY_IN) {
			if (!q->inside) {
				q->inside = true;
				q->visits++;
				q->before = q->max;
			}
			if (rr > q->max) q->max = rr;
		} else if (q->inside) {
			const float grew = q->max - q->before;

			q->inside = false;
			if (q->visits >= 2 && grew < STICKCAL_WAY_GREW && q->max >= STICKCAL_WAY_MIN) {
				if (!q->steady) became = true;
				q->steady = true;
			} else if (grew >= STICKCAL_WAY_GREW) {
				q->steady = false;
			}
		}
	}
	return became;
}

static bool all_steady(const stickcal_run *r)
{
	int w;

	for (w = 0; w < STICKCAL_WAYS; w++)
		if (!r->rec[r->stick].way[w].steady) return false;
	return true;
}

sc_event stickcal_step(stickcal_run *r, const int left[2], const int right[2], uint32_t now)
{
	const int *raw = r->stick ? right : left;
	stickcal_rec *rec = &r->rec[r->stick];
	bool became;
	int w;

	switch (r->stage) {
	case SC_REST:
		if (!rest_step(r, left, right, now)) return SC_EV_NONE;
		r->stage = SC_GO;
		r->go_t0 = now;
		return SC_EV_RESTED;
	case SC_DONE:
		return SC_EV_NONE;
	default:
		break;
	}
	became = rec_step(r, raw);
	if (r->stage == SC_GO) {
		if (!all_steady(r)) return became ? SC_EV_WAY : SC_EV_NONE;
		r->stage = SC_HOLD;
		r->hold_t0 = now;
		for (w = 0; w < STICKCAL_WAYS; w++) r->hold_base[w] = rec->way[w].max;
		return became ? SC_EV_WAY : SC_EV_NONE;
	}
	/* The hold: a way that stops counting stops it, a reach further starts
	 * it again, and full it is done */
	if (!all_steady(r)) {
		r->stage = SC_GO;
		return SC_EV_NONE;
	}
	for (w = 0; w < STICKCAL_WAYS; w++)
		if (rec->way[w].max - r->hold_base[w] >= STICKCAL_WAY_GREW) break;
	if (w < STICKCAL_WAYS) {
		for (w = 0; w < STICKCAL_WAYS; w++) r->hold_base[w] = rec->way[w].max;
		r->hold_t0 = now;
		return SC_EV_NONE;
	}
	if (now - r->hold_t0 < STICKCAL_HOLD_MS) return SC_EV_NONE;
	if (r->stick == 0) {
		r->stick = 1;
		r->stage = SC_GO;
		r->go_t0 = now;
		return SC_EV_NEXT;
	}
	r->stage = SC_DONE;
	return SC_EV_DONE;
}

sc_event stickcal_skip(stickcal_run *r, uint32_t now)
{
	if (r->stage != SC_GO && r->stage != SC_HOLD) return SC_EV_NONE;
	r->skipped[r->stick] = true;
	if (r->stick == 0) {
		r->stick = 1;
		r->stage = SC_GO;
		r->go_t0 = now;
		return SC_EV_NEXT;
	}
	r->stage = SC_DONE;
	return SC_EV_DONE;
}

bool stickcal_skipped(const stickcal_run *r, int stick)
{
	return stick >= 0 && stick < 2 && r->skipped[stick];
}

int stickcal_finish(stickcal_run *r, db *d, const int before[STICKCAL_DIRS])
{
	int reach[4], i, n = 0;

	if (before) stickcal_write(before);
	for (i = 0; i < 2; i++) {
		if (r->skipped[i]) continue;
		stickcal_reaches(r, i, reach);
		stickcal_keep(d, i, reach);
		n++;
	}
	stickcal_apply(d);
	return n;
}

float stickcal_rest_fill(const stickcal_run *r, uint32_t now)
{
	float k;

	if (r->stage != SC_REST || !r->rest_on) return 0.0f;
	k = (float)(now - r->rest_t0) / STICKCAL_REST_MS;
	return k < 1.0f ? k : 1.0f;
}

float stickcal_hold_fill(const stickcal_run *r, uint32_t now)
{
	float k;

	if (r->stage != SC_HOLD) return r->stage == SC_DONE ? 1.0f : 0.0f;
	k = (float)(now - r->hold_t0) / STICKCAL_HOLD_MS;
	return k < 1.0f ? k : 1.0f;
}

bool stickcal_way_steady(const stickcal_run *r, int stick, int w)
{
	return stick >= 0 && stick < 2 && w >= 0 && w < STICKCAL_WAYS && r->rec[stick].way[w].steady;
}

void stickcal_reaches(const stickcal_run *r, int stick, int reach[4])
{
	const stickcal_rec *rec = &r->rec[stick < 0 || stick > 1 ? 0 : stick];

	reach[0] = -rec->lo[0];
	reach[1] = rec->hi[0];
	reach[2] = -rec->lo[1];
	reach[3] = rec->hi[1];
}
