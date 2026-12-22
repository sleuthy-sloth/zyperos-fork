/* SPDX-License-Identifier: GPL-3.0-only */
/* Zyper on the clock screensaver, and what he gets up to now and then. See
 * src/clockscene_in.h.
 *
 * Most of the time he stands and looks out, or sleeps. Once a turn one of the
 * scenes below plays: each is a function of how far into it the clock is and
 * nothing else, so any moment of any of them can be drawn, and checked, alone. */
#include "clockscene_in.h"

#include "zyper.h"

/* ---- where he is ------------------------------------------------------------ */

typedef struct {
	float dx, up;      /* cells right of his place, and off the ground */
	bool left;         /* facing left */
	bool away;         /* not on the screen */
	bool asleep;       /* his z's are up */
	zy_body_pose p;
} him;

static int home_x(const scene *s) { return s->w * 27 / 100; }

/* The row his paws are on at `x` */
static int ground(const scene *s, int x)
{
	return (int)grass_top(x < 0 ? 0 : x >= s->w ? s->w - 1 : x, s->w, s->h) + 3;
}

/* How far from `a` to `b` t is, 0 to 1, and the same eased at both ends */
static float span(float t, float a, float b)
{
	return t <= a ? 0 : t >= b ? 1 : (t - a) / (b - a);
}

static float ease(float t, float a, float b)
{
	const float k = span(t, a, b);

	return k * k * (3 - 2 * k);
}

/* A jump's height between a and b, `high` at its top */
static float hop(float t, float a, float b, float high)
{
	const float k = span(t, a, b);

	return k <= 0 || k >= 1 ? 0 : 4 * k * (1 - k) * high;
}

static void run(him *z, float cells)
{
	z->p.gait = ZY_BODY_RUN;
	z->p.phase = fabsf(cells) / 11;
	z->p.ear = .5f;
	z->p.pant = .8f;
}

