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
	bool zzz;          /* ...and so they are while he walks in his sleep */
	bool ghost;        /* only his z's are seen */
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

static void thing(scene *s, const char *const *rows, int w, int h, int x0, int y0, bool left, bool edge, rgb tint, float a);
static him awake(const scene *s);
static him quiet(const scene *s);
static bool asleep_now(const scene *s);
static float lerp(float a, float b, float k)
{
	return a + (b - a) * k;
}

static void draw_him(scene *s, const him *is)
{
	him pose = *is;
	const him *z = &pose;
	uint8_t cells[ZY_BODY_ROWS][ZY_BODY_COLS];
	const int cx = home_x(s) + (int)lroundf(z->dx), gy = ground(s, cx), x0 = cx - ZY_BODY_COLS / 2, y0 = gy - (ZY_BODY_ROWS - 1) - (int)lroundf(z->up);
	/* He is what one looks at: tinted by the hour, and never as far as the land */
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, z->asleep ? .22f : .4f);
	const float shade = .22f * (1 - z->up / 40);

	int cap_col = -1, cap_row = 0, eye_col = -1, eye_row = 0;

	if (z->away) return;
	/* What he stands on is darker under him */
	for (int x = -13; shade > 0 && !z->ghost && x <= 13; x++)
		for (int y = 0; y < 2; y++)
			if (abs(x) + y * 4 <= 13) over(s, cx + x, gy - 1 + y, (rgb){ 0, 0, 0 }, shade);
	/* A scene by day takes him from how he stood, and gives him back so: his tail, his tongue, his ears and
	 * where he looks go over in its first and last third of a second, so nothing of him jumps */
	if (s->egg >= 0 && !asleep_now(s)) {
		/* ...and he is as he stood a frame before it ends, so its last picture is the quiet one's */
		const float len = (float)clockscene_egg_ms(s->egg), t = (float)s->egg_t, k = fminf(span(t, 0, 340), 1 - span(t, len - 400, len - 60));

		if (k < 1) {
			const him was = quiet(s);

			pose.p.wag = lerp(was.p.wag, pose.p.wag, k);
			pose.p.pant = lerp(was.p.pant, pose.p.pant, k);
			pose.p.pitch = lerp(was.p.pitch, pose.p.pitch, k);
			pose.p.ear = lerp(was.p.ear, pose.p.ear, k);
		}
	}
	zy_body(&z->p, s->ms, cells);
	/* The top of his head, for a hat, and his eye, for a pair of glasses */
	for (int y = 0; y < ZY_BODY_ROWS && cap_col < 0; y++) {
		int a = -1, b = -1;

		for (int x = ZY_BODY_COLS / 2; x < ZY_BODY_COLS; x++)
			if (cells[y][x] == ZY_CAP) {
				if (a < 0) a = x;
				b = x;
			}
		if (a >= 0) cap_col = (a + b + 1) / 2, cap_row = y;
	}
	for (int y = 0; y < ZY_BODY_ROWS && eye_col < 0; y++)
		for (int x = ZY_BODY_COLS / 2; x < ZY_BODY_COLS - 4; x++)
			if (cells[y][x] == ZY_INK && (cells[y][x - 1] == ZY_COAT || cells[y][x - 1] == ZY_CAP)) {
				eye_col = x;
				eye_row = y;
				break;
			}
	zy_outline(&cells[0][0], ZY_BODY_COLS, ZY_BODY_ROWS, ZY_BODY_COLS);
	for (int y = 0; y < ZY_BODY_ROWS && !z->ghost; y++)
		for (int x = 0; x < ZY_BODY_COLS; x++) {
			const uint8_t c = cells[y][z->left ? ZY_BODY_COLS - 1 - x : x];
			rgb is = c == ZY_CAPE ? INK(LIME) : c == ZY_CAPE_IN ? INK(LIME_SHADE) : of(zy_rgb[c]);

			/* Once in a long while his coat is gold */
			if (s->sky & SKY_SHINY) is = c == ZY_COAT ? INK(GOLD_COAT) : c == ZY_CAP ? INK(GOLD_CAP) : c == ZY_BEARD ? INK(GOLD_BEARD) : is;
			if (c) put(s, x0 + x, y0 + y, lit(is, light));
		}
	if ((s->sky & SKY_SHINY) && !z->ghost)
		for (int i = 0; i < 5; i++) {
			const uint32_t turn = s->ms / 420u + (uint32_t)i * 7u;
			const int x = cx - 16 + (int)(roll(turn, 601 + (uint32_t)i) % 33), y = gy - 4 - (int)(roll(turn, 611 + (uint32_t)i) % 26) - (int)lroundf(z->up);
			const float a = 1 - (float)((s->ms + (uint32_t)i * 150u) % 420u) / 420;

			over(s, x, y, (rgb){ 255, 255, 255 }, a);
			for (int k = 0; k < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), INK(SPARK), a * .6f);
		}
	if (s->hat && cap_col >= 0 && !z->ghost) {
		static const struct { const char *const *rows; int w, h; } HAT[] = {
			{ NULL, 0, 0 },
			{ PIXEL_THINGS_CLOCK_SANTA_HAT, PIXEL_THINGS_CLOCK_SANTA_HAT_W, PIXEL_THINGS_CLOCK_SANTA_HAT_H },
			{ PIXEL_THINGS_CLOCK_STRAW_HAT, PIXEL_THINGS_CLOCK_STRAW_HAT_W, PIXEL_THINGS_CLOCK_STRAW_HAT_H },
			{ PIXEL_THINGS_CLOCK_PARTY_HAT, PIXEL_THINGS_CLOCK_PARTY_HAT_W, PIXEL_THINGS_CLOCK_PARTY_HAT_H },
			{ PIXEL_THINGS_CLOCK_CROWN, PIXEL_THINGS_CLOCK_CROWN_W, PIXEL_THINGS_CLOCK_CROWN_H },
			{ PIXEL_THINGS_CLOCK_SHADES, PIXEL_THINGS_CLOCK_SHADES_W, PIXEL_THINGS_CLOCK_SHADES_H },
		};
		const int w = HAT[s->hat].w, h = HAT[s->hat].h;

		if (s->hat == HAT_SHADES) {
			/* They come down onto his nose as the minute begins */
			const int fall = s->now->tm.tm_sec < 2 ? (int)(26 * (1 - ease((float)s->now->tm.tm_sec * 1000 + (float)s->now->sub, 0, 1400))) : 0;
			const int ex = z->left ? ZY_BODY_COLS - 1 - eye_col - (w - 3) : eye_col - 2;

			if (eye_col >= 0) thing(s, HAT[s->hat].rows, w, h, x0 + ex, y0 + eye_row - 1 - fall, z->left, false, (rgb){ 255, 255, 255 }, 1);
		} else {
			const int hx = z->left ? ZY_BODY_COLS - 1 - cap_col : cap_col;

			thing(s, HAT[s->hat].rows, w, h, x0 + hx - w / 2, y0 + cap_row - h + 1, z->left, true, (rgb){ 255, 255, 255 }, 1);
		}
	}
	if (!z->asleep && !z->zzz) return;
	for (int i = 0; i < ZY_ZEES; i++) {
		uint8_t c[ZY_ZEE_MAX][ZY_ZEE_MAX];
		int zw, zh, dx, dy, col, row;
		const float a = zy_zee_at(i, s->ms, &dx, &dy);

		if (a <= 0) continue;
		zy_zee(i, c, &zw, &zh);
		zy_body_zee_cell(&col, &row);
		if (z->zzz && cap_col >= 0) col = cap_col + 2, row = cap_row;
		if (z->left) col = ZY_BODY_COLS - 1 - col, dx = -dx - zw;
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
				over(s, x0 + x, y0 + y, lit(INK(OUTLINE), light), a);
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
		/* His legs' beat goes on with the ground gone by, whichever way he runs */
		run(&z, out - z.dx);
		z.up = hop(t, 3500, 4000, 9);
		z.p.air = z.up > 0;
	} else if (t < 7000) {           /* and in once more, to a stop */
		const float k = span(t, 4900, 7000);

		z.dx = in * (1 - k) * (1 - k);
		run(&z, z.dx - in);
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
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, .35f), red = lit(INK(RED), light), white = lit((rgb){ 250, 246, 236 }, light), edge = lit(INK(OUTLINE), light);

	for (int y = -3; y <= 3; y++)
		for (int k = -3; k <= 3; k++) {
			const int d = k * k + y * y;

			if (d <= 5) put(s, cx + k, cy + y, (turn & 1 ? k : y) * (turn & 2 ? -1 : 1) > 0 ? red : white);
			else if (d <= 10) put(s, cx + k, cy + y, edge);
		}
}

/* Somebody throws a ball, and he brings it back */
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
		z.p.phase = (far - 15 - z.dx) / ZY_WALK_CELLS * 2;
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

/* A butterfly: its middle, and its wings open or shut */
static void butterfly_at(scene *s, int cx, int cy, bool open)
{
	const rgb wing = lit(INK(BUTTERFLY), s->light), rim = lit(INK(BUTTERFLY_RIM), s->light);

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
}

/* A butterfly that will not be caught */
static him butterfly(scene *s, float t)
{
	him z = awake(s);
	const float in = span(t, 0, 2500), out = span(t, 10500, 13000), hx = (float)home_x(s);
	const float x = hx + 21 + 6 * sinf(t / 700) + (1 - in) * 90 + out * out * 100, up = 31 + 6 * sinf(t / 430) + (1 - in) * 12 + out * 34;
	const int cx = (int)lroundf(x), cy = ground(s, (int)hx) - (int)lroundf(up);
	const bool open = (uint32_t)t / 110u & 1;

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
	butterfly_at(s, cx, cy, open);
	return z;
}

/* A neighbor goes by: a capybara in Maringa, a sheep in the valley */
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
	thing(s, rows, w, h, (int)lroundf(x) - w / 2, ground(s, (int)x) - h, left, true, PLAIN, 1);
	return z;
}

/* He digs, and there is a bone */
static him dig(scene *s, float t)
{
	him z = awake(s);
	const int nose = home_x(s) + 17, gy = ground(s, nose);
	const float deep = span(t, 900, 4800) * (1 - ease(t, 8600, 9800)), at = (float)((uint32_t)t % 320u) / 320;
	const rgb earth = lit(s->now->south ? INK(EARTH_MARINGA) : INK(EARTH_VALLEY), s->light);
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
	/* Its light comes up out of the dark, and goes back into it */
	over(s, cx, cy, (rgb){ 236, 255, 140 }, span(t, 0, 500) * (1 - span(t, 13400, 14000)));
	for (int dy = -3; dy <= 3; dy++)
		for (int dx = -3; dx <= 3; dx++)
			if (dx * dx + dy * dy <= 10 && (dx || dy)) over(s, cx + dx, cy + dy, (rgb){ 196, 242, 70 }, span(t, 0, 500) * (1 - span(t, 13400, 14000)) * glow * .5f / (float)(dx * dx + dy * dy));
	return z;
}

/* What he dreams of */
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
		for (int d = 0; d < 5; d++) over(s, x + 1, y - d, INK(NOTE), on);
		over(s, x, y, INK(NOTE), on);
		over(s, x, y + 1, INK(NOTE), on);
		over(s, x + 1, y + 1, INK(NOTE), on);
		over(s, x + 2, y - 4, INK(NOTE), on);
		over(s, x + 3, y - 3, INK(NOTE), on);
	}
	return z;
}



/* ---- small things the scenes draw ------------------------------------------------------ */

static void line(scene *s, int x0, int y0, int x1, int y1, rgb c, float a)
{
	const int dx = abs(x1 - x0), dy = -abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
	int err = dx + dy;

	for (int n = 0; n < 400; n++) {
		over(s, x0, y0, c, a);
		if (x0 == x1 && y0 == y1) return;
		if (2 * err >= dy) err += dy, x0 += sx;
		else err += dx, y0 += sy;
	}
}

/* A small light with four rays */
static void spark(scene *s, int x, int y, rgb c, float a)
{
	if (a <= 0) return;
	over(s, x, y, (rgb){ 255, 255, 255 }, a);
	for (int k = 0; k < 4; k++) over(s, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3), c, a * .6f);
}

/* A ball of `r` cells with a dark cell round it: `two` its second color, in patches that turn as it rolls */
static void round_ball(scene *s, float x, float y, int r, rgb one, rgb two, float turn)
{
	const int cx = (int)lroundf(x), cy = (int)lroundf(y), q = (int)lroundf(turn) & 3;
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, .35f), edge = lit(INK(OUTLINE), light);

	for (int j = -r - 1; j <= r + 1; j++)
		for (int k = -r - 1; k <= r + 1; k++) {
			const int d = k * k + j * j;
			const int u = q & 1 ? j : k, v = q & 1 ? -k : j, a = q & 2 ? -u : u, b = q & 2 ? -v : v;

			if (d <= r * r + 1) put(s, cx + k, cy + j, lit((a == 0 && b == 0) || (abs(a) == r - 1 && abs(b) >= r - 1) || (a == -r + 1 && b == 0) || (a == 1 && b == r - 1) ? two : one, light));
			else if (d <= (r + 1) * (r + 1) + 1) put(s, cx + k, cy + j, edge);
		}
}

