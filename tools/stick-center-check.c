/* SPDX-License-Identifier: GPL-3.0-only */
/* tools/stick-center-check.sh: the joypad driver's open and poll over the
 * readings of one stick (X and Y), 10 ms a poll, a scale of 2 as the R36S's
 * device tree has it. */
#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "center.h"

#define POLL_MS 10
#define SCALE 2
#define DEADZONE 64 /* the R36S's button-adc-deadzone */
#define dev_err(d, ...) ((void)(d))
#define dev_info(d, ...) ((void)(d), g_said++)

struct joypad { struct bt_adc *adcs; void *amux, *dev; int amux_count, poll_interval; };

static int g_said, g_raw[2], fails, cases;
static struct bt_adc g_a[2];
static struct joypad g_j = { g_a, NULL, NULL, 2, POLL_MS };

static int joypad_adc_read(void *amux, struct bt_adc *adc)
{
	(void)amux;
	return g_raw[adc - g_a] * adc->scale;
}
#include "driver.h"

/* The ADC's noise: two counts each way, the same in every run */
static int noise(void)
{
	static unsigned s = 7;

	s = s * 1103515245u + 12345u;
	return (int)(s >> 16) % 5 - 2;
}

static void put(int x, int y)
{
	g_raw[0] = x ? x + noise() : 0; /* the rail reads 0, with no noise */
	g_raw[1] = y ? y + noise() : 0;
}

static void start(int x, int y)
{
	g_a[0] = g_a[1] = (struct bt_adc){ .scale = SCALE };
	g_said = 0;
	put(x, y);
	open_loop(&g_j);
	check_pair(&g_j, &g_a[0], &g_a[1]); /* as joypad_open does after it */
}

static void stay(int x, int y, int ms)
{
	for (; ms > 0; ms -= POLL_MS) {
		put(x, y);
		check_pair(&g_j, &g_a[0], &g_a[1]);
	}
}

static bool at_rest(void)
{
	return hypot(g_a[0].value, g_a[1].value) <= DEADZONE;
}

static void is(const char *what, bool ok)
{
	cases++;
	if (ok) return;
	fails++;
	printf("  FAIL %s (center %d, %d; reads %d, %d)\n", what, g_a[0].cal, g_a[1].cal, g_a[0].value, g_a[1].value);
}

int main(void)
{
	static const struct { int x, y; const char *way; } held[] = {
		{ 940, 510, "one way" }, { 90, 510, "the other way" }, { 525, 930, "down" },
		{ 800, 790, "into a corner" }, { 0, 510, "to the end that reads 0" }, { 690, 505, "half way" },
	};
	unsigned i;

	start(525, 505);
	is("a stick at rest has its center at the start", at_rest() && !g_said);
	stay(940, 505, 3000);
	is("and pushed for long it reads pushed", g_a[0].value > 700);
	stay(525, 505, 1000);
	is("and it is at rest again after it, with the same center", at_rest() && !g_said);

	for (i = 0; i < sizeof held / sizeof held[0]; i++) {
		char what[96];

		start(held[i].x, held[i].y);
		stay(held[i].x, held[i].y, 4000);
		snprintf(what, sizeof what, "held %s at the start: no center while it is held", held[i].way);
		is(what, !g_said);
		stay(525, 505, JOYPAD_REST_MS + 2 * POLL_MS);
		snprintf(what, sizeof what, "held %s at the start: at rest half a second after it is let go", held[i].way);
		is(what, at_rest() && g_said == 1);
		stay(90, 505, 3000);
		stay(525, 505, 1000);
		snprintf(what, sizeof what, "held %s at the start: the center it found stays", held[i].way);
		is(what, at_rest() && g_said == 1);
	}

	/* Let go through the middle to the other end, and moved about near it */
	start(940, 505);
	for (i = 0; i < 200; i++) stay(420 + (int)(i % 10) * 20, 505, POLL_MS);
	is("moved about near the middle: no center from it", !g_said);
	stay(90, 505, 2000);
	is("and none at the other end", !g_said);
	stay(530, 500, 1000);
	is("then the place it rests at", at_rest() && g_said == 1);

	/* A worn stick that rests far off keeps what it had: its own reading */
	start(350, 505);
	stay(350, 505, 5000);
	is("a stick that rests far from the middle is at rest as before", at_rest() && !g_said);

	printf("stick-center-check: %d cases, %d failed\n", cases, fails);
	return fails != 0;
}