static void draw_him(scene *s, const him *z)
{
	uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS];
	const int cx = home_x(s) + (int)lroundf(z->dx), gy = ground(s, cx), x0 = cx - ZY_BODY_COLS / 2, y0 = gy - (ZY_BODY_ROWS - 1) - (int)lroundf(z->up);
	/* He is what one looks at: tinted by the hour, and never as far as the land */
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, z->asleep ? .22f : .4f);
	const float shade = .22f * (1 - z->up / 40);

	if (z->away) return;
	/* What he stands on is darker under him */
	for (int x = -13; shade > 0 && x <= 13; x++)
		for (int y = 0; y < 2; y++)
			if (abs(x) + y * 4 <= 13) over(s, cx + x, gy - 1 + y, (rgb){ 0, 0, 0 }, shade);
	zy_body(&z->p, s->ms, cells);
	zy_outline(&cells[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	for (int y = 0; y < ZY_BODY_ROWS; y++)
		for (int x = 0; x < ZY_BODY_COLS; x++) {
			const uint8_t c = cells[y][z->left ? ZY_BODY_COLS - 1 - x : x];

			if (c) put(s, x0 + x, y0 + y, lit(c == ZY_CAPE ? (rgb){ 190, 242, 60 } : c == ZY_CAPE_IN ? (rgb){ 127, 168, 39 } : of(zy_rgb[c]), light));
		}
	if (!z->asleep) return;
	for (int i = 0; i < ZY_ZEES; i++) {
		uint8_t c[ZY_ZEE_MAX][ZY_ZEE_MAX];
		int zw, zh, dx, dy, col, row;
		const float a = zy_zee_at(i, s->ms, &dx, &dy);

		if (a <= 0) continue;
		zy_zee(i, c, &zw, &zh);
		zy_body_zee_cell(&col, &row);
		for (int y = 0; y < zh; y++)
			for (int x = 0; x < zw; x++)
				if (c[y][x]) over(s, x0 + col + dx + x, y0 + row - dy - zh + y, of(zy_rgb[c[y][x]]), a);
	}
}

/* A sprite's cells, turned to face left when it goes that way; `edge` a dark
 * cell round it, as round him, `tint` its own color on top of the hour's */
static void thing(scene *s, const char *const *rows, int w, int h, int x0, int y0, bool left, bool edge, rgb tint, float a)
{
	const rgb light = lit(mix(s->light, (rgb){ 255, 255, 255 }, .25f), tint);

	for (int y = -1; y <= h; y++)
		for (int x = -1; x <= w; x++) {
#define THERE(X, Y) ((X) >= 0 && (Y) >= 0 && (X) < w && (Y) < h && rows[Y][left ? w - 1 - (X) : (X)] != '.')
			rgb c;

			if (THERE(x, y)) {
				if (letter(rows[y][left ? w - 1 - x : x], &c)) over(s, x0 + x, y0 + y, lit(c, light), a);
			} else if (edge && (THERE(x - 1, y) || THERE(x + 1, y) || THERE(x, y - 1) || THERE(x, y + 1))) {
				over(s, x0 + x, y0 + y, lit((rgb){ 43, 45, 44 }, light), a);
			}
#undef THERE
		}
}

#define PLAIN (rgb){ 255, 255, 255 }

/* ---- by day ------------------------------------------------------------------- */

/* As he is when nothing goes on */
static him awake(const scene *s)
{
	const uint32_t beat = s->ms % 21000u;
	him z = { .p = { .squash = 1 } };

	/* He stands and looks out; now and then up at what flies, or he wags
	 * and pants */
	z.p.shut = s->ms % 4300u < 130;
	z.p.wag = beat < 6000 ? 1 : 0;
	z.p.pant = beat < 6000 || (s->hour > 11.5f && s->hour < 18) ? 1 : 0;
	z.p.pitch = beat > 11000 && beat < 15500 ? .8f : 0;
	z.p.ear = beat > 11000 && beat < 11400 ? 1 : 0;
	return z;
}

static him sleeping(const scene *s)
{
	him z = { .asleep = true, .p = { .squash = 1, .duck = 1, .sleep = 1, .curled = true, .shut = true } };

	z.p.breath = .5f - .5f * cosf((float)s->ms / 2400 * TAU);
	return z;
}

/* His cape on, up, once round the world, behind the time, whose digits he
 * bumps, and down where he stood */
#define FLY_MS 14000u
static him fly(scene *s, float t)
{
	him z = awake(s);
	const float w = (float)s->w, hx = (float)home_x(s);

	z.p.shut = false;
	z.p.cape = span(t, 0, 300) * (1 - span(t, 13300, 13800));
	z.p.wag = 1;
	if (t < 1300) {
		z.p.pitch = .4f;
		z.p.squash = t > 900 ? .9f : 1;
		return z;
	}
	z.p.wag = 0;
	z.p.fly = z.p.cape_fly = 1;
	z.p.ear = 1;
	z.p.pant = .8f;
	z.p.pitch = .3f;
	if (t < 3300) {                  /* off, up and to the right */
		const float k = span(t, 1300, 3300);

		z.dx = k * k * (w - hx + 40);
		z.up = 6 * span(t, 1300, 1500) + k * k * 46;
		z.p.rock = -.35f;
	} else if (t < 4200) {
		z.away = true;
	} else if (t < 8600) {           /* back from the right, behind the time */
		const float k = span(t, 4200, 8600), at = w + 30 - k * (w + 60);
		const float mid = (float)s->h * 11 / 100 + 17, up = (float)ground(s, (int)hx) - mid - 20;

		z.left = true;
		z.dx = at - hx;
		z.up = up + 4 * sinf(k * TAU * 1.5f);
		/* The digits are in the middle: each hops as his nose comes to it */
		for (int i = 0; i < 5; i++) {
			static const signed char MID[5] = { -44, -18, 0, 18, 44 };
			const float gone = w / 2 + MID[i] + 6 - (at - 16);

			s->lift[i] = (int)lroundf(hop(gone, 0, 34, 5));
		}
	} else if (t < 9600) {
		z.away = true;
	} else if (t < 12200) {          /* round from the left, and down */
		const float k = 1 - span(t, 9600, 12200), q = k * k;

		z.dx = -q * (hx + 30);
		z.up = powf(k, 1.4f) * 34;
		z.p.fly = span(k, 0, .25f);
		z.p.cape_fly = span(k, 0, .3f);
		z.p.rock = .18f * span(k, 0, .3f);
	} else {
		z.p.fly = z.p.cape_fly = 0;
		z.p.ear = 0;
		z.p.wag = 1;
		z.p.squash = t < 12350 ? .9f : 1;
	}
	return z;
}

/* Round and round for no reason at all */
#define ZOOM_MS 9000u
static him zoomies(scene *s, float t)
{
	him z = awake(s);
	const float w = (float)s->w, hx = (float)home_x(s), out = w - hx + 30, in = -hx - 30;

	z.p.shut = false;
	if (t < 900) {                   /* the bow that says so */
		z.p.bow = ease(t, 0, 300) * (1 - ease(t, 700, 900));
		z.p.wag = 1;
	} else if (t < 2500) {
		z.dx = span(t, 900, 2500) * out;
		run(&z, z.dx);
	} else if (t < 4700) {           /* back the other way */
		z.dx = out - span(t, 2700, 4700) * (out - in);
		z.left = true;
		run(&z, z.dx);
		z.up = hop(t, 3500, 4000, 9);
		z.p.air = z.up > 0;
	} else if (t < 7000) {           /* and in once more, to a stop */
		const float k = span(t, 4900, 7000);

		z.dx = in * (1 - k) * (1 - k);
		run(&z, z.dx);
		if (k > .93f) z.p.gait = ZY_BODY_STAND;
	} else {
		z.p.pant = .75f + .25f * sinf(t / 1000 * 3 * TAU);
		z.p.wag = 1;
	}
	return z;
}

static void ball(scene *s, float x, float up)
{
	const int cx = (int)lroundf(x), cy = ground(s, cx) - 2 - (int)lroundf(up), turn = (int)lroundf(x / 3) & 3;
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, .35f), red = lit((rgb){ 226, 66, 58 }, light), white = lit((rgb){ 250, 246, 236 }, light), edge = lit((rgb){ 43, 45, 44 }, light);

	for (int y = -3; y <= 3; y++)
		for (int k = -3; k <= 3; k++) {
			const int d = k * k + y * y;

			if (d <= 5) put(s, cx + k, cy + y, (turn & 1 ? k : y) * (turn & 2 ? -1 : 1) > 0 ? red : white);
			else if (d <= 10) put(s, cx + k, cy + y, edge);
		}
}