static float tri(float x)
{
	const float k = x - floorf(x);

	return k < .5f ? k * 2 : 2 - k * 2;
}

/* ---- by day ---------------------------------------------------------------------------- */

/* A handheld in the grass: he lies down to it and plays, and wins */
static him handheld(scene *s, float t)
{
	him z = awake(s);
	const int w = PIXEL_THINGS_CLOCK_HANDHELD_W, h = PIXEL_THINGS_CLOCK_HANDHELD_H, x0 = home_x(s) + 26, gy = ground(s, x0 + w / 2), y0 = gy - h + 2;
	const float there = ease(t, 0, 500) * (1 - ease(t, 14000, 14800));
	const bool on = t > 2700 && t < 12500, won = t > 10300 && t < 12500;

	z.p.shut = false;
	z.p.pant = 0;
	z.p.ear = t < 1300 ? ease(t, 100, 400) * .7f : won ? .6f : 0;
	z.p.duck = ease(t, 1400, 2400) * (1 - ease(t, 12800, 13700));
	z.p.pitch = t < 1400 ? -ease(t, 400, 1000) * .7f : won ? .5f * hop(t, 10300, 12300, 1) : -.25f - .1f * sinf(t / 260);
	z.p.wag = t > 2700 ? 1 : 0;
	z.p.yawn = won && tri(t / 500) > .6f ? .5f : 0;
	draw_him(s, &z);
	z.away = true;
	thing(s, PIXEL_THINGS_CLOCK_HANDHELD, w, h, x0, y0, false, true, PLAIN, there);
	if (on) {
		/* A ball and a bat on its screen, which is nine cells by five */
		const int bx = (int)lroundf(tri(t / 1500) * 8), by = (int)lroundf(tri(t / 900 + .3f) * 3), bat = bx < 1 ? 1 : bx > 7 ? 7 : bx;
		const rgb lime = { 190, 242, 60 };

		for (int y = 0; y < 5; y++)
			for (int x = 0; x < 9; x++) put(s, x0 + 3 + x, y0 + 1 + y, won ? (((x + y + (int)(t / 120)) & 3) ? INK(SCREEN) : lime) : INK(SCREEN));
		if (!won) {
			put(s, x0 + 3 + bx, y0 + 1 + by, (rgb){ 255, 255, 255 });
			for (int k = -1; k <= 1; k++) put(s, x0 + 3 + bat + k, y0 + 5, lime);
		}
		/* Its light on him by night */
		if (s->stars > .3f)
			for (int y = -5; y <= 3; y++)
				for (int x = -9; x <= 3; x++)
					if ((1 - sqrtf((float)(x * x + y * y)) / 9) * .7f > weave(x0 + x, y0 + y)) over(s, x0 + x, y0 + y, lime, .16f);
		/* Its sounds: a square of light up from it at each beat */
		for (int i = 0; i < 3; i++) {
			const float k = fmodf(t / 1400 + (float)i / 3, 1);
			const int nx = x0 + 4 + i * 4 + (int)lroundf(2 * sinf(k * 7 + (float)i)), ny = y0 - 2 - (int)(k * 14);
			const rgb c = i == 0 ? lime : i == 1 ? (rgb){ 255, 255, 255 } : INK(PINK);

			over(s, nx, ny, c, 1 - k);
			over(s, nx + 1, ny, c, 1 - k);
			over(s, nx, ny - 1, c, (1 - k) * (k < .5f));
			over(s, nx + 1, ny - 1, c, (1 - k) * (k < .5f));
		}
	}
	if (won) {
		const float k = span(t, 10300, 11500);

		for (int i = 0; i < 10; i++) {
			const float a = (float)i / 10 * TAU;

			spark(s, x0 + w / 2 + (int)lroundf(cosf(a) * k * 15), y0 - 4 + (int)lroundf(sinf(a) * k * 11 - 8 * k), i & 1 ? INK(LIME) : INK(SPARK), 1 - k);
		}
	}
	return z;
}

/* How far up he has to go for his head to meet the time's foot from where he stands */
static float to_the_time(const scene *s)
{
	return (float)(ground(s, home_x(s)) - 25 - (clockscene_digit_y(s) + DIGITS_H) + 2);
}

/* Under the time, a jump at a digit from below, and a bone out of its top: three of them */
static him bump(scene *s, float t)
{
	static const int DIGIT[3] = { 1, 3, 4 };
	static const float AT[3] = { 1500, 3500, 5300 };
	him z = awake(s);
	const float hx = (float)home_x(s), high = to_the_time(s);
	float to[3];

	z.p.shut = false;
	/* His head is ten cells before his middle */
	for (int i = 0; i < 3; i++) to[i] = (float)clockscene_digit_x(s, DIGIT[i]) - 10 - hx;
	if (t < 400) {
		z.p.pitch = ease(t, 0, 300) * .8f;
		z.p.ear = .6f;
	} else if (t < 6300) {
		const float a = t < AT[0] ? 0 : t < AT[1] ? to[0] : t < AT[2] ? to[1] : to[2];
		const int leg = t < AT[0] ? 0 : t < AT[1] ? 1 : t < AT[2] ? 2 : 3;

		if (leg == 0) z.dx = ease(t, 400, AT[0]) * to[0];
		else if (leg < 3) z.dx = a + ease(t, AT[leg - 1] + 850, AT[leg]) * (to[leg] - a);
		else z.dx = a;
		run(&z, z.dx);
		for (int i = 0; i < 3; i++) {
			const float up = hop(t, AT[i], AT[i] + 800, high);

			if (up > 0) {
				z.up = up;
				z.p.air = true;
				z.p.gait = ZY_BODY_STAND;
				z.p.pitch = .6f;
				z.dx = to[i];
			}
			/* The digit goes up as his head meets it, and comes back down */
			s->lift[DIGIT[i]] = (int)lroundf(hop(t, AT[i] + 330, AT[i] + 800, 4));
		}
		if (z.up <= 0 && t > AT[2] + 800) z.p.gait = ZY_BODY_STAND, z.p.wag = 1;
	} else if (t < 8600) {
		z.dx = to[2] * (1 - ease(t, 6300, 8600));
		z.left = true;
		run(&z, to[2] - z.dx);
	} else {
		z.p.wag = 1;
		z.p.pant = .75f + .25f * sinf(t / 1000 * 3 * TAU);
	}
	/* What comes out of each: a bone, up and gone */
	for (int i = 0; i < 3; i++) {
		const float k = span(t, AT[i] + 400, AT[i] + 1300);
		const int bx = clockscene_digit_x(s, DIGIT[i]) - PIXEL_THINGS_CLOCK_BONE_W / 2, by = clockscene_digit_y(s) - 3 - (int)(9 * (1 - (1 - k) * (1 - k)));

		if (k <= 0 || k >= 1) continue;
		thing(s, PIXEL_THINGS_CLOCK_BONE, PIXEL_THINGS_CLOCK_BONE_W, PIXEL_THINGS_CLOCK_BONE_H, bx, by, false, true, PLAIN, k > .7f ? (1 - k) / .3f : 1);
		spark(s, bx - 3, by + 1, INK(SPARK), k < .4f ? 1 - k / .4f : 0);
		spark(s, bx + PIXEL_THINGS_CLOCK_BONE_W + 2, by - 1, INK(SPARK), k < .5f ? 1 - k / .5f : 0);
	}
	return z;
}

/* Round after his own tail, faster and faster, and dizzy after */
static him tailspin(scene *s, float t)
{
	him z = awake(s);
	const int cx = home_x(s), gy = ground(s, cx);

	z.p.shut = false;
	if (t < 700) {
		z.p.bow = ease(t, 0, 250) * (1 - ease(t, 500, 700));
		z.p.wag = 1;
	} else if (t < 4300) {
		const float k = ease(t, 700, 4300), turns = 16 * k;

		z.left = (int)turns & 1;
		z.up = 2.5f * fabsf(sinf(turns * TAU / 2));
		z.p.gait = ZY_BODY_RUN;
		z.p.phase = turns * 1.3f;
		z.p.ear = .5f;
		z.p.wag = 1;
		z.p.pitch = -.3f;
	} else if (t < 7600) {
		const float out = 1 - span(t, 4300, 7600);

		z.p.rock = .09f * out * sinf(t / 240);
		z.p.pitch = .3f * out * sinf(t / 330);
		z.p.pant = 0;
		z.p.shut = (uint32_t)t / 300u % 3u == 0;
		z.p.ear = .3f;
		/* Stars round his head */
		for (int i = 0; i < 3; i++) {
			const float a = t / 300 + (float)i * TAU / 3;

			if (sinf(a) > -.3f) spark(s, cx + 9 + (int)lroundf(9 * cosf(a)), gy - 31 + (int)lroundf(2.5f * sinf(a)), INK(SPARK), out);
		}
		draw_him(s, &z);
		z.away = true;
		for (int i = 0; i < 3; i++) {
			const float a = t / 300 + (float)i * TAU / 3;

			if (sinf(a) <= -.3f) spark(s, cx + 9 + (int)lroundf(9 * cosf(a)), gy - 31 + (int)lroundf(2.5f * sinf(a)), INK(SPARK), out);
		}
	} else {
		z.p.squash = t < 7750 ? .92f : 1;
		z.p.wag = 1;
		z.p.pant = .75f + .25f * sinf(t / 1000 * 3 * TAU);
	}
	return z;
}

static void kite_at(scene *s, int kx, int ky, float t, float a)
{
	static const rgb BOW[3] = { { PIXEL_CLOCK_INK_RED }, { PIXEL_CLOCK_INK_BLUE }, { PIXEL_CLOCK_INK_WHITE } };

	thing(s, PIXEL_THINGS_CLOCK_KITE, PIXEL_THINGS_CLOCK_KITE_W, PIXEL_THINGS_CLOCK_KITE_H, kx - 3, ky - 5, false, true, PLAIN, a);
	/* Its tail of bows, which follows it */
	for (int i = 0; i < 7; i++) over(s, kx + (int)lroundf(1.6f * sinf(t / 170 - (float)i * .9f)) - i / 3, ky + 6 + i, lit(BOW[i % 3], s->light), a * (i & 1 ? 1 : .0f + 1));
}

/* A kite, up on its line, and away when the wind takes it */
static him kite(scene *s, float t)
{
	him z = awake(s);
	const float hx = (float)home_x(s), far = fminf(46, (float)s->w * .3f), gy = (float)ground(s, (int)hx);
	float kx, ky;

	z.p.shut = false;
	if (t < 2400) {
		const float k = ease(t, 300, 2400);

		z.dx = ease(t, 200, 2200) * far;
		if (t > 200) run(&z, z.dx);
		kx = hx + z.dx - 14 - 20 * k;
		ky = gy - 10 - 40 * k;
	} else if (t < 10400) {
		const float u = (t - 2400) / 1150;

		z.dx = far;
		z.left = true;
		z.p.pitch = .8f;
		z.p.wag = 1;
		z.p.pant = 0;
		kx = hx + far - 34 + 13 * sinf(u);
		ky = gy - 50 + 5 * sinf(2 * u) - 2 * ease(t, 2400, 3400);
	} else {
		const float k = span(t, 10400, 13000);

		z.dx = far * (1 - ease(t, 13000, 15200));
		z.left = t < 15350;
		z.p.pitch = t < 12600 ? .8f : 0;
		z.p.ear = t < 12600 ? .8f : 0;
		z.p.wag = 0;
		z.p.pant = 0;
		if (t > 13000 && t < 15200) {
			z.p.gait = ZY_BODY_WALK;
			z.p.phase = (far - z.dx) / ZY_WALK_CELLS * 2;
		}
		kx = hx + far - 34 + 13 * sinf(8000.f / 1150) - k * k * ((float)s->w * .7f);
		ky = gy - 50 + 5 * sinf(16000.f / 1150) - k * 46;
	}
	/* The line from his mouth to it, with a little sag, until it goes */
	if (t > 300 && t < 10700) {
		const float mx = hx + z.dx + (z.left ? -17 : 17), my = gy - 19 - (z.p.pitch > 0 ? 4 : 0);
		const rgb cord = lit(INK(WHITE), s->light);
		int px = (int)mx, py = (int)my;

		for (int i = 1; i <= 8; i++) {
			const float k = (float)i / 8;
			const int x = (int)lroundf(mx + (kx - mx) * k), y = (int)lroundf(my + (ky + 5 - my) * k + 4 * 4 * k * (1 - k));

			line(s, px, py, x, y, cord, .7f);
			px = x;
			py = y;
		}
	}
	draw_him(s, &z);
	z.away = true;
	kite_at(s, (int)lroundf(kx), (int)lroundf(ky), t, t < 300 ? t / 300 : 1);
	return z;
}

static void bubble(scene *s, int cx, int cy, int r, float a)
{
	const rgb rim = mix(s->light, INK(ICE), .6f);

	for (int y = -r; y <= r; y++)
		for (int x = -r; x <= r; x++) {
			const int d = x * x + y * y;

			if (d > r * r + 1) continue;
			if (d >= r * r - r + 1) over(s, cx + x, cy + y, rim, a * .8f);
			else over(s, cx + x, cy + y, rim, a * .12f);
		}
	over(s, cx - r + 1, cy - r + 1, (rgb){ 255, 255, 255 }, a);
}

