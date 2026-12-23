/* SPDX-License-Identifier: GPL-3.0-only */
/* MP4's Sleep Timer (src/mp4sleep.h): a timed one due once at its time and
 * off from then on, its minutes left rounded up, the clock wrapping under
 * it; End of Song due in the song's last moments and never before, waiting
 * through a song changed by hand; and nothing due with nothing playing. */
#include <stdio.h>

#include "../src/mp4sleep.h"

static int fails;

#define CHECK(cond, ...) do { \
	if (!(cond)) { fails++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
	               fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } \
} while (0)

int main(void)
{
	slp_timer s = { 0 };
	const unsigned t0 = 5000, wrap = 0xFFFFFFFFu - 60000u;

	CHECK(!slp_due(&s, t0, true, 10, 200) && !slp_left_min(&s, t0), "off: something was due");
	CHECK(slp_minutes(SLP_15) == 15 && slp_minutes(SLP_30) == 30 && slp_minutes(SLP_60) == 60 &&
	      !slp_minutes(SLP_OFF) && !slp_minutes(SLP_SONG), "the kinds' minutes");

	slp_set(&s, SLP_15, t0);
	CHECK(slp_left_min(&s, t0) == 15 && slp_left_min(&s, t0 + 1) == 15 && slp_left_min(&s, t0 + 60000) == 14 &&
	      slp_left_min(&s, t0 + 14 * 60000 + 1) == 1, "15 min: the minutes left, rounded up: %d", slp_left_min(&s, t0 + 60000));
	CHECK(!slp_due(&s, t0 + 15 * 60000 - 1, true, 10, 200), "15 min: due a moment early");
	CHECK(slp_due(&s, t0 + 15 * 60000, true, 10, 200), "15 min: not due at its time");
	CHECK(s.kind == SLP_OFF && !slp_due(&s, t0 + 15 * 60000 + 8, true, 10, 200), "due twice");

	/* Due with nothing playing: it goes off, and pauses nothing */
	slp_set(&s, SLP_30, t0);
	CHECK(!slp_due(&s, t0 + 30 * 60000, false, 10, 200) && s.kind == SLP_OFF, "30 min with the music paused: something to pause");
	/* The clock wraps between the set and the end */
	slp_set(&s, SLP_15, wrap);
	CHECK(slp_left_min(&s, wrap + 30000) == 15 && !slp_due(&s, wrap + 14 * 60000, true, 1, 2) &&
	      slp_due(&s, wrap + 15 * 60000, true, 1, 2), "the clock wrapping under a timer");

	/* End of Song: not before the song's last moments */
	slp_set(&s, SLP_SONG, t0);
	CHECK(!slp_left_min(&s, t0), "End of Song has minutes");
	CHECK(!slp_due(&s, t0 + 1000, true, 10, 200) && !slp_due(&s, t0 + 2000, true, 199.0, 200), "End of Song: due mid-song");
	/* ...a song changed by hand is the one waited for */
	CHECK(!slp_due(&s, t0 + 3000, true, 0.2, 180) && !slp_due(&s, t0 + 4000, true, 90, 180), "End of Song: due after a song changed by hand");
	/* ...paused near the end, it waits */
	CHECK(!slp_due(&s, t0 + 5000, false, 179.9, 180) && s.kind == SLP_SONG, "End of Song: due while paused");
	/* ...a length not known is no end */
	CHECK(!slp_due(&s, t0 + 5000, true, 500, 0) && s.kind == SLP_SONG, "End of Song: due with no length");
	CHECK(slp_due(&s, t0 + 6000, true, 180 - SLP_TAIL_S + 0.01, 180) && s.kind == SLP_OFF, "End of Song: not due in the song's last moments");
	slp_set(&s, SLP_KINDS, t0);
	CHECK(s.kind == SLP_OFF, "a kind that is none was kept");
	if (fails) { fprintf(stderr, "mp4sleep-check: %d failed\n", fails); return 1; }
	printf("mp4sleep-check: a timer due once at its time, its minutes left, the clock wrapping, End of Song due in the song's last "
	       "moments alone, nothing due with nothing playing\n");
	return 0;
}