/* Somebody throws a ball, and he brings it back */
#define BALL_MS 11000u
static him fetch(scene *s, float t)
{
	him z = awake(s);
	const float hx = (float)home_x(s), far = (float)s->w * .36f;
	float bx, up = 0;   /* the ball */

	z.p.shut = false;
	if (t < 1900) {                  /* over his head, in bounces */
		const float k = span(t, 0, 1900), x = -10 + (hx + far + 10) * (1 - (1 - k) * (1 - k));
		const float b = fmodf(k * 3.2f, 1);

		z.p.pitch = k < .5f ? .8f : 0;
		z.p.ear = k > .3f ? .6f : 0;
		if (t > 1000) {
			z.dx = ease(t, 1000, 2700) * (far - 15);
			run(&z, z.dx);
		}
		bx = x;
		up = 4 * b * (1 - b) * (30 - 22 * k);
	} else if (t < 2700) {
		z.dx = ease(t, 1000, 2700) * (far - 15);
		run(&z, z.dx);
		bx = hx + far;
	} else if (t < 3300) {           /* got it */
		z.dx = far - 15;
		z.p.bow = hop(t, 2700, 3300, 1);
		z.p.wag = 1;
		bx = hx + far;
		up = 9 * span(t, 3000, 3300);
	} else if (t < 5600) {           /* home with it, at a proud walk */
		z.dx = (far - 15) * (1 - span(t, 3300, 5600));
		z.left = true;
		z.p.gait = ZY_BODY_WALK;
		z.p.phase = z.dx / ZY_WALK_CELLS * 2;
		z.p.pitch = .3f;
		z.p.wag = 1;
		bx = hx + z.dx - 17;
		up = 15;
	} else {                         /* here: again? */
		const float d = span(t, 5600, 6000);

		z.left = t < 8200;
		z.p.wag = 1;
		z.p.pant = t > 6000 ? .75f + .25f * sinf(t / 1000 * 3 * TAU) : 0;
		z.p.bow = t > 6500 && t < 7700 ? hop(t, 6500, 7700, 1) : 0;
		/* It rolls off by itself in the end */
		bx = hx - 17 - 90 * ease(t, 8000, 10800);
		up = 15 * (1 - d * d) + hop(t, 6000, 6300, 3);
	}
	draw_him(s, &z);
	z.away = true;
	ball(s, bx, up);
	return z;
}