/* Soap bubbles go by: he gets two, and the last one gets him */
static him bubbles(scene *s, float t)
{
	static const struct { float at, up; int r; bool his; } B[7] = {
		{ 3000, 33, 3, true }, { 4300, 22, 2, false }, { 5600, 38, 2, false }, { 7000, 31, 3, true }, { 8200, 44, 2, false }, { 9300, 40, 3, false }, { 10700, 22, 2, false },
	};
	him z = awake(s);
	const float hx = (float)home_x(s), gy = (float)ground(s, (int)hx), nose = hx + 19;
	float look = 0;

	z.p.shut = false;
	z.p.pant = 0;
	z.p.wag = t > 1500 ? 1 : 0;
	z.p.ear = t > 1200 && t < 2200 ? .7f : 0;
	z.up = hop(t, 2700, 3250, 13) + hop(t, 6700, 7250, 11);
	z.p.air = z.up > 0;
	/* The last one sits on his nose, and he sneezes it off */
	if (t > 10700 && t < 11600) z.p.ear = .8f, z.p.wag = 0;
	if (t > 11600 && t < 11900) z.p.pitch = -1, z.p.squash = .9f, z.p.shut = true;
	else if (t > 1500 && t < 10700) look = .35f + .3f * sinf(t / 600);
	if (t <= 11600 || t >= 11900) z.p.pitch = look;
	draw_him(s, &z);
	z.away = true;
	for (int i = 0; i < 7; i++) {
		const bool last = i == 6;
		/* Eight cells a second from the right, over his nose at its moment */
		float x = nose + (B[i].at - t) * .008f, y = gy - B[i].up - 3 * sinf(t / 520 + (float)i * 2);
		const float gone = B[i].his ? B[i].at : last ? 11600 : 1e9f;

		if (last) {
			if (t > B[i].at) x = nose + 3, y = gy - 22;
			else y = gy - 22 - 16 * span(B[i].at - t, 0, 3000);
		}
		if (t < gone) {
			/* They come out of the air as it begins, and what is left goes back into it */
			if (x < (float)s->w + 6 && x > -6) bubble(s, (int)lroundf(x), (int)lroundf(y), B[i].r, span(x, -6, 2) * (1 - span(x, (float)s->w - 6, (float)s->w + 4)) * span(t, 0, 700) * (1 - span(t, 12700, 13400)));
		} else if (t < gone + 200) {
			/* It goes in a ring of drops */
			const float k = (t - gone) / 200;
			const int px = (int)lroundf(last ? nose + 3 : nose), py = (int)lroundf(last ? gy - 22 : gy - B[i].up);

			for (int j = 0; j < 6; j++) over(s, px + (int)lroundf(cosf((float)j * TAU / 6) * (2 + 4 * k)), py + (int)lroundf(sinf((float)j * TAU / 6) * (2 + 4 * k)), (rgb){ 255, 255, 255 }, 1 - k);
		}
	}
	return z;
}

/* A football: he keeps it up on his head, and the last one goes as high as the time */
static him juggle(scene *s, float t)
{
	him z = awake(s);
	const float hx = (float)home_x(s), gy = (float)ground(s, (int)hx), head = hx + 10, top = gy - 30;
	const rgb white = { 250, 248, 240 }, ink = { 40, 42, 44 };
	const float colon = (float)clockscene_digit_x(s, 2), foot = (float)(clockscene_digit_y(s) + DIGITS_H + 4);
	float bx, by;

	z.p.shut = false;
	z.p.pant = 0;
	if (t < 1700) {                  /* it rolls in from behind him */
		z.left = t > 300 && t < 1500;
		z.p.ear = .5f;
		bx = -6 + (hx - 16 + 6) * ease(t, 0, 1700);
		by = (float)ground(s, (int)bx) - 3;
		round_ball(s, bx, by, 3, white, ink, bx / 3);
		draw_him(s, &z);
		z.away = true;
		return z;
	}
	if (t < 2300) {                  /* under it with his nose, and up it goes */
		const float k = span(t, 1700, 2300);

		z.p.bow = hop(t, 1700, 2150, 1);
		bx = hx - 16 + (head - hx + 16) * k;
		by = gy - 3 + (top - gy + 3) * k - 10 * 4 * k * (1 - k);
	} else if (t < 8300) {           /* six on his head, each higher */
		const int n = (int)((t - 2300) / 1000);
		const float k = fmodf(t - 2300, 1000) / 1000;

		z.p.pitch = .9f;
		z.p.wag = 1;
		z.p.squash = k < .09f || k > .94f ? .92f : 1;
		bx = head + 2 * sinf((float)n * 2.1f) * (1 - fabsf(2 * k - 1));
		by = top - 4 * k * (1 - k) * (12 + 3 * (float)n);
	} else if (t < 9500) {           /* the last, up to the colon, which it knocks */
		const float k = span(t, 8300, 9500);

		z.p.pitch = .9f;
		z.p.ear = .6f;
		bx = head + (colon - head) * k;
		by = top + (foot - top) * (1 - (1 - k) * (1 - k));
		s->lift[2] = (int)lroundf(hop(t, 9400, 9900, 3));
	} else {                         /* and down, two bounces, and off */
		const float k = span(t, 9500, 12600), land = hx + 62;
		const float fall = span(t, 9500, 10300);

		z.p.pitch = t < 10400 ? .6f : 0;
		z.p.wag = 1;
		z.p.pant = t > 11000 ? .75f + .25f * sinf(t / 1000 * 3 * TAU) : 0;
		s->lift[2] = (int)lroundf(hop(t, 9400, 9900, 3));
		bx = colon + (land - colon) * fall + ((float)s->w + 10 - land) * ease(t, 10300, 12600);
		by = t < 10300 ? foot + ((float)ground(s, (int)land) - 3 - foot) * fall * fall
		     : (float)ground(s, (int)bx) - 3 - hop(t, 10300, 10900, 9) - hop(t, 10900, 11300, 4);
		(void)k;
	}
	draw_him(s, &z);
	z.away = true;
	round_ball(s, bx, by, 3, white, ink, t < 8300 ? t / 190 : bx / 3);
	return z;
}

/* A hole's dark mouth and the earth round it */
static void hole(scene *s, int cx, float a)
{
	const int gy = ground(s, cx);
	const rgb earth = lit(s->now->south ? INK(EARTH_MARINGA) : INK(EARTH_VALLEY), s->light);

	for (int x = -5; x <= 5; x++) {
		over(s, cx + x, gy - 1, mix(earth, (rgb){ 0, 0, 0 }, abs(x) < 4 ? .7f : .2f), a);
		if (abs(x) < 4) over(s, cx + x, gy, mix(earth, (rgb){ 0, 0, 0 }, .75f), a);
	}
	over(s, cx - 6, gy - 1, earth, a);
	over(s, cx + 6, gy - 1, earth, a);
	over(s, cx - 5, gy - 2, mix(earth, s->light, .15f), a);
	over(s, cx + 5, gy - 2, earth, a);
}

/* Who lives in the hole: up out of it between `a` and `b` */
static void critter(scene *s, int cx, float t, float a, float b)
{
	const bool owl = s->now->south;
	const int w = owl ? PIXEL_THINGS_CLOCK_BURROW_OWL_W : PIXEL_THINGS_CLOCK_MARMOT_W, h = owl ? PIXEL_THINGS_CLOCK_BURROW_OWL_H : PIXEL_THINGS_CLOCK_MARMOT_H;
	const char *const *rows = owl ? PIXEL_THINGS_CLOCK_BURROW_OWL : PIXEL_THINGS_CLOCK_MARMOT;
	const int up = (int)lroundf((float)(h - 1) * ease(t, a, a + 160) * (1 - ease(t, b - 130, b))), gy = ground(s, cx);
	const rgb light = mix(s->light, (rgb){ 255, 255, 255 }, .25f);

	if (up <= 0) return;
	for (int y = 0; y < up; y++)
		for (int x = -1; x <= w; x++) {
			rgb c;
			const bool in = x >= 0 && x < w && rows[y][x] != '.';

			if (in && letter(rows[y][x], &c)) put(s, cx - w / 2 + x, gy - 1 - up + y, lit(c, light));
			else if (!in && ((x > 0 && x <= w && rows[y][x - 1] != '.') || (x + 1 >= 0 && x + 1 < w && rows[y][x + 1] != '.') || (y > 0 && x >= 0 && x < w && rows[y - 1][x] != '.')))
				put(s, cx - w / 2 + x, gy - 1 - up + y, lit(INK(OUTLINE), light));
		}
	/* The cell over its head */
	for (int x = 0; x < w; x++)
		if (rows[0][x] != '.') put(s, cx - w / 2 + x, gy - 2 - up, lit(INK(OUTLINE), light));
}

/* Three holes, and whoever lives in them is never in the one he goes for: a marmot in the valley, a
 * burrowing owl in Maringa */
static him popup(scene *s, float t)
{
	static const float HOLE[3] = { 20, 46, 72 };
	him z = awake(s);
	const int hx = home_x(s);
	const float a = ease(t, 0, 500) * (1 - ease(t, 14200, 15000));

	z.p.shut = false;
	z.p.pant = 0;
	for (int i = 0; i < 3; i++) hole(s, hx + (int)HOLE[i], a);
	if (t < 1500) {
		z.p.ear = t > 900 ? .8f : 0;
		z.p.pitch = t > 900 ? -.2f : 0;
	} else if (t < 2500) {           /* at the middle one */
		z.dx = ease(t, 1500, 2100) * 26;
		run(&z, z.dx);
		z.up = hop(t, 2050, 2450, 7);
		z.p.air = z.up > 0;
		if (z.up > 0) z.p.gait = ZY_BODY_STAND, z.p.pitch = -.8f;
	} else if (t < 4300) {           /* at the far one */
		z.dx = 26 + ease(t, 3100, 3800) * 26;
		if (t > 3100 && t < 3800) run(&z, z.dx);
		else z.p.pitch = t < 3100 ? .2f : -.8f, z.p.ear = .7f;
		z.up = hop(t, 3800, 4200, 7);
		z.p.air = z.up > 0;
	} else if (t < 6700) {           /* behind him: round, and at that one */
		z.left = t > 5000;
		z.dx = 52 - ease(t, 5400, 6000) * 12;
		if (t > 5400 && t < 6000) run(&z, 52 - z.dx);
		else z.p.ear = .7f, z.p.pitch = t > 6000 ? -.8f : 0;
		z.up = hop(t, 6050, 6450, 7);
		z.p.air = z.up > 0;
	} else if (t < 9300) {           /* one, another, the third: he cannot keep up */
		z.dx = 40;
		z.left = !(t > 7500 && t < 8200);
		z.p.ear = 1;
		z.p.pitch = .2f * sinf(t / 130);
	} else if (t < 12600) {          /* all three look at him: he gives up */
		z.dx = 40;
		z.p.duck = ease(t, 9500, 10200) * (1 - ease(t, 12000, 12600));
		z.p.pant = .75f + .25f * sinf(t / 1000 * 3 * TAU);
		z.p.ear = .3f;
	} else {
		z.dx = 40 * (1 - ease(t, 12700, 14700));
		z.left = t < 14900;
		if (t > 12700 && t < 14700) {
			z.p.gait = ZY_BODY_WALK;
			z.p.phase = (40 - z.dx) / ZY_WALK_CELLS * 2;
		}
		z.p.wag = t > 14900;
	}
	draw_him(s, &z);
	z.away = true;
	critter(s, hx + (int)HOLE[1], t, 800, 2050);
	critter(s, hx + (int)HOLE[2], t, 2600, 3850);
	critter(s, hx + (int)HOLE[0], t, 4500, 6100);
	critter(s, hx + (int)HOLE[2], t, 6800, 7400);
	critter(s, hx + (int)HOLE[1], t, 7500, 8100);
	critter(s, hx + (int)HOLE[0], t, 8200, 8800);
	for (int i = 0; i < 3; i++) critter(s, hx + (int)HOLE[i], t, 9300 + 150 * (float)i, 12000);
	return z;
}

/* Maringa: a band of coatis goes by, tails up, and the young one stops to say hello */
static him coatis(scene *s, float t)
{
	him z = awake(s);
	const float hx = (float)home_x(s), pace = ((float)s->w + 90) / 15000, stop = hx + 36;
	const bool step = (uint32_t)t / 230u & 1;
	/* The young one: with the band, a stop before him, then at a run after them */
	const float with = (float)s->w + 14 + 46 - pace * t, at = (stop - ((float)s->w + 60)) / -pace;
	const float pup = t < at ? with : t < at + 3000 ? stop : stop - pace * 2.4f * (t - at - 3000);
	const bool here = t > at && t < at + 3000;

	z.p.shut = false;
	z.p.ear = t > 1500 && t < 3000 ? .7f : 0;
	z.p.wag = t > 4000 && t < 16000 ? 1 : 0;
	z.p.bow = hop(t, at + 400, at + 1900, 1);
	z.p.pitch = here ? -.3f : 0;
	/* He looks after them as they go */
	z.left = t > at + 3200 && t < 16800;
	z.up = hop(t, at + 2100, at + 2450, 4);
	z.p.air = z.up > 0;
	draw_him(s, &z);
	z.away = true;
	for (int i = 0; i < 2; i++) {
		const float x = (float)s->w + 14 + 26 * (float)i - pace * t;
		const int w = PIXEL_THINGS_CLOCK_COATI_A_W, h = PIXEL_THINGS_CLOCK_COATI_A_H;

		thing(s, step ^ i ? PIXEL_THINGS_CLOCK_COATI_A : PIXEL_THINGS_CLOCK_COATI_B, w, h, (int)lroundf(x) - w / 2, ground(s, (int)x) + 5 - h, true, true, PLAIN, 1);
	}
	{
		const int w = PIXEL_THINGS_CLOCK_COATI_PUP_A_W, h = PIXEL_THINGS_CLOCK_COATI_PUP_A_H;
		const bool fast = t > at + 3000, legs = here ? false : fast ? (uint32_t)t / 120u & 1 : !step;
		const int up = (int)lroundf(hop(t, at + 900, at + 1200, 3) + hop(t, at + 1300, at + 1600, 3));

		thing(s, legs ? PIXEL_THINGS_CLOCK_COATI_PUP_A : PIXEL_THINGS_CLOCK_COATI_PUP_B, w, h, (int)lroundf(pup) - w / 2, ground(s, (int)pup) + 4 - h - up, true, true, PLAIN, 1);
	}
	return z;
}

/* Maringa: a lapwing will have nobody near its nest */
static him lapwing(scene *s, float t)
{
	him z = awake(s);
	const float hx = (float)home_x(s), post = hx + 54, gy = (float)ground(s, (int)post);
	float bx, up = 0;
	bool left = true, air = false;

	z.p.shut = false;
	if (t < 2500) {                  /* it walks in, and stands */
		bx = (float)s->w + 8 + (post - (float)s->w - 8) * span(t, 0, 2500);
		z.p.ear = t > 1200 ? .6f : 0;
	} else if (t < 4400) {           /* he goes to see */
		bx = post;
		z.dx = ease(t, 2600, 4200) * 20;
		z.p.gait = t > 2600 && t < 4200 ? ZY_BODY_WALK : ZY_BODY_STAND;
		z.p.phase = z.dx / ZY_WALK_CELLS * 2;
		z.p.pitch = -.3f;
		z.p.wag = 1;
	} else if (t < 6000) {           /* it comes at him, low over his head */
		const float k = span(t, 4400, 6000);

		air = true;
		bx = post + (hx - 12 - post) * k;
		up = 8 + 34 * ease(k, 0, .3f) - 7 * hop(k, .35f, .8f, 1);
		z.dx = 20;
		z.p.duck = hop(t, 4900, 5900, .55f);
		z.p.ear = 1;
		z.p.pitch = -.5f;
	} else if (t < 7700) {           /* and back the other way */
		const float k = span(t, 6000, 7700);

		air = true;
		left = false;
		bx = hx - 12 + (post + 12 - hx) * k;
		up = 8 + 34 * (1 - ease(k, .7f, 1)) - 7 * hop(k, .15f, .6f, 1);
		z.dx = 20 * (1 - ease(t, 6700, 7700));
		z.left = t > 6500;
		z.p.duck = hop(t, 6000, 6700, .55f);
		z.p.ear = 1;
		if (t > 6700) run(&z, 20 - z.dx);
	} else {                         /* he keeps his distance; it walks off */
		bx = post + ((float)s->w + 10 - post) * ease(t, 10500, 14800);
		left = t < 10500;
		z.left = t < 8300;
		z.p.ear = t < 9500 ? .5f : 0;
		z.p.wag = t > 9500;
		z.p.pant = t > 8600 ? .75f + .25f * sinf(t / 1000 * 3 * TAU) : 0;
	}
	draw_him(s, &z);
	z.away = true;
	if (air) {
		const bool flap = (uint32_t)t / 120u & 1;
		const int w = PIXEL_THINGS_CLOCK_LAPWING_FLY_A_W, h = flap ? PIXEL_THINGS_CLOCK_LAPWING_FLY_A_H : PIXEL_THINGS_CLOCK_LAPWING_FLY_B_H;

		thing(s, flap ? PIXEL_THINGS_CLOCK_LAPWING_FLY_A : PIXEL_THINGS_CLOCK_LAPWING_FLY_B, w, h, (int)lroundf(bx) - w / 2, (int)lroundf(gy - up) - 5, left, true, PLAIN, 1);
	} else {
		const int w = PIXEL_THINGS_CLOCK_LAPWING_W, h = PIXEL_THINGS_CLOCK_LAPWING_H;
		const bool walks = t < 2500 || t > 10500;

		thing(s, PIXEL_THINGS_CLOCK_LAPWING, w, h, (int)lroundf(bx) - w / 2, ground(s, (int)bx) - h + 1 - (walks && ((uint32_t)t / 200u & 1)), left, true, PLAIN, 1);
		/* Its cry */
		if (t > 4000 && t < 4400)
			for (int i = 0; i < 3; i++) over(s, (int)bx - 7 - i * 2, (int)gy - 9 - i * 2 + (i == 1), (rgb){ 255, 255, 255 }, .9f);
	}
	return z;
}

typedef struct { const char *const *sit, *const *up, *const *down; int sw, sh, fw, fh_up, fh_down, heavy; } flier;

static const flier TOUCAN = { PIXEL_THINGS_CLOCK_TOUCAN, PIXEL_THINGS_CLOCK_TOUCAN_FLY_A, PIXEL_THINGS_CLOCK_TOUCAN_FLY_B, PIXEL_THINGS_CLOCK_TOUCAN_W, PIXEL_THINGS_CLOCK_TOUCAN_H,
	                      PIXEL_THINGS_CLOCK_TOUCAN_FLY_A_W, PIXEL_THINGS_CLOCK_TOUCAN_FLY_A_H, PIXEL_THINGS_CLOCK_TOUCAN_FLY_B_H, 1 },
	SONGBIRD = { PIXEL_THINGS_CLOCK_SONGBIRD, PIXEL_THINGS_CLOCK_SONGBIRD_FLY_A, PIXEL_THINGS_CLOCK_SONGBIRD_FLY_B, PIXEL_THINGS_CLOCK_SONGBIRD_W, PIXEL_THINGS_CLOCK_SONGBIRD_H,
	             PIXEL_THINGS_CLOCK_SONGBIRD_FLY_A_W, PIXEL_THINGS_CLOCK_SONGBIRD_FLY_A_H, PIXEL_THINGS_CLOCK_SONGBIRD_FLY_B_H, 0 },
	OWL = { PIXEL_THINGS_CLOCK_OWL, PIXEL_THINGS_CLOCK_OWL_FLY_A, PIXEL_THINGS_CLOCK_OWL_FLY_B, PIXEL_THINGS_CLOCK_OWL_W, PIXEL_THINGS_CLOCK_OWL_H,
	        PIXEL_THINGS_CLOCK_OWL_FLY_A_W, PIXEL_THINGS_CLOCK_OWL_FLY_A_H, PIXEL_THINGS_CLOCK_OWL_FLY_B_H, 1 };

static void flier_draw(scene *s, const flier *f, float x, float y, bool air, bool left, float t, uint32_t beat)
{
	if (air) {
		const bool flap = (uint32_t)t / beat & 1;

		thing(s, flap ? f->up : f->down, f->fw, flap ? f->fh_up : f->fh_down, (int)lroundf(x) - f->fw / 2, (int)lroundf(y) - (flap ? f->fh_up : f->fh_down - 2), left, true, PLAIN, 1);
	} else {
		thing(s, f->sit, f->sw, f->sh, (int)lroundf(x) - f->sw / 2, (int)lroundf(y) - f->sh, left, true, PLAIN, 1);
	}
}

/* A note of a song, going up */
static void note(scene *s, int x, int y, float on, rgb c)
{
	if (on <= 0) return;
	for (int d = 0; d < 5; d++) over(s, x + 1, y - d, c, on);
	over(s, x, y, c, on);
	over(s, x, y + 1, c, on);
	over(s, x + 1, y + 1, c, on);
	over(s, x + 2, y - 4, c, on);
	over(s, x + 3, y - 3, c, on);
}

/* A bird comes to sit on the time, which gives under it: a toucan in Maringa, a small bird that sings
 * in the valley. It tries the next digit, and goes. */
static him perch(scene *s, float t)
{
	him z = awake(s);
	const flier *f = s->now->south ? &TOUCAN : &SONGBIRD;
	const float a = (float)clockscene_digit_x(s, 4), b = (float)clockscene_digit_x(s, 3), top = (float)clockscene_digit_y(s);
	float x, y;
	bool air = false, left = true;

	z.p.shut = false;
	z.p.ear = t > 900 && t < 2600 ? .7f : 0;
	z.p.pitch = t > 1500 && t < 12400 ? .8f : 0;
	z.p.wag = t > 2600 && t < 12600;
	z.p.pant = 0;
	/* He barks at it, twice */
	z.up = hop(t, 4000, 4350, 4) + hop(t, 7300, 7650, 4);
	z.p.air = z.up > 0;
	z.p.yawn = z.up > 0 ? .6f : 0;
	if (t < 2600) {
		const float k = ease(t, 0, 2600);

		air = true;
		x = (float)s->w + 14 + (a - (float)s->w - 14) * k;
		y = top + 12 - 12 * k - 14 * 4 * k * (1 - k) * .5f;
	} else if (t < 5600) {
		x = a;
		y = top + (float)(f->heavy ? 1 : 0) + (t < 2800 ? 1 : 0);
		left = !(t > 4500 && t < 5300);
		s->lift[4] = -(f->heavy + (t < 2800));
	} else if (t < 6100) {           /* over to the next */
		const float k = span(t, 5600, 6100);

		air = true;
		x = a + (b - a) * k;
		y = top - 7 * 4 * k * (1 - k);
		s->lift[4] = (int)lroundf(hop(t, 5600, 5900, 1));
	} else if (t < 9800) {
		x = b;
		y = top + (float)(f->heavy ? 1 : 0) + (t < 6300 ? 1 : 0) - (f->heavy && t > 8000 && t < 9200 ? (float)((uint32_t)t / 150u & 1) : 0);
		left = !(t > 6900 && t < 7800);
		s->lift[3] = -(f->heavy + (t < 6300));
		/* The small one sings */
		if (!f->heavy)
			for (int i = 0; i < 3; i++) {
				const float from = 6800 + 650 * (float)i, k = span(t, from, from + 2200);

				note(s, (int)b - 8 - (int)(k * 12) + (int)lroundf(2 * sinf(k * 9 + (float)i)), (int)top - 10 - (int)(k * 0) + i * 3 - (int)(k * 3), k <= 0 || k >= 1 ? 0 : k > .7f ? (1 - k) / .3f : 1,
				     lit((rgb){ 255, 255, 255 }, s->light));
			}
	} else {
		const float k = span(t, 9800, 12600);

		air = true;
		x = b + (-20 - b) * k * k;
		y = top - 4 * k + 30 * k * k;
		s->lift[3] = (int)lroundf(hop(t, 9800, 10100, 1));
	}
	if (t < 12600) flier_draw(s, f, x, y, air, left, t, 130);
	return z;
}

/* The valley: a fox hunts in the grass, and has time for a bow */
static him fox(scene *s, float t)
{
	him z = awake(s);
	const float hx = (float)home_x(s), post = hx + 62;
	const int w = PIXEL_THINGS_CLOCK_FOX_A_W, h = PIXEL_THINGS_CLOCK_FOX_A_H;
	const bool step = (uint32_t)t / 170u & 1;
	float x = post, up = 0;
	int dive = 0, shake = 0;
	bool left = true, leap = false, walk = false;

	z.p.shut = false;
	z.p.ear = t > 1500 && t < 3200 ? .8f : 0;
	z.p.wag = t > 4200 && t < 15000;
	z.p.bow = hop(t, 8300, 9900, 1);
	if (t < 3500) {
		x = (float)s->w + 16 + (post + 14 - (float)s->w - 16) * span(t, 0, 3500);
		walk = true;
	} else if (t < 5200) {           /* it hears something under the grass */
		x = post + 14;
	} else if (t < 6100) {           /* up, and down on it nose first */
		const float k = span(t, 5200, 6100);

		leap = true;
		x = post + 14 - 14 * k;
		up = 15 * 4 * k * (1 - k) + 3;
	} else if (t < 7000) {
		dive = 3;
		/* Grass flies */
		for (int i = 0; i < 6; i++) {
			const float k = fmodf((t - 6100) / 450 + (float)i / 6, 1);

			over(s, (int)post - 9 - (int)(k * 9 * (i & 1 ? 1 : -.6f)), ground(s, (int)post - 9) - 2 - (int)(4 * k * (1 - k) * 10), mix(s->grass, s->light, .3f), 1);
		}
	} else if (t < 7700) {           /* nothing. A shake of its head */
		shake = (uint32_t)t / 90u & 1;
	} else if (t < 10600) {          /* him, and a bow back */
		up = hop(t, 9300, 9700, 4) + hop(t, 9800, 10200, 4);
	} else {
		x = post + ((float)s->w + 18 - post) * ease(t, 10600, 16200);
		left = false;
		walk = true;
	}
	thing(s, leap ? PIXEL_THINGS_CLOCK_FOX_LEAP : walk && step ? PIXEL_THINGS_CLOCK_FOX_B : PIXEL_THINGS_CLOCK_FOX_A, leap ? PIXEL_THINGS_CLOCK_FOX_LEAP_W : w, leap ? PIXEL_THINGS_CLOCK_FOX_LEAP_H : h,
	      (int)lroundf(x) - w / 2 + shake, ground(s, (int)x) - (leap ? PIXEL_THINGS_CLOCK_FOX_LEAP_H : h) + 1 - (int)lroundf(up) + dive, left, true, PLAIN, 1);
	return z;
}