/* A butterfly that will not be caught */
#define BUTTERFLY_MS 13000u
static him butterfly(scene *s, float t)
{
	him z = awake(s);
	const float in = span(t, 0, 2500), out = span(t, 10500, 13000), hx = (float)home_x(s);
	const float x = hx + 21 + 6 * sinf(t / 700) + (1 - in) * 90 + out * out * 100, up = 31 + 6 * sinf(t / 430) + (1 - in) * 12 + out * 34;
	const int cx = (int)lroundf(x), cy = ground(s, (int)hx) - (int)lroundf(up);
	const bool open = (uint32_t)t / 110u & 1;
	const rgb wing = lit((rgb){ 255, 158, 40 }, s->light), rim = lit((rgb){ 90, 48, 30 }, s->light);

	z.p.shut = false;
	z.p.ear = in * (1 - out) * .5f;
	z.p.pitch = in * (.2f + .5f * (sinf(t / 430) + 1) / 2);
	z.p.wag = 1;
	z.p.pant = 0;
	/* Twice he goes for it */
	z.up = hop(t, 4600, 5150, 12) + hop(t, 7600, 8150, 14);
	z.p.air = z.up > 0;
	z.p.squash = (t > 4450 && t < 4600) || (t > 7450 && t < 7600) || (t > 5150 && t < 5300) || (t > 8150 && t < 8300) ? .92f : 1;
	draw_him(s, &z);
	z.away = true;   /* it is before him */
	for (int k = -2; k <= 2; k++) {
		if (!k) {
			put(s, cx, cy, rim);
			put(s, cx, cy + 1, rim);
			continue;
		}
		if (!open && abs(k) == 2) continue;
		put(s, cx + k, cy - 1, abs(k) == 2 ? rim : wing);
		put(s, cx + k, cy, wing);
		put(s, cx + k, cy + 1, abs(k) == 1 ? wing : rim);
	}
	return z;
}

/* A neighbor goes by: a capybara with a bird on its back in Maringa, a sheep
 * in the valley */
#define VISIT_MS 19000u
static him visit(scene *s, float t)
{
	him z = awake(s);
	const bool capy = s->now->south;
	const float stop = ease(t, 8300, 8600) * (1 - ease(t, 10900, 11200));
	/* In from the right, a stop before him to say hello, and back */
	const float hx = (float)home_x(s), near = hx + 32, edge = (float)s->w + 14;
	const bool left = t < 11000;
	const float x = t < 8500 ? edge + (near - edge) * span(t, 0, 8500) : t < 11000 ? near : near + (edge - near) * span(t, 11000, 19000);
	const bool step = stop < .5f && ((uint32_t)t / 260u & 1);
	const int w = capy ? PIXEL_THINGS_CLOCK_CAPYBARA_A_W : PIXEL_THINGS_CLOCK_SHEEP_A_W, h = capy ? PIXEL_THINGS_CLOCK_CAPYBARA_A_H : PIXEL_THINGS_CLOCK_SHEEP_A_H;
	const char *const *rows = capy ? (step ? PIXEL_THINGS_CLOCK_CAPYBARA_A : PIXEL_THINGS_CLOCK_CAPYBARA_B) : (step ? PIXEL_THINGS_CLOCK_SHEEP_A : PIXEL_THINGS_CLOCK_SHEEP_B);

	z.p.shut = false;
	z.p.ear = t > 1500 && t < 3000 ? .7f : 0;
	z.p.wag = t > 5000 && t < 14000 ? 1 : 0;
	z.p.pitch = t > 8500 && t < 11000 ? -.35f : 0;
	z.p.bow = hop(t, 6300, 7900, 1);
	z.up = hop(t, 9300, 9650, 4) + hop(t, 9800, 10150, 4);
	z.p.air = z.up > 0;
	thing(s, rows, w, h, (int)lroundf(x) - w / 2, ground(s, (int)x) - h, left, true, capy ? (rgb){ 226, 182, 160 } : PLAIN, 1);
	return z;
}

/* He digs, and there is a bone */
#define DIG_MS 10000u
static him dig(scene *s, float t)
{
	him z = awake(s);
	const int nose = home_x(s) + 17, gy = ground(s, nose);
	const float deep = span(t, 900, 4800) * (1 - ease(t, 8600, 9800)), at = (float)((uint32_t)t % 320u) / 320;
	const rgb earth = lit(s->now->south ? (rgb){ 158, 76, 48 } : (rgb){ 120, 84, 58 }, s->light);
	const bool digs = t > 900 && t < 4800;

	z.p.shut = false;
	z.p.pant = 0;
	/* The hole and what came out of it */
	for (int x = -6; x <= 6; x++)
		if (abs(x) <= (int)(6 * deep)) {
			put(s, nose + x, gy - 1, mix(earth, (rgb){ 0, 0, 0 }, .5f));
			if (abs(x) < (int)(5 * deep)) put(s, nose + x, gy, mix(earth, (rgb){ 0, 0, 0 }, .62f));
		}
	for (int y = 0; y < (int)(5 * deep); y++)
		for (int x = y - 5; x <= 5 - y; x++) put(s, nose - 34 + x, gy - 1 - y, x < 0 ? mix(earth, s->light, .15f) : earth);
	if (t < 900) {
		z.p.pitch = -ease(t, 0, 600);
	} else if (digs) {
		z.p.bow = .85f + .15f * sinf(t / 320 * TAU);
		z.p.pitch = -.8f;
		z.p.wag = 1;
		/* Clods fly back over him */
		for (int i = 0; i < 6; i++) {
			const float k = fmodf(at + (float)i / 6, 1);

			over(s, nose - 2 - (int)(k * 32), gy - 2 - (int)(4 * k * (1 - k) * (10 + 5 * (float)(i % 3))), earth, 1);
		}
	} else {
		z.p.wag = 1;
		z.p.pitch = .3f;
		z.up = hop(t, 5400, 5800, 6) + hop(t, 5900, 6300, 6);
		z.p.air = z.up > 0;
	}
	draw_him(s, &z);
	if (t > 4800)
		thing(s, PIXEL_THINGS_CLOCK_BONE, PIXEL_THINGS_CLOCK_BONE_W, PIXEL_THINGS_CLOCK_BONE_H, nose - 1,
		      gy - 4 - (int)lroundf(15 * ease(t, 4800, 5200) + z.up), false, true, PLAIN, 1 - span(t, 9000, 9800));
	z.away = true;
	return z;
}

/* ---- by night ------------------------------------------------------------------ */

/* Visitors take him up for a look, and put him back; he sleeps through it */
#define SAUCER_MS 16000u
static him saucer(scene *s, float t)
{
	him z = sleeping(s);
	const int w = PIXEL_THINGS_CLOCK_SAUCER_W, h = PIXEL_THINGS_CLOCK_SAUCER_H, hx = home_x(s);
	const float in = ease(t, 0, 2600), out = span(t, 13600, 15400);
	const float x = (float)hx + (1 - in) * ((float)s->w - (float)hx + 20) + out * out * out * (float)s->w, y = (float)s->h * .47f + 1.6f * sinf(t / 420) - (1 - in) * 10 - out * out * 40;
	const float beam = span(t, 2800, 3300) * (1 - span(t, 12800, 13300)), lift = ease(t, 3600, 6800) * (1 - ease(t, 9400, 12600));
	const int gy = ground(s, hx), foot = (int)y + h, turn = (int)((uint32_t)t / 160u);

	for (int row = foot; beam > 0 && row < gy; row++) {
		const int half = 4 + (row - foot) * 14 / (gy - foot > 0 ? gy - foot : 1);

		for (int k = -half; k <= half; k++) over(s, hx + k, row, (rgb){ 170, 255, 170 }, beam * (abs(k) == half ? .16f : (row + turn) % 5 == 0 ? .34f : .22f));
	}
	z.up = lift * 13;
	z.p.rock = lift * .16f * sinf(t / 600);
	z.asleep = lift < .02f;
	draw_him(s, &z);
	z.away = true;
	for (int r = 0; r < h; r++)
		for (int k = 0; k < w; k++) {
			const char l = PIXEL_THINGS_CLOCK_SAUCER[r][k];
			rgb c;

			if (!letter(l, &c)) continue;
			if (l == 'l' || l == 'y') c = (k / 6 + turn) & 1 ? c : mix(c, (rgb){ 30, 34, 44 }, .7f);
			else c = lit(c, mix(s->light, (rgb){ 200, 220, 255 }, .55f));
			put(s, (int)lroundf(x) - w / 2 + k, (int)y + r, c);
		}
	return z;
}