/* The valley in autumn: a heap of leaves, which is for jumping into */
static him leafpile(scene *s, float t)
{
	him z = awake(s);
	const int hx = home_x(s), px = hx + 46, gy = ground(s, px);
	const float a = ease(t, 0, 600) * (1 - ease(t, 11000, 12000)), flat = 1 + .75f * ease(t, 2950, 3200) * (1 - ease(t, 3900, 4600)) - .3f * ease(t, 7000, 7700);
	static const rgb LEAF[4] = { { PIXEL_CLOCK_INK_LEAF_1 }, { PIXEL_CLOCK_INK_LEAF_2 }, { PIXEL_CLOCK_INK_LEAF_3 }, { PIXEL_CLOCK_INK_LEAF_4 } };

	z.p.shut = false;
	if (t < 1500) {
		z.p.bow = hop(t, 700, 1500, 1);
		z.p.wag = 1;
	} else if (t < 2300) {
		z.dx = ease(t, 1500, 2300) * 22;
		run(&z, z.dx);
	} else if (t < 3050) {           /* in: one arc, up and then down into it */
		const float k = span(t, 2300, 3050);

		z.dx = 22 + k * 22;
		z.up = 17 * 4 * k * (1 - k);
		z.p.air = k < .8f;
		z.p.pitch = -.4f * (1 - ease(k, .7f, 1));
		z.p.duck = ease(k, .72f, 1);
		z.p.ear = .6f;
	} else if (t < 7000) {           /* under, then his head out */
		z.dx = 44;
		z.p.duck = 1;
		z.up = 0;
		z.p.wag = 1;
		z.p.pant = t > 4700 ? .75f + .25f * sinf(t / 1000 * 3 * TAU) : 0;
		z.p.pitch = t > 4500 ? .3f : 0;
	} else if (t < 8000) {
		z.dx = 44;
		z.p.duck = 1 - ease(t, 7000, 7700);
		z.p.squash = t > 7700 && t < 7850 ? .92f : 1;
	} else {
		z.dx = 44 * (1 - ease(t, 8200, 10400));
		z.left = t > 8000 && t < 10600;
		if (t > 8200 && t < 10400) {
			z.p.gait = ZY_BODY_WALK;
			z.p.phase = (44 - z.dx) / ZY_WALK_CELLS * 2;
		}
		z.p.wag = t > 10600;
	}
	draw_him(s, &z);
	z.away = true;
	/* The heap, over his legs while he is in it */
	for (int x = -15; x <= 15; x++) {
		const int high = (int)((12 - (float)(x * x) / 19) * flat + part((uint32_t)(x + 20), 701) * 1.8f);

		for (int y = 0; y < high; y++) over(s, px + x, gy - y, lit(LEAF[roll((uint32_t)(x + 20) * 31u + (uint32_t)y, 702) % 4], s->light), a);
	}
	/* What he sends up */
	for (int i = 0; i < 18; i++) {
		const float k = span(t, 2900, 5350 + 60 * (float)i), ang = part((uint32_t)i, 703) * TAU / 2;

		if (k <= 0 || k >= 1) continue;
		over(s, px + (int)lroundf(cosf(ang) * (4 + 20 * k) + 3 * sinf(k * 14 + (float)i)), gy - 4 - (int)lroundf(sinf(ang) * 34 * 4 * k * (1 - k) * (.5f + .5f * part((uint32_t)i, 704))),
		     lit(LEAF[i % 4], s->light), k > .8f ? (1 - k) / .2f : 1);
	}
	return z;
}

/* The valley in winter: snowflakes, on his tongue */
static him snowcatch(scene *s, float t)
{
	static const float AT[3] = { 2600, 5000, 7400 };
	him z = awake(s);
	const float hx = (float)home_x(s), gy = (float)ground(s, (int)hx), nose = hx + 20;

	z.p.shut = false;
	z.p.pitch = ease(t, 400, 1000) * (1 - ease(t, 8300, 8900)) * .9f;
	z.p.pant = t > 900 && t < 8400 ? 1 : 0;
	z.p.wag = 1;
	for (int i = 0; i < 3; i++) z.up += hop(t, AT[i] - 300, AT[i] + 300, 8 + 2 * (float)i);
	z.p.air = z.up > 0;
	/* Cold: a shiver */
	if (t > 8900 && t < 9900) z.p.rock = .05f * sinf(t / 45), z.p.ear = .7f, z.p.pant = 0, z.p.wag = 0;
	draw_him(s, &z);
	z.away = true;
	for (int i = 0; i < 3; i++) {
		/* A large flake, slowly down to where his tongue will be */
		const float k = span(t, AT[i] - 2400, AT[i]);
		const int x = (int)lroundf(nose + 3 * sinf(k * 9 + (float)i * 2) * (1 - k)), y = (int)lroundf(gy - 31 - (float)i * 2 - (1 - k) * 48);

		if (k > 0 && k < 1) {
			over(s, x, y, (rgb){ 255, 255, 255 }, 1);
			for (int j = 0; j < 4; j++) over(s, x + (j == 0) - (j == 1), y + (j == 2) - (j == 3), (rgb){ 255, 255, 255 }, .75f);
		} else if (t >= AT[i] && t < AT[i] + 260) {
			spark(s, (int)nose, (int)gy - 31 - i * 2, INK(ICE), 1 - (t - AT[i]) / 260);
		}
	}
	return z;
}

/* ---- by night ---------------------------------------------------------------------------- */

/* Up in his sleep, a walk, and back to bed: he will not remember */
static him sleepwalk(scene *s, float t)
{
	him z = sleeping(s);
	const float far = fminf(44, (float)s->w * .28f);

	if (t < 300 || t > 15000) return z;
	z.asleep = false;
	z.zzz = true;
	z.p.curled = false;
	z.p.shut = true;
	z.p.breath = 0;
	z.p.duck = 1 - ease(t, 300, 1400) + ease(t, 13600, 14700);
	z.p.sleep = 1 - ease(t, 300, 1000) + ease(t, 14200, 15000);
	z.p.pitch = -.25f;
	if (t > 1500 && t < 6500) {
		z.dx = ease(t, 1500, 6500) * far;
		z.p.gait = ZY_BODY_WALK;
		z.p.phase = z.dx / ZY_WALK_CELLS * 2;
	} else if (t >= 6500 && t < 8000) {
		z.dx = far;
		z.p.yawn = hop(t, 6700, 7800, 1);
		z.p.pitch = -.25f + .6f * hop(t, 6700, 7800, 1);
	} else if (t >= 8000 && t < 13000) {
		z.dx = far * (1 - ease(t, 8000, 13000));
		z.left = true;
		z.p.gait = ZY_BODY_WALK;
		z.p.phase = (far - z.dx) / ZY_WALK_CELLS * 2;
	} else if (t >= 13000) {
		z.left = t < 13400;
	}
	return z;
}

/* Where the snake of stars is after `n` steps: a way of right angles across the sky, in cells of three */
static void snake_at(const scene *s, int n, int *x, int *y)
{
	const int cols = s->w * 84 / 100 / 3, c1 = cols * 22 / 100, c2 = cols / 2, c3 = cols * 78 / 100;
	const int leg[7][3] = { { 1, 0, c1 + 2 }, { 0, -1, 3 }, { 1, 0, c2 - c1 }, { 0, 1, 4 }, { 1, 0, c3 - c2 }, { 0, -1, 3 }, { 1, 0, cols - c3 + 12 } };
	int gx = -2, gy = 5;

	for (int i = 0; i < 7 && n > 0; i++) {
		const int go = n < leg[i][2] ? n : leg[i][2];

		gx += leg[i][0] * go;
		gy += leg[i][1] * go;
		n -= go;
	}
	*x = s->w * 8 / 100 + gx * 3;
	*y = clockscene_digit_y(s) + DIGITS_H + 7 + gy * 3;
}

/* A snake made of light goes across the sky for three bright stars, a cell longer for each */
static him starsnake(scene *s, float t)
{
	him z = sleeping(s);
	const int cols = s->w * 84 / 100 / 3, c1 = cols * 22 / 100, c2 = cols / 2, c3 = cols * 78 / 100;
	const int food[3] = { c1 + 2 + 3, c1 + 2 + 3 + (c2 - c1) + 4, c1 + 2 + 3 + (c2 - c1) + 4 + (c3 - c2) + 3 };
	const int head = (int)((t - 1200) / 105), all = cols + 12 + 12;
	int len = 5;

	z.p.wag = t > 3000 && t < 9000 && (uint32_t)t / 1500u % 2u;
	for (int i = 0; i < 3; i++) {
		int x, y;

		snake_at(s, food[i], &x, &y);
		if (head >= food[i]) {
			const float k = ((t - 1200) - (float)food[i] * 105) / 300;

			len++;
			if (k < 1)
				for (int j = 0; j < 8; j++) over(s, x + (int)lroundf(cosf((float)j * TAU / 8) * (2 + 5 * k)), y + (int)lroundf(sinf((float)j * TAU / 8) * (2 + 5 * k)), INK(SPARK), 1 - k);
		} else {
			const float a = ease(t, 0, 900) * (.7f + .3f * sinf(t / 180 + (float)i));

			put(s, x, y, mix(at(s, x, y), INK(SPARK), a));
			put(s, x + 1, y, mix(at(s, x + 1, y), INK(SPARK), a));
			put(s, x, y + 1, mix(at(s, x, y + 1), INK(SPARK), a));
			put(s, x + 1, y + 1, mix(at(s, x + 1, y + 1), INK(SPARK), a));
			spark(s, x, y - 2, INK(SPARK), a * .5f);
		}
	}
	if (t < 1200 || head - len > all) return z;
	for (int i = len - 1; i >= 0; i--) {
		int x, y;

		if (head - i < 0) continue;
		snake_at(s, head - i, &x, &y);
		for (int j = 0; j < 4; j++) over(s, x + (j & 1), y + (j >> 1), i ? INK(LIME) : INK(LIME_LIGHT), i ? 1 - .5f * (float)i / (float)len : 1);
	}
	return z;
}

/* The meadow's fireflies leave what they were doing and draw him a bone in the air */
#define FLIES 16
static him firebone(scene *s, float t)
{
	static const signed char BONE[FLIES][2] = { { -10, -4 }, { -12, -2 }, { -10, 0 }, { -12, 2 }, { -10, 4 }, { -5, -1 }, { 0, -1 }, { 5, -1 }, { -5, 1 }, { 0, 1 }, { 5, 1 },
	                                            { 10, -4 }, { 12, -2 }, { 10, 0 }, { 12, 2 }, { 10, 4 } };
	him z = sleeping(s);
	const int cx = home_x(s) + 36, cy = ground(s, home_x(s)) - 36;
	const float in = ease(t, 500, 3600), out = ease(t, 9600, 13000), hold = in * (1 - out);
	scene was = *s;

	was.ms = s->ms - (uint32_t)t;
	z.p.wag = t > 4000 && t < 9500;
	for (int i = 0; i < FLIES; i++) {
		float glow, sx, sy, ex, ey;
		int x, y;

		if (i < FIREFLIES) {
			/* The meadow's own: from where each was, and back to where it would be by now */
			clockplace_firefly(&was, i, &x, &y, &glow);
			sx = (float)x, sy = (float)y;
			clockplace_firefly(s, i, &x, &y, &glow);
			ex = (float)x, ey = (float)y;
			glow = glow < 0 ? 0 : glow;
		} else {
			/* The rest come in from the sides */
			sx = i & 1 ? -6 : (float)s->w + 6, sy = (float)cy + 20 - (float)(i * 5 % 17);
			ex = i & 1 ? (float)s->w + 6 : -6, ey = sy + 8;
			glow = 1;
		}
		{
			const float k = in * (1 - out), wob = 1.5f * (1 - hold * .6f);
			const float bx = (float)(cx + BONE[i][0]) + wob * sinf(t / 400 + (float)i * 1.3f), by = (float)(cy + BONE[i][1]) + wob * cosf(t / 470 + (float)i);
			const float fx = out > 0 ? bx + (ex - bx) * out : sx + (bx - sx) * in, fy = out > 0 ? by + (ey - by) * out : sy + (by - sy) * in;
			/* Together they glow as one */
			const float a = glow + (.65f + .35f * sinf(t / 320) - glow) * k;

			if (a <= 0) continue;
			over(s, (int)lroundf(fx), (int)lroundf(fy), INK(FIREFLY), a);
			for (int j = 0; j < 4; j++) over(s, (int)lroundf(fx) + (j == 0) - (j == 1), (int)lroundf(fy) + (j == 2) - (j == 3), INK(LIME), a * .3f);
		}
	}
	return z;
}