/* A firefly on his nose wakes him: he stretches, tries for it, lies down */
#define FIREFLY_MS 14000u
static him firefly(scene *s, float t)
{
	him z = t < 2600 || t > 12600 ? sleeping(s) : awake(s);
	const float hx = (float)home_x(s), in = ease(t, 0, 2000), off = ease(t, 2600, 3400), out = span(t, 10800, 13400);
	const float x = hx + 15 + (1 - in) * 60 + off * (7 + 7 * sinf(t / 800)) + out * out * 90, up = 13 + (1 - in) * 24 + off * (20 + 6 * sinf(t / 520)) + out * 20;
	const float glow = .6f + .4f * sinf(t / 240);
	const int cx = (int)lroundf(x), cy = ground(s, (int)hx) - (int)lroundf(up);

	if (!z.asleep) {
		z.p.shut = false;
		z.p.pant = 0;
		z.p.wag = t > 5200 ? 1 : 0;
		z.p.duck = 1 - ease(t, 2600, 3000) + ease(t, 11600, 12400);
		z.p.sleep = ease(t, 11900, 12600);
		z.p.bow = hop(t, 3200, 4700, 1);
		z.p.yawn = hop(t, 3500, 4600, 1);
		z.p.pitch = t > 4800 && t < 11400 ? .7f : 0;
		z.up = hop(t, 6200, 6750, 12) + hop(t, 8700, 9250, 14);
		z.p.air = z.up > 0;
	}
	draw_him(s, &z);
	z.away = true;
	over(s, cx, cy, (rgb){ 236, 255, 140 }, 1);
	for (int dy = -3; dy <= 3; dy++)
		for (int dx = -3; dx <= 3; dx++)
			if (dx * dx + dy * dy <= 10 && (dx || dy)) over(s, cx + dx, cy + dy, (rgb){ 196, 242, 70 }, glow * .5f / (float)(dx * dx + dy * dy));
	return z;
}

/* What he dreams of */
#define DREAM_MS 13000u
static him dream(scene *s, float t)
{
	him z = sleeping(s);
	const int cx = home_x(s) + 30, gy = ground(s, home_x(s)), w = PIXEL_THINGS_CLOCK_DREAM_W, h = PIXEL_THINGS_CLOCK_DREAM_H;
	const int y0 = gy - 45 + (int)lroundf(sinf(t / 900));
	const float a = ease(t, 900, 1500) * (1 - ease(t, 11600, 12400));

	z.asleep = a <= 0;
	z.p.wag = t > 3000 && t < 11000 ? 1 : 0;
	/* Two puffs up to it, one after the other, then the cloud */
	for (int i = 0; i < 2; i++) {
		const float on = ease(t, 300 + 300 * (float)i, 600 + 300 * (float)i) * (1 - ease(t, 12000, 12600));
		const int x = home_x(s) + 17 + i * 5, y = gy - 21 - i * 7, r = 1 + i;

		for (int dy = -r; dy <= r; dy++)
			for (int dx = -r; dx <= r; dx++)
				if (dx * dx + dy * dy <= r * r + 1) over(s, x + dx, y + dy, (rgb){ 206, 212, 240 }, on * .9f);
	}
	if (a > 0) {
		/* A bone goes by, and another, and another: a good one */
		thing(s, PIXEL_THINGS_CLOCK_DREAM, w, h, cx - w / 2, y0, false, false, PLAIN, a * .92f);
		for (int k = 0; k < 3; k++) {
			const int bx = cx - w / 2 - 12 + (int)fmodf(t / 90 + (float)k * 18, 54), by = y0 + 3 + (k & 1);

			for (int y = 0; y < PIXEL_THINGS_CLOCK_BONE_H; y++)
				for (int x = 0; x < PIXEL_THINGS_CLOCK_BONE_W; x++)
					if (PIXEL_THINGS_CLOCK_BONE[y][x] != '.' && bx + x > cx - w / 2 + 2 && bx + x < cx + w / 2 - 3) over(s, bx + x, by + y, (rgb){ 92, 100, 158 }, a);
		}
	}
	return z;
}