/* An owl on the time: it calls, he sleeps, it goes low over him and away */
static him owl(scene *s, float t)
{
	him z = sleeping(s);
	const float a = (float)clockscene_digit_x(s, 1), top = (float)clockscene_digit_y(s), hx = (float)home_x(s), gy = (float)ground(s, (int)hx);
	float x, y;
	bool air = false;

	if (t < 2800) {
		const float k = ease(t, 0, 2800);

		air = true;
		x = -14 + (a + 14) * k;
		y = top + 26 - 26 * k - 10 * 4 * k * (1 - k);
	} else if (t < 9600) {
		x = a;
		y = top + 1 + (t < 3000);
		s->lift[1] = -(1 + (t < 3000));
		/* Its call, three times */
		for (int i = 0; i < 3; i++) {
			const float k = span(t, 4200 + 1500 * (float)i, 5400 + 1500 * (float)i);
			const int r = 2 + (int)(k * 5);

			if (k <= 0 || k >= 1) continue;
			for (int j = -r; j <= r; j++) over(s, (int)a + 9 + r + (j * j) / (r + 1) - r, (int)top - 6 + j, INK(NOTE), (1 - k) * .8f);
		}
	} else {
		const float k = span(t, 9600, 13200);

		air = true;
		s->lift[1] = (int)lroundf(hop(t, 9600, 9900, 1));
		/* Down over where he lies, and out */
		x = a + ((float)s->w + 16 - a) * k;
		y = top + (gy - 30 - top) * (4 * k * (1 - k)) * 1.1f - 8 * k * k;
		(void)hx;
	}
	/* He stirs as it passes */
	z.p.wag = t > 10400 && t < 12000;
	if (t < 13200) flier_draw(s, &OWL, x, y, air, t < 2800 ? false : t > 6000 && t < 7200, t, 200);
	return z;
}

/* ---- a minute of its own ------------------------------------------------------------------- */

/* The digits in a row, 12:34: a wave goes along them twice */
static him wave(scene *s, float t)
{
	him z = s->night ? sleeping(s) : awake(s);

	for (int i = 0; i < 5; i++) s->lift[i] = (int)lroundf(hop(t, 300 + 170 * (float)i, 800 + 170 * (float)i, 5) + hop(t, 2400 + 170 * (float)i, 2900 + 170 * (float)i, 5));
	if (!s->night) {
		z.p.shut = false;
		z.p.pitch = t < 5000 ? .8f : 0;
		z.p.wag = 1;
		z.up = hop(t, 900, 1250, 4) + hop(t, 3000, 3350, 4);
		z.p.air = z.up > 0;
		z.p.yawn = z.up > 0 ? .6f : 0;
	}
	return z;
}

/* All the digits the same, 11:11: a light runs over them, and a star falls for a wish */
static him wish(scene *s, float t)
{
	him z = s->night ? sleeping(s) : awake(s);
	const int x0 = clockscene_digit_x(s, 1) - 40, x1 = clockscene_digit_x(s, 4) + 30;

	if (t > 400 && t < 1900) s->glint = (float)x0 + (float)(x1 - x0 + 30) * span(t, 400, 1900);
	if (t > 2600 && t < 4100) s->glint = (float)x0 + (float)(x1 - x0 + 30) * span(t, 2600, 4100);
	if (s->stars > .4f && t > 4200 && t < 5600) {
		const float k = span(t, 4200, 5600);
		const int hx = (int)((float)s->w * (.1f + .8f * k)), hy = clockscene_digit_y(s) + DIGITS_H + 6 + (int)(k * 16);

		for (int i = 0; i < 22; i++) over(s, hx - i, hy - i / 5, i < 3 ? (rgb){ 255, 255, 255 } : (rgb){ 200, 220, 255 }, (1 - (float)i / 22) * (k > .8f ? (1 - k) / .2f : 1));
		spark(s, hx, hy, INK(SPARK), k > .8f ? (1 - k) / .2f : 1);
	}
	if (!s->night) {
		z.p.shut = t > 4300 && t < 6200;
		z.p.pitch = t < 6500 ? .8f : 0;
		z.p.wag = 1;
		z.p.pant = 0;
	}
	return z;
}

/* ---- a day of its own ------------------------------------------------------------------------ */

/* Easter Sunday: one of the eggs is his to find */
static him egghunt(scene *s, float t)
{
	him z = awake(s);
	const int hx = home_x(s), ex = hx + 54, gy = ground(s, ex);
	const float out = hop(t, 4300, 4900, 12), a = t < 4300 ? 0 : 1 - ease(t, 11000, 11800);

	z.p.shut = false;
	z.p.pant = 0;
	if (t < 3300) {                  /* his nose to the ground, all the way there */
		z.dx = ease(t, 500, 3300) * 32;
		z.p.pitch = -.9f;
		z.p.gait = t > 500 ? ZY_BODY_WALK : ZY_BODY_STAND;
		z.p.phase = z.dx / ZY_WALK_CELLS * 2;
		z.p.wag = t > 2400;
	} else if (t < 4400) {
		z.dx = 32;
		z.p.bow = hop(t, 3300, 4400, 1);
		z.p.pitch = -.9f;
		z.p.wag = 1;
	} else if (t < 8200) {
		z.dx = 32;
		z.p.wag = 1;
		z.up = hop(t, 5200, 5600, 6) + hop(t, 5700, 6100, 6);
		z.p.air = z.up > 0;
		z.p.pant = t > 6200 ? .75f + .25f * sinf(t / 1000 * 3 * TAU) : 0;
	} else {
		z.dx = 32 * (1 - ease(t, 8300, 10400));
		z.left = t < 10600;
		if (t > 8300 && t < 10400) {
			z.p.gait = ZY_BODY_WALK;
			z.p.phase = (32 - z.dx) / ZY_WALK_CELLS * 2;
		}
		z.p.wag = 1;
	}
	draw_him(s, &z);
	z.away = true;
	/* The egg, out of the grass: lime with a white band */
	if (a > 0) {
		const int y = gy - 1 - (int)lroundf(out);

		thing(s, PIXEL_THINGS_CLOCK_EGG, PIXEL_THINGS_CLOCK_EGG_W, PIXEL_THINGS_CLOCK_EGG_H, ex - 2, y - 4, false, false, PLAIN, a);
		spark(s, ex - 4, y - 5, INK(SPARK), t < 5400 ? 1 - span(t, 4400, 5400) : 0);
		spark(s, ex + 4, y - 2, INK(SPARK), t < 5600 ? 1 - span(t, 4600, 5600) : 0);
	}
	return z;
}

/* The last night of October in Maringa: a whirl of dust with a red cap on it crosses the lawn, and turns
 * him round on its way. Whose cap that is, every child in Brazil knows. */
static him whirl(scene *s, float t)
{
	him z = s->night ? sleeping(s) : awake(s);
	const float hx = (float)home_x(s), x = (float)s->w + 14 - ((float)s->w + 40) * span(t, 0, 11500), near = 1 - fminf(1, fabsf(x - hx) / 16);
	const int gy = ground(s, (int)x);
	const rgb dust = lit(INK(DUST), s->light);

	if (!s->night) {
		z.p.shut = false;
		z.p.ear = near > 0 ? 1 : t < 3000 ? .6f : 0;
		if (near > .2f) {
			z.left = (uint32_t)t / 140u & 1;
			z.up = 2 * near;
		}
		/* And after it has gone, his head still goes round */
		if (near <= .2f && x < hx) {
			const float k = 1 - span(t, 6200, 9000);

			z.p.rock = .07f * k * sinf(t / 240);
			z.p.pant = 0;
		}
	}
	draw_him(s, &z);
	z.away = true;
	/* A funnel of dust, its bands going round it */
	for (int r = 0; r < 20; r++) {
		const float half = 1.5f + (float)r * .44f, lean = 1.5f * sinf(t / 300 + (float)r * .3f);

		for (int k = -(int)half; k <= (int)half; k++) {
			const float turn = fmodf((float)k / (half + .5f) * 2 + (float)r * .55f + t / 110, 4);
			const int cx = (int)lroundf(x + lean) + k;

			if (turn < 1.5f) over(s, cx, gy - r, mix(dust, s->light, .22f), .9f);
			else if (turn < 2.4f) over(s, cx, gy - r, dust, .55f);
			else if ((cx + r) & 1) over(s, cx, gy - r, mix(dust, (rgb){ 0, 0, 0 }, .2f), .3f);
		}
	}
	/* Leaves in it */
	for (int i = 0; i < 5; i++) {
		const float ph = t / 130 + (float)i * 1.3f, r = 4 + (float)i * 3;

		over(s, (int)lroundf(x + (2 + r * .45f) * sinf(ph)), gy - (int)r - 1, lit(i & 1 ? INK(LEAF_GREEN) : INK(LEAF_1), s->light), 1);
	}
	/* The cap, riding it */
	thing(s, PIXEL_THINGS_CLOCK_CAP, PIXEL_THINGS_CLOCK_CAP_W, PIXEL_THINGS_CLOCK_CAP_H, (int)lroundf(x + 1.5f * sinf(t / 300 + 6)) - 2, gy - 25 - (int)lroundf(sinf(t / 260)), false, false, PLAIN, 1);
	return z;
}

/* ---- which one, and when ----------------------------------------------------------------------- */

enum { BY_DAY = 1, BY_NIGHT = 2, NORTH = 1, SOUTH = 2 };

/* `fair` needs a sky with no rain in it; `season` is a bit a season it is for, 0 for all; `day` the day it
 * is for; `own` 1 for one that a minute of its own asks for, never the turn */
/* ---- his friend comes to see him ---------------------------------------------------------------
 *
 * Shurastey, a golden retriever who travels: his white Fusca drives in from the right and stops, he comes
 * down from its roof, the two have their time, up he goes, and it takes him on to the left, behind Zyper.
 * No word of it is on the picture, and nobody is seen in the car. His cells are src/clockfriend.h's. */
#include "clockfriend.h"

typedef struct {
	float x, up;       /* his middle, and his paws over the ground */
	int f;             /* his frame */
	bool left;
	bool top;          /* on his car's roof */
	float car, gone;   /* his car's middle, and how far it has come */
	float lamp;        /* its lamp: on by night while it goes, 0 to 1 */
} guest;

#define GUEST_IN 4200.0f    /* his car comes, and he is down */
#define GUEST_OUT 5200.0f   /* he is up, and it goes */

static float guest_park(const scene *s) { return (float)home_x(s) + 84; }
static float guest_spot(const scene *s) { return (float)home_x(s) + 51; }
static int guest_wag(int base, const scene *s, uint32_t every) { return base + (int)(s->ms / every % 8u); }
static int inside(const scene *s, float x) { return x < 0 ? 0 : x >= (float)s->w ? s->w - 1 : (int)x; }

/* On the roof tent: by day he sits, his ears in the wind as it goes; by night he lies there. One way of
 * sitting for the whole ride, so he never changes it between two pictures. */
static void guest_seat(guest *g, bool going, const scene *s)
{
	g->top = true;
	g->x = g->car - FRIEND_ROOF_X;
	g->up = FRIEND_ROOF_UP;
	g->f = s->night ? guest_wag(FRIEND_LIE0, s, 110) : going ? FRIEND_RIDE0 + (int)(s->ms / 120u % 4u) : guest_wag(FRIEND_WATCH0, s, 110);
}

static guest guest_come(const scene *s, float t)
{
	const float park = guest_park(s), from = (float)s->w + 58, k = span(t, 0, 2600), spot = guest_spot(s);
	guest g = { .left = true };

	g.car = park + (from - park) * (1 - k) * (1 - k);
	g.gone = from - g.car;
	/* Its light comes up as it comes, and goes out once it stands */
	g.lamp = s->night ? ease(t, 0, 500) * (1 - ease(t, 2600, 3000)) : 0;
	guest_seat(&g, k < 1, s);
	if (t >= 3100) {
		const float j = span(t, 3100, 3950), x0 = g.x, up0 = g.up;

		g.top = false;
		g.x = x0 + (spot - x0) * j;
		g.up = up0 * (1 - j) * (1 - j) + 4 * j * (1 - j) * 9;
		g.f = j < .25f ? FRIEND_JUMP0 : j < .7f ? FRIEND_JUMP1 : j < 1 ? FRIEND_JUMP2 : t < 4120 ? FRIEND_SQUASH : guest_wag(FRIEND_STAND0, s, 90);
	}
	return g;
}

static guest guest_go(const scene *s, float u)
{
	const float park = guest_park(s), spot = guest_spot(s), k = span(u, 1900, 4500);
	guest g = { .left = u < 350, .x = spot, .f = guest_wag(FRIEND_STAND0, s, 90) };

	g.car = park - (park + 62) * k * k;
	g.gone = park - g.car;
	g.lamp = s->night ? ease(u, 1500, 1900) : 0;
	if (u >= 350) {
		const float j = span(u, 350, 1250);
		guest seat = g;

		guest_seat(&seat, k > 0, s);
		g.x = spot + (seat.x - spot) * j;
		g.up = seat.up * j + 4 * j * (1 - j) * 7;
		g.f = j < .5f ? FRIEND_JUMP0 : FRIEND_JUMP1;
		if (j >= 1) {
			g = seat;
			/* Past Zyper, he looks back at him */
			g.left = g.x >= (float)home_x(s) - 4;
			if (!g.left) g.f = guest_wag(s->night ? FRIEND_LIE0 : FRIEND_WATCH0, s, 90);
		}
	}
	return g;
}

/* As he is between the scenes of his own day: before his car, lying; at sunset he sits and looks at it; at
 * night he sleeps there, by Zyper */
static guest guest_stays(const scene *s)
{
	const uint32_t beat = s->ms % 17000u;
	guest g = { .left = true, .x = guest_spot(s), .car = guest_park(s) };

	if (asleep_now(s)) {
		g.f = s->ms / 1300u & 1 ? FRIEND_SLEEP1 : FRIEND_SLEEP0;
	} else if (s->hour >= 17 && s->hour < 18.5f) {
		g.left = false;
		g.x += 6;
		g.f = guest_wag(FRIEND_WATCH0, s, 160);
	} else {
		g.f = beat < 5000 ? guest_wag(FRIEND_LIE0, s, 110) : beat > 9000 && beat < 13500 ? FRIEND_DOWN : FRIEND_LIEQUIET;
	}
	return g;
}

/* One of the visit's scenes on his own day, when he is there already: it takes him from how he lay, and
 * gives him back so. `t` and `len` are the scene's own. */
static void guest_from_stay(guest *g, const scene *s, float t, float len)
{
	if (t < 250 || t >= len - 250) *g = guest_stays(s);
	else if (t < 550 || t >= len - 550) g->f = FRIEND_BOW0;
}

static void guest_draw(scene *s, const guest *g)
{
	const int cx = (int)lroundf(g->car), gy = ground(s, inside(s, g->car)), x = (int)lroundf(g->x);

	clockfriend_car(s, cx, gy, g->gone, g->lamp);
	clockfriend_him(s, g->f, x, (g->top ? gy : ground(s, inside(s, g->x))) - (int)lroundf(g->up), g->left, g->top || g->up > 12 ? 0 : .2f);
}

/* Zyper as the car comes: he hears it, looks up at who is on it, and his tail goes */
static void guest_seen(him *z, const guest *g, float t)
{
	z->p.shut = false;
	z->p.ear = t > 300 && t < 1500 ? .7f : 0;
	z->p.wag = t > 900;
	z->p.pitch = g->top ? .5f * ease(t, 2000, 2700) : .5f * (1 - ease(t, 3100, 3900));
}

/* ...and as it goes: he looks after it as it passes behind him, and is as he was */
static void guest_gone(him *z, const guest *g, const scene *s, float u)
{
	/* His head is up at who is on the roof, also once he has turned, and comes down as the car leaves */
	z->p.pitch = .45f * ease(u, 1250, 1700) * (1 - ease(u, 4000, 4600));
	z->left = g->car - FRIEND_ROOF_X < (float)home_x(s) - 4 && u < 4700;
	z->p.wag = u < 4700;
}

/* What their paws throw up as they run in the valley: snow in winter, leaves in autumn */
static void guest_kick(scene *s, float x, bool left, float t)
{
	const rgb leaf[4] = { INK(LEAF_1), INK(LEAF_2), INK(LEAF_3), INK(LEAF_4) };
	const bool snow = s->season == SEASON_WINTER;

	if (s->now->south || !(snow || s->season == SEASON_AUTUMN)) return;
	for (int i = 0; i < 5; i++) {
		const float k = fmodf(t / 300 + (float)i / 5, 1);
		const int px = (int)lroundf(x + (left ? 1 : -1) * (9 + 13 * k)), py = ground(s, inside(s, (float)px)) - 1 - (int)(4 * k * (1 - k) * (5 + (float)(i & 1) * 3));

		over(s, px, py, snow ? INK(WHITE) : leaf[i & 3], 1 - k);
		if (snow) over(s, px + 1, py, INK(SNOW), (1 - k) * .7f);
	}
}

/* They play. With `stay` he is there already and stays (his own day): the same, without the car's coming
 * and going. */
static him friend_play(scene *s, float t0, bool stay)
{
	him z = awake(s);
	const float hx = (float)home_x(s), spot = guest_spot(s), zout = (float)s->w - hx + 30, zin = -hx - 30, gout = (float)s->w + 40, gin = -40;
	const float go = 15600, t = stay ? t0 + GUEST_IN : t0;
	guest g = t < GUEST_IN ? guest_come(s, t) : t >= go ? guest_go(s, t - go) : (guest){ .left = true, .x = spot, .car = guest_park(s), .f = guest_wag(FRIEND_STAND0, s, 90) };

	if (!stay) guest_seen(&z, &g, t);
	z.p.shut = false;
	z.p.wag = stay ? t0 > 300 : z.p.wag;
	z.p.pant = 1;
	if (t >= GUEST_IN && t < 6700) {
		/* A bow, a bow back, and two hops: yes */
		z.p.bow = hop(t, 4400, 5800, 1);
		z.up = hop(t, 5900, 6250, 4) + hop(t, 6300, 6650, 4);
		z.p.air = z.up > 0;
		if (t > 4800 && t < 6200) g.f = guest_wag(FRIEND_BOW0, s, 70);
	} else if (t >= 6700 && t < 14100) {
		float gone;
		bool run_g = true, run_z = true;

		/* Off to the right, him first, and in again from the left; then the other way, Zyper first */
		if (t < 8700) g.x = spot + (gout - spot) * span(t, 6700, 8100), g.left = false;
		else if (t < 11100) g.x = gin + (spot - gin) * (1 - powf(1 - span(t, 8700, 10500), 2)), g.left = t >= 10500, run_g = t < 10500;
		else if (t < 12700) g.x = spot + (gin - spot) * span(t, 11100, 12200);
		else g.x = gout + (spot - gout) * (1 - powf(1 - span(t, 12700, 14050), 2)), run_g = t < 14050;
		gone = fabsf(g.x - spot) + (t >= 8700 && t < 11100 ? 400 : 0);
		if (run_g) {
			g.f = FRIEND_RUN0 + (int)(gone / 34 * 12) % 12;
			guest_kick(s, g.x, g.left, t);
		}
		if (t < 7000) run_z = false;
		else if (t < 9000) z.dx = zout * span(t, 7000, 8500);
		else if (t < 10900) z.dx = zin * powf(1 - span(t, 9000, 10700), 2), run_z = t < 10700;
		else if (t < 12400) z.dx = zin * span(t, 10900, 11700), z.left = true;
		else z.dx = zout * powf(1 - span(t, 12400, 14000), 2), z.left = t < 14000, run_z = t < 14000;
		if (run_z) {
			run(&z, z.dx);
			guest_kick(s, hx + z.dx, z.left, t + 130);
		}
	} else if (t >= 14100 && t < go) {
		/* Out of breath, nose to nose */
		const float in = ease(t, 14200, 14700) * (1 - ease(t, 15200, 15600));

		g.x = spot - 4 * in;
		g.f = guest_wag(in > .5f ? FRIEND_NEAR0 : FRIEND_PANT0, s, 80);
		z.p.pant = .75f + .25f * sinf(t / 1000 * 3 * TAU);
		z.p.pitch = .12f * in;
	}
	if (t >= go) guest_gone(&z, &g, s, t - go);
	if (stay) guest_from_stay(&g, s, t0, go - GUEST_IN);
	guest_draw(s, &g);
	return z;
}

static him friendplay(scene *s, float t) { return friend_play(s, t, false); }
static him hisdayplay(scene *s, float t) { return friend_play(s, t, true); }

/* They lie down together, nose to nose, before his car */
static him friend_rest(scene *s, float t0, bool stay)
{
	him z = awake(s);
	const float hx = (float)home_x(s), spot = guest_spot(s), go = 16000, t = stay ? t0 + GUEST_IN : t0;
	guest g = t < GUEST_IN ? guest_come(s, t) : t >= go ? guest_go(s, t - go) : (guest){ .left = true, .x = spot, .car = guest_park(s), .f = guest_wag(FRIEND_STAND0, s, 90) };
	const bool valley = !s->now->south, flies = s->season != SEASON_WINTER && s->season != SEASON_AUTUMN && !s->night;

	if (!stay) guest_seen(&z, &g, t);
	if (t >= GUEST_IN && t < go) {
		g.x = spot - 3 * ease(t, 4300, 4800);
		g.f = t < 5600 ? guest_wag(FRIEND_NEAR0, s, 80) : t < 5950 ? FRIEND_BOW0 : t < 8900 ? (t > 7200 ? guest_wag(FRIEND_LIE0, s, 100) : FRIEND_LIE0) : t < 10200 ? FRIEND_DOWN
		    : t < 12900 ? ((uint32_t)t / 1300u & 1 ? FRIEND_SLEEP1 : FRIEND_SLEEP0) : t < 13600 ? FRIEND_DOWN : t < 13800 ? FRIEND_LIEQUIET : t < 14500 ? FRIEND_LIEYAWN : t < 14700 ? FRIEND_LIEQUIET
		    : t < 15000 ? FRIEND_BOW0 : t < 15700 ? guest_wag(FRIEND_BOW0, s, 80) : guest_wag(FRIEND_STAND0, s, 90);
		z.p.shut = false;
		z.p.pant = t < 5400;
		z.p.wag = t < 7400 || t > 14600;
		z.p.duck = ease(t, 5400, 6100) * (1 - ease(t, 14600, 15300));
		z.p.pitch = .3f * ease(t, 6100, 6500) * (1 - ease(t, 8600, 9000)) + .3f * ease(t, 13400, 13900) * (1 - ease(t, 14600, 15000));
		z.p.sleep = ease(t, 8600, 9400) * (1 - ease(t, 13400, 14000));
		/* His stretch is over before the scene is, also on the day it ends here */
		z.p.reach = hop(t, 15000, 15700, 1);
		z.p.yawn = hop(t, 15100, 15650, 1) > .4f ? .8f : 0;
		if (z.p.yawn > 0) z.p.shut = true;
	}
	if (t >= go) guest_gone(&z, &g, s, t - go);
	if (stay) guest_from_stay(&g, s, t0, go - GUEST_IN);
	guest_draw(s, &g);
	draw_him(s, &z);
	z.away = true;
	/* What the season brings while they lie there */
	if (t > 8200 && t < 14400) {
		const float k = span(t, 8200, 10400), off = span(t, 13500, 14400), head = g.x - 22;
		const int gy = ground(s, inside(s, g.x));

		if (valley && s->season == SEASON_AUTUMN) {
			/* A leaf, down onto his head: off it goes as he gets up */
			const int x = (int)lroundf(head + (1 - k) * 12 + 4 * sinf(t / 380) * (1 - k) + off * 9), y = (int)lroundf((float)gy - 14 - (1 - k) * 60 + off * off * 13);

			put(s, x, y, lit(INK(LEAF_1), s->light));
			put(s, x + 1, y, lit(INK(LEAF_3), s->light));
			put(s, x + 1, y - 1, lit(INK(LEAF_1), s->light));
		} else if (valley && s->season == SEASON_WINTER) {
			/* Their breath, each in his turn */
			for (int i = 0; i < 2; i++) {
				const float b = fmodf((t + (float)i * 1100) / 2200, 1), bx = i ? head - 9 - 5 * b : hx + 20 + 5 * b;

				if (b > .5f) continue;
				for (int d = 0; d < 3; d++) over(s, (int)lroundf(bx) + (i ? -d : d), gy - 9 - (int)(b * 8) - (d == 1), INK(WHITE), (.5f - b) * 1.4f);
			}
		} else if (flies) {
			/* A butterfly, down onto his head, and off when he lifts it */
			const int cx = (int)lroundf(head + (1 - k) * 46 + 5 * sinf(t / 600) * (1 - k) - off * off * 60), cy = (int)lroundf((float)gy - 14 - (1 - k) * 30 - 5 * sinf(t / 410) * (1 - k) - off * 40);

			butterfly_at(s, cx, cy, k < 1 || off > 0 ? (uint32_t)t / 110u & 1 : (uint32_t)t / 700u & 1);
		}
	}
	return z;
}

static him friendrest(scene *s, float t) { return friend_rest(s, t, false); }
static him hisdayrest(scene *s, float t) { return friend_rest(s, t, true); }

/* By night: he sniffs at Zyper, lies down by him and sleeps there a while; Zyper sleeps on */
static him friendnight(scene *s, float t)
{
	him z = sleeping(s);
	const float spot = guest_spot(s), go = 13600;
	guest g = t < GUEST_IN ? guest_come(s, t) : t >= go ? guest_go(s, t - go) : (guest){ .left = true, .x = spot + 1, .car = guest_park(s), .f = FRIEND_QUIET };

	if (t >= GUEST_IN && t < go)
		g.f = t < 4900 ? FRIEND_QUIET : t < 6100 ? FRIEND_SNIFF0 + (int)((uint32_t)t / 160u % 4u) : t < 6400 ? FRIEND_BOW0 : t < 7200 ? FRIEND_LIEQUIET : t < 7900 ? FRIEND_DOWN
		    : t < 12000 ? ((uint32_t)t / 1300u & 1 ? FRIEND_SLEEP1 : FRIEND_SLEEP0) : t < 12500 ? FRIEND_DOWN : t < 12900 ? FRIEND_LIEQUIET : t < 13200 ? FRIEND_BOW0 : FRIEND_QUIET;
	guest_draw(s, &g);
	return z;
}