/* Up for a moment, to sing at the moon */
#define SING_MS 13000u
static him sing(scene *s, float t)
{
	him z = t < 1200 || t > 11800 ? sleeping(s) : awake(s);
	const float a = hop(t, 3600, 5600, 1), b = hop(t, 6200, 9000, 1), note = a > b ? a : b;
	const int x0 = home_x(s) + 20, y0 = ground(s, home_x(s)) - 34;

	if (!z.asleep) {
		z.p.wag = 0;
		z.p.pant = 0;
		z.p.duck = 1 - ease(t, 1200, 1700) + ease(t, 10900, 11600);
		z.p.sleep = ease(t, 11200, 11800);
		z.p.pitch = ease(t, 2600, 3300) * (1 - ease(t, 9200, 9900));
		z.p.yawn = note > .15f ? .75f : 0;
		z.p.shut = note > .15f || t < 1500;
		z.p.ear = z.p.pitch * .8f;
	}
	draw_him(s, &z);
	z.away = true;
	/* His song, in notes */
	for (int i = 0; i < 5; i++) {
		const float from = i < 2 ? 3800 + 700 * (float)i : 6500 + 700 * (float)(i - 2), k = span(t, from, from + 2600);
		const int x = x0 + (int)(k * 20) + (int)lroundf(3 * sinf(k * 9 + (float)i)), y = y0 - (int)(k * 20);
		const float on = k <= 0 || k >= 1 ? 0 : k > .7f ? (1 - k) / .3f : 1;

		if (on <= 0) continue;
		for (int d = 0; d < 5; d++) over(s, x + 1, y - d, (rgb){ 226, 230, 255 }, on);
		over(s, x, y, (rgb){ 226, 230, 255 }, on);
		over(s, x, y + 1, (rgb){ 226, 230, 255 }, on);
		over(s, x + 1, y + 1, (rgb){ 226, 230, 255 }, on);
		over(s, x + 2, y - 4, (rgb){ 226, 230, 255 }, on);
		over(s, x + 3, y - 3, (rgb){ 226, 230, 255 }, on);
	}
	return z;
}

/* ---- which one, and when --------------------------------------------------------- */

static const struct { him (*play)(scene *s, float t); uint32_t ms; } DAY[CLOCKSCENE_EGGS_DAY] = {
	{ fly, FLY_MS }, { fetch, BALL_MS }, { butterfly, BUTTERFLY_MS }, { visit, VISIT_MS }, { zoomies, ZOOM_MS }, { dig, DIG_MS },
}, NIGHT[CLOCKSCENE_EGGS_NIGHT] = {
	{ saucer, SAUCER_MS }, { dream, DREAM_MS }, { firefly, FIREFLY_MS }, { sing, SING_MS },
};

static bool night(const struct tm *tm)
{
	const int m = tm->tm_hour * 60 + tm->tm_min;

	return m >= 21 * 60 + 30 || m < 6 * 60 + 36;
}

int clockscene_egg(const struct tm *tm, uint32_t ms, uint32_t *t)
{
	const uint32_t turn = ms / CLOCKSCENE_TURN_MS, into = ms % CLOCKSCENE_TURN_MS;
	const bool n = night(tm);
	const int i = (int)(turn % (n ? CLOCKSCENE_EGGS_NIGHT : CLOCKSCENE_EGGS_DAY));

	if (into < CLOCKSCENE_EGG_AT || into - CLOCKSCENE_EGG_AT >= (n ? NIGHT : DAY)[i].ms) return -1;
	*t = into - CLOCKSCENE_EGG_AT;
	return i;
}

uint32_t clockscene_frame_ms(const struct tm *tm, uint32_t ms)
{
	uint32_t t;

	return clockscene_egg(tm, ms, &t) >= 0 ? 50 : 100;
}

void clockzyper_draw(scene *s)
{
	uint32_t t = 0;
	const bool n = night(&s->now->tm);
	const int i = clockscene_egg(&s->now->tm, s->ms, &t);
	const him z = i >= 0 ? (n ? NIGHT : DAY)[i].play(s, (float)t) : n ? sleeping(s) : awake(s);

	draw_him(s, &z);
}