/* His own day, between its scenes: he is there, and the night's one gold star over the two */
static void friend_stays(scene *s, him *z)
{
	const guest g = guest_stays(s);

	if (asleep_now(s)) {
		const float glow = .55f + .45f * sinf((float)s->ms / 1700);
		const int sx = home_x(s) + 30, sy = clockscene_digit_y(s) / 2;

		spark(s, sx, sy, INK(FRIEND_STAR), 1);
		for (int k = 0; k < 4; k++) {
			const int dx = (k == 0) - (k == 1), dy = (k == 2) - (k == 3);

			over(s, sx + dx, sy + dy, INK(FRIEND_STAR), .9f);
			over(s, sx + 2 * dx, sy + 2 * dy, INK(FRIEND_STAR), glow * .7f);
			over(s, sx + 3 * dx, sy + 3 * dy, INK(FRIEND_STAR), glow * .25f);
		}
	} else if (!g.left && s->egg < 0) {
		/* The sunset: Zyper looks at it too */
		z->p.pitch = .3f;
		z->p.pant = 0;
	}
	guest_draw(s, &g);
}

static him (*const PLAY[])(scene *s, float t) = {
	fly, fetch, butterfly, visit, zoomies, dig, saucer, dream, firefly, sing,
	handheld, bump, tailspin, kite, bubbles, juggle, popup, coatis, lapwing, perch,
	fox, leafpile, snowcatch, sleepwalk, starsnake, firebone, owl, wave, wish, egghunt,
	whirl, friendplay, friendrest, friendnight, hisdayplay, hisdayrest,
};
/* When each may play, and how long it is: design/pixel/clock-scenes.txt's, in the same order */
#define EGG PIXEL_CLOCK_SCENES
#define EGGS CLOCKSCENE_EGGS
_Static_assert(sizeof PLAY / sizeof *PLAY == CLOCKSCENE_EGGS && sizeof EGG / sizeof *EGG == CLOCKSCENE_EGGS, "the scenes are not design/pixel/clock-scenes.txt's");
_Static_assert(PIXEL_CLOCK_SCENE_FLY == 0 && PIXEL_CLOCK_SCENE_WHIRL == 30 && PIXEL_CLOCK_SCENE_HISDAYREST == CLOCKSCENE_EGGS - 1, "the scenes are not in design/pixel/clock-scenes.txt's order");
#define EGG_FIREBONE PIXEL_CLOCK_SCENE_FIREBONE
#define EGG_WAVE PIXEL_CLOCK_SCENE_WAVE
#define EGG_WISH PIXEL_CLOCK_SCENE_WISH
#define EGG_FRIENDPLAY PIXEL_CLOCK_SCENE_FRIENDPLAY
#define EGG_FRIENDREST PIXEL_CLOCK_SCENE_FRIENDREST
#define EGG_FRIENDNIGHT PIXEL_CLOCK_SCENE_FRIENDNIGHT
#define EGG_HISDAYPLAY PIXEL_CLOCK_SCENE_HISDAYPLAY
#define EGG_HISDAYREST PIXEL_CLOCK_SCENE_HISDAYREST

bool clockzyper_has_flies(int egg)
{
	return egg == EGG_FIREBONE;
}

/* New Year's night he stays up for, and June's fire until eleven */
static bool asleep_now(const scene *s)
{
	if (s->day == DAY_NEWYEAR) return false;
	if (s->day == DAY_JUNINA && s->hour > 12 && s->hour < 23) return false;
	return s->night;
}

/* The digits as they are shown, and which minute is one of its own */
static int own_minute(const clockscene_now *now)
{
	const int hh = now->h24 ? now->tm.tm_hour : (now->tm.tm_hour + 11) % 12 + 1, d[4] = { hh / 10, hh % 10, now->tm.tm_min / 10, now->tm.tm_min % 10 };
	const int from = now->h24 || hh > 9 ? 0 : 1;
	bool row = true, same = true;

	for (int i = from + 1; i < 4; i++) {
		row &= d[i] == d[i - 1] + 1;
		same &= d[i] == d[from];
	}
	return row ? EGG_WAVE : same && !(hh == 0 && now->tm.tm_min == 0) ? EGG_WISH : -1;
}

/* His friend's visit: one minute in each CLOCKSCENE_VISIT_MIN of the day is its own, fixed by the date and so
 * the same everywhere. He does not come in the rain, nor on a day that has things of its own. By day they
 * play or lie down together; by night he lies down by Zyper. */
static int visit_minute(const clockscene_now *now, const scene *s, bool asleep, bool wet)
{
	const int at = now->tm.tm_hour * 60 + now->tm.tm_min;
	const uint32_t key = (uint32_t)clockmore_days(&now->tm) * 16u + (uint32_t)(at / CLOCKSCENE_VISIT_MIN);

	if (s->day != DAY_NONE || wet || at % CLOCKSCENE_VISIT_MIN != (int)(roll(key, 811) % CLOCKSCENE_VISIT_MIN)) return -1;
	/* Nor at 4:04, when Zyper is not found */
	if (now->tm.tm_min == 4 && now->tm.tm_hour % 12 == 4) return -1;
	return asleep ? EGG_FRIENDNIGHT : roll(key, 812) & 1 ? EGG_FRIENDPLAY : EGG_FRIENDREST;
}

#define OWN_AT CLOCKSCENE_OWN_AT

int clockzyper_pick(const clockscene_now *now, const scene *s, uint32_t *t)
{
	const uint32_t turn = now->ms / CLOCKSCENE_TURN_MS, into = now->ms % CLOCKSCENE_TURN_MS;
	const uint32_t wall = (uint32_t)now->tm.tm_sec * 1000u + now->sub;
	const bool asleep = asleep_now(s), wet = (s->wx == WX_RAIN || s->wx == WX_STORM) && s->much > .4f;
	const int visit = visit_minute(now, s, asleep, wet), own = visit >= 0 ? visit : own_minute(now);
	int deck[EGGS], n = 0, i;

	if (own >= 0) {
		if (wall >= OWN_AT && wall - OWN_AT < EGG[own].ms) {
			*t = wall - OWN_AT;
			return own;
		}
		/* None of the turn's begins in that minute: it would be cut short, or come on top */
		if (into >= CLOCKSCENE_EGG_AT && into - CLOCKSCENE_EGG_AT <= wall) return -1;
	}
	/* His friend's day: at its sunset the two only look at it */
	if (s->day == DAY_FRIEND && s->hour >= 17 && s->hour < 18.5f) return -1;
	for (i = 0; i < EGGS; i++) {
		if (EGG[i].own || !(EGG[i].when & (asleep ? BY_NIGHT : BY_DAY))) continue;
		/* ...and all day only what the two do plays */
		if (s->day == DAY_FRIEND && EGG[i].day != DAY_FRIEND) continue;
		if (EGG[i].where && EGG[i].where != (now->south ? SOUTH : NORTH)) continue;
		if (EGG[i].fair && wet) continue;
		if (EGG[i].season && !(EGG[i].season & 1 << s->season)) continue;
		if (EGG[i].day && EGG[i].day != s->day) continue;
		deck[n++] = i;
	}
	if (!n) return -1;
	{
		/* Every one before one comes again, in an order of its own each time round */
		const uint32_t round = turn / (uint32_t)n;

		for (int k = n - 1; k > 0; k--) {
			const int j = (int)(roll(round * 64u + (uint32_t)k, 801) % (uint32_t)(k + 1)), keep = deck[k];

			deck[k] = deck[j];
			deck[j] = keep;
		}
		i = deck[turn % (uint32_t)n];
	}
	if (into < CLOCKSCENE_EGG_AT || into - CLOCKSCENE_EGG_AT >= EGG[i].ms) return -1;
	*t = into - CLOCKSCENE_EGG_AT;
	return i;
}

int clockscene_egg(const clockscene_now *now, uint32_t *t)
{
	scene s = { .w = 160, .h = CLOCKSCENE_ROWS, .ms = now->ms, .now = now, .hour = (float)now->tm.tm_hour + (float)now->tm.tm_min / 60 };

	clockmore_setup(&s);
	*t = s.egg_t;
	return s.egg;
}

uint32_t clockscene_frame_ms(const clockscene_now *now)
{
	uint32_t t;

	return clockscene_egg(now, &t) >= 0 ? CLOCKSCENE_BUSY_MS : CLOCKSCENE_FRAME_MS;
}

uint32_t clockscene_egg_ms(int egg)
{
	return egg >= 0 && egg < EGGS ? EGG[egg].ms : 0;
}

/* How he stands with nothing on: what the weather and the sky do to his tail, his tongue, his ears and where
 * he looks. A scene takes him from this, and gives him back to it (draw_him). */
static him quiet(const scene *s)
{
	him z = awake(s);
	const int hx = home_x(s), cloud = clockscene_bonecloud_x(s);
	const struct tm *tm = &s->now->tm;

	if ((s->wx == WX_RAIN || s->wx == WX_STORM) && s->much > .4f) {
		/* Wet: no tongue, his ears back */
		z.p.pant = 0;
		z.p.wag = 0;
		z.p.ear = .5f;
		z.p.pitch = -.15f;
		/* Thunder: down he goes */
		if (s->flash >= 0) {
			z.p.ear = 1;
			z.p.pitch = -.5f;
		}
	} else if (s->wx == WX_SNOW && s->much > .4f) {
		z.p.pitch = .5f + .3f * sinf((float)s->ms / 1700);
		z.p.pant = 1;
		z.p.wag = 1;
	}
	/* A cloud in the shape of a bone over him, a balloon, fireworks: he looks up */
	if (abs(cloud - hx - 10) < 34 || (s->sky & SKY_BALLOON) || s->day == DAY_NEWYEAR || (s->day == DAY_CITY && tm->tm_hour == 20 && tm->tm_min < 10)) {
		z.p.pitch = .8f;
		z.p.wag = 1;
		z.p.pant = 0;
	}
	return z;
}

/* As he is with nothing on: that, and what goes with it */
static him idle(scene *s)
{
	him z = quiet(s);
	const int hx = home_x(s);
	const struct tm *tm = &s->now->tm;

	if ((s->wx == WX_RAIN || s->wx == WX_STORM) && s->much > .4f) {
		/* Wet: a shake now and then */
		const uint32_t in = s->ms % 12000u;

		if (in < 900) {
			z.p.rock = .07f * sinf((float)in / 38);
			for (int i = 0; i < 8; i++) {
				const float k = fmodf((float)in / 300 + (float)i / 8, 1);

				over(s, hx + (int)(cosf((float)i * 2.4f) * (10 + 12 * k)), ground(s, hx) - 16 - (int)(sinf((float)i * 2.4f) * 8 + 6 * k * (1 - k) * 4), INK(ICE), 1 - k);
			}
		}
		/* Thunder: down he goes */
		if (s->flash >= 0) z.p.duck = .5f * (1 - ease(s->flash, 700, 1400));
	}
	/* 4:04, not found: he is behind the edge of the picture, and looks in */
	if (tm->tm_min == 4 && tm->tm_hour % 12 == 4) {
		const uint32_t in = s->ms % 7000u;
		const float peek = ease((float)in, 600, 1100) * (1 - ease((float)in, 3400, 3900));

		z.dx = -(float)hx - 26 + 23 * peek;
		z.p.pitch = 0;
		z.p.ear = peek > .5f ? .7f : 0;
		z.p.wag = 1;
		z.p.pant = 0;
		/* Where he should be: his prints, going off */
		for (int i = 0; i < 6; i++) {
			const int px = hx - 6 - i * 8, py = ground(s, px) + 2 + (i & 1) * 2;

			if (px < 3) break;
			over(s, px, py, (rgb){ 0, 0, 0 }, .32f);
			over(s, px + 1, py, (rgb){ 0, 0, 0 }, .32f);
			over(s, px, py - 1, (rgb){ 0, 0, 0 }, .2f);
			over(s, px + 2, py - 1, (rgb){ 0, 0, 0 }, .2f);
		}
	}
	return z;
}

void clockzyper_draw(scene *s)
{
	const struct tm *tm = &s->now->tm;
	him z = s->egg >= 0 ? PLAY[s->egg](s, (float)s->egg_t) : asleep_now(s) ? sleeping(s) : idle(s);

	/* 4:04 by night: where he sleeps there are only his z's */
	if (s->egg < 0 && s->night && tm->tm_hour == 4 && tm->tm_min == 4) z.ghost = true;
	/* Midnight: the new day's digits come down into their places */
	if (tm->tm_hour == 0 && tm->tm_min == 0 && tm->tm_sec < 3) {
		const float t = (float)tm->tm_sec * 1000 + (float)s->now->sub;

		for (int i = 0; i < 5; i++) {
			const float from = 140 * (float)i, k = span(t, from, from + 700);

			s->lift[i] = k < 1 ? (int)lroundf(52 * (1 - k * k)) : (int)lroundf(hop(t, from + 700, from + 1050, 3));
		}
	}
	/* His friend's day: his friend is there between its scenes too */
	if (s->day == DAY_FRIEND && s->egg != EGG_HISDAYPLAY && s->egg != EGG_HISDAYREST) friend_stays(s, &z);
	draw_him(s, &z);
}
