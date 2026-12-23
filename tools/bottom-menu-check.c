/* SPDX-License-Identifier: GPL-3.0-only */
/* The bottom menu (src/ds/bottom_menu.h, DESIGN.md 11.3), without a screen:
 * what it draws is written down in place of drawn, on each canvas a
 * handheld has, with 0 to 3 lines and 1 to 9 rows.
 *
 *   - At rest its foot is the screen's, it is as far from both sides, and
 *     its lower corners are under the screen's edge, as it rises too.
 *   - Top to bottom: the title, each line, the rule, the rows, each under
 *     the one before and none past the panel or the screen.
 *   - The fill is the row under the cursor's, whole, and only that one's.
 *   - It opens bottom-rise under its place, only ever rises, and is in its
 *     place after **move**; one that says no time is there at once.
 *   - A row that does nothing here is in another color than one that does,
 *     under the cursor and not.
 *   - A row's value ends on the panel's padding, on its word's line, dim
 *     where the word is not; the word beside it stops bottom-value-gap short
 *     of it, however long it is.
 *   - No more than six rows are drawn, those from the first the page says,
 *     moved so the cursor's is always one of them, and the panel is no
 *     higher for the rest; the more marks are there exactly when there is a
 *     row above or below, between the rule and the first row and under the
 *     last, on the panel and the screen.
 *   - The page under it is not drawn, and the scrim over it is, first and
 *     once. */
#include "../src/ds/bottom_menu.h"
#include "../src/ds/layout.h"
#include "../src/ds/mark.h"
#include "../src/ds/panel.h"
#include "../src/home.h"
#include "../src/theme.h"
#include "../src/ui.h"

#include <stdio.h>
#include <string.h>

int canvas_w, canvas_h;

enum { SCRIM, PANEL, RULE, FILL, WORDS, MORE_UP, MORE_DOWN };
#define CHAR_W 20   /* every letter, here */
static struct { int what; SDL_Rect at; SDL_Color c; char s[64]; } drawn[64];
static int n, fails;

static void note(int what, SDL_Rect at, SDL_Color c)
{
	if (n == 64) return;
	drawn[n].what = what;
	drawn[n].at = at;
	drawn[n].s[0] = 0;
	drawn[n++].c = c;
}

static const SDL_Color NONE = { 0, 0, 0, 0 };
static const ds_theme TH = {
	.accent = { 1, 0, 0 }, .on_accent = { 2, 0, 0 }, .text = { 3, 0, 0 },
	.text_soft = { 4, 0, 0 }, .text_dim = { 5, 0, 0 }, .edge = { 6, 0, 0 },
};

const ds_theme *theme(void) { return &TH; }

TTF_Font *ui_face_at(int pt, bool semibold)
{
	(void)pt; (void)semibold;
	return NULL;
}

TTF_Font *page_font(page_font_role role)
{
	(void)role;
	return NULL;
}

int ui_cap_y(TTF_Font *f, int mid)
{
	(void)f;
	return mid;
}

int ui_text_width(TTF_Font *f, const char *t)
{
	(void)f;
	return CHAR_W * (int)strlen(t);
}

void ui_fit_text(TTF_Font *f, const char *src, char *dst, size_t dstn, int maxw)
{
	(void)f;
	snprintf(dst, dstn, "%.*s", maxw / CHAR_W, src);
}

void ds_more(SDL_Renderer *r, float cx, float top, bool up, SDL_Color c)
{
	(void)r;
	note(up ? MORE_UP : MORE_DOWN, (SDL_Rect){ (int)cx - DS_MORE_W / 2, (int)top, DS_MORE_W, DS_MORE_H }, c);
}

void ui_scrim(SDL_Renderer *r, int game)
{
	(void)r; (void)game;
	note(SCRIM, (SDL_Rect){ 0, 0, canvas_w, canvas_h }, NONE);
}

void ui_panel(SDL_Renderer *r, const SDL_Rect *q, int radius)
{
	(void)r; (void)radius;
	note(PANEL, *q, NONE);
}

void ds_panel_rule(SDL_Renderer *r, int x, int y, int w, SDL_Color c)
{
	(void)r;
	note(RULE, (SDL_Rect){ x, y, w, DS_RULE }, c);
}

void ui_round_rect(SDL_Renderer *r, const SDL_Rect *q, int radius, SDL_Color c)
{
	(void)r; (void)radius;
	note(FILL, *q, c);
}

int ui_text(SDL_Renderer *r, TTF_Font *f, const char *t, int x, int y, int align, SDL_Color c)
{
	int w = ui_text_width(f, t);

	(void)r;
	note(WORDS, (SDL_Rect){ align > 0 ? x - w : x, y, w, 0 }, c);
	if (n) snprintf(drawn[n - 1].s, sizeof drawn->s, "%s", t);
	return w;
}

static void check(int ok, const char *what, int lines, int rows)
{
	if (ok) return;
	fails++;
	printf("FAIL %dx%d, %d lines, %d rows: %s\n", canvas_w, canvas_h, lines, rows, what);
}

static int same(SDL_Color a, SDL_Color b)
{
	return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

static void one(int lines, int rows)
{
	ds_bottom_row row[DS_BOTTOM_ROWS];
	ds_bottom_menu m = { .title = "title", .line = { "one", "two", "three" }, .nlines = lines, .row = row, .nrows = rows };
	SDL_Color on[2] = { NONE, NONE }, off[2] = { NONE, NONE };
	int last = 0, foot = 0;

	for (int k = 0; k < rows; k++) row[k] = (ds_bottom_row){ .word = "row", .dead = k & 1 };
	for (int sel = 0; sel < rows; sel++) {
		const SDL_Rect *p = &drawn[1].at;
		int y, words = 0, fills = 0;

		m.sel = sel;
		n = 0;
		ds_bottom_menu_draw(NULL, &m, 5000);
		check(drawn[0].what == SCRIM && drawn[1].what == PANEL, "the scrim, then the panel, first", lines, rows);
		check(p->x > 0 && p->x * 2 + p->w == canvas_w, "as far from both sides", lines, rows);
		check(p->y > 0 && p->y + p->h >= canvas_h + DS_RADIUS_PANEL, "its corners under the screen's edge", lines, rows);
		foot = canvas_h - p->y;
		check(foot == ds_bottom_menu_layout(lines, rows, canvas_w, canvas_h).panel.h, "its foot is the screen's", lines, rows);
		y = p->y;
		for (int k = 2; k < n; k++) {
			const SDL_Rect *q = &drawn[k].at;

			check(drawn[k].what != SCRIM && drawn[k].what != PANEL, "one scrim, one panel", lines, rows);
			check(q->x > p->x && q->x + q->w < p->x + p->w && q->y + q->h < canvas_h, "in the panel", lines, rows);
			if (drawn[k].what == FILL) {
				/* its words are next, on its middle */
				fills++;
				check(words == 1 + lines + sel && k + 1 < n && drawn[k + 1].at.y == q->y + q->h / 2,
				      "the fill is the cursor's row", lines, rows);
				continue;
			}
			check(q->y > y, "each under the one before", lines, rows);
			y = q->y;
			if (drawn[k].what == RULE) {
				check(words == 1 + lines, "the rule between the lines and the rows", lines, rows);
				continue;
			}
			if (words > lines) {
				int i = words - 1 - lines;

				if (i == sel) on[i & 1] = drawn[k].c;
				else off[i & 1] = drawn[k].c;
			}
			words++;
		}
		check(words == 1 + lines + rows && fills == 1, "every word, and one fill", lines, rows);
	}
	if (rows > 2)
		check(!same(on[0], on[1]) && !same(off[0], off[1]), "a dead row in another color", lines, rows);

	/* As it opens */
	m.at = 5000;
	for (unsigned t = 0; t <= DS_MS_MOVE + 40; t += 4) {
		const SDL_Rect *p = &drawn[1].at;

		n = 0;
		ds_bottom_menu_draw(NULL, &m, m.at + t);
		if (!t) check(p->y == canvas_h - foot + DS_BOTTOM_RISE, "it starts bottom-rise under its place", lines, rows);
		else check(p->y <= last, "it only rises", lines, rows);
		check(p->y >= canvas_h - foot, "never past its place", lines, rows);
		if (t >= DS_MS_MOVE) check(p->y == canvas_h - foot, "it is there after move", lines, rows);
		check(p->y + p->h >= canvas_h + DS_RADIUS_PANEL, "its corners under the edge as it rises", lines, rows);
		last = p->y;
	}
}

/* The rows from `first`, the cursor on `sel` */
static void windowed(int lines, int rows, int first, int sel)
{
	static const char *const NAME[] = { "r0", "r1", "r2", "r3", "r4", "r5", "r6", "r7", "r8" };
	ds_bottom_row row[9];
	ds_bottom_menu m = { .title = "title", .line = { "one", "two", "three" }, .nlines = lines, .row = row, .nrows = rows, .first = first, .sel = sel };
	int in = rows < DS_BOTTOM_ROWS ? rows : DS_BOTTOM_ROWS, from = -1, shown = 0, up = 0, down = 0, rule = 0, top = 0, foot = 0;

	for (int k = 0; k < rows; k++) row[k] = (ds_bottom_row){ .word = NAME[k] };
	n = 0;
	ds_bottom_menu_draw(NULL, &m, 5000);
	for (int k = 2; k < n; k++) {
		const SDL_Rect *q = &drawn[k].at;

		if (drawn[k].what == RULE) rule = q->y + q->h;
		if (drawn[k].what == WORDS && drawn[k].s[0] == 'r') {
			int i = drawn[k].s[1] - '0';

			if (from < 0) {
				from = i;
				top = q->y - DS_BOTTOM_ROW / 2;
			}
			check(i == from + shown, "the rows in their order, none left out", lines, rows);
			foot = q->y + DS_BOTTOM_ROW / 2;
			shown++;
		}
	}
	for (int k = 2; k < n; k++) {
		const SDL_Rect *q = &drawn[k].at;

		if (drawn[k].what != MORE_UP && drawn[k].what != MORE_DOWN) continue;
		check(q->x * 2 + q->w == canvas_w, "a more mark in the middle", lines, rows);
		if (drawn[k].what == MORE_UP) {
			up++;
			/* Its foot is a unit into the first row's box, under the fill */
			check(q->y > rule && q->y + q->h <= top + 1, "more above, between the rule and the rows", lines, rows);
		} else {
			down++;
			check(q->y > foot && q->y + q->h <= canvas_h, "more below, under the last row and on the screen", lines, rows);
		}
	}
	check(shown == in, "six rows at the most", lines, rows);
	check(drawn[1].at.y == canvas_h - ds_bottom_menu_layout(lines, in, canvas_w, canvas_h).panel.h, "no higher than its six rows", lines, rows);
	check(sel >= from && sel < from + in, "the cursor's row in sight", lines, rows);
	if (first >= 0 && first <= rows - in && sel >= first && sel < first + in)
		check(from == first, "from the row the page says", lines, rows);
	check(up == (from > 0) && down == (from + in < rows), "a more mark where there is more, and only there", lines, rows);
}

/* A row's value, beside a word of `len` letters */
static void valued(int len, int sel, bool dead)
{
	static const char LONG[] = "abcdefghijklmnopqrstuvwxyzabcdefghijklmnopqrstuvwxyzabcdefghi";
	char word[64];
	ds_bottom_row row[2] = { { .word = word, .dead = dead, .value = "In Order" }, { .word = "row" } };
	ds_bottom_menu m = { .title = "title", .row = row, .nrows = 2, .sel = sel };
	const SDL_Rect *p = &drawn[1].at;
	int at = -1;

	snprintf(word, sizeof word, "%.*s", len, LONG);
	n = 0;
	ds_bottom_menu_draw(NULL, &m, 5000);
	for (int k = 2; k < n; k++)
		if (!strcmp(drawn[k].s, "In Order")) at = k;
	check(at > 2, "the value is drawn", 0, 2);
	if (at < 3) return;
	check(drawn[at].at.x + drawn[at].at.w == p->x + p->w - DS_BOTTOM_PAD, "the value ends on the padding", 0, 2);
	for (int k = 2; k < n; k++) {
		if (drawn[k].what != WORDS || k == at || drawn[k].at.y != drawn[at].at.y) continue;
		check(drawn[k].at.x + drawn[k].at.w + DS_BOTTOM_VALUE_GAP <= drawn[at].at.x, "the word clear of the value", 0, 2);
		check(len > 20 || (int)strlen(drawn[k].s) == len, "a word with room is whole", 0, 2);
		check(drawn[k].at.w > 0 && same(drawn[k].c, drawn[at].c) == (sel == 0 || dead), "the value dim beside its word, one color on the fill", 0, 2);
		at = -at;
		break;
	}
	check(at < 0, "the value on its word's line", 0, 2);
}

int main(void)
{
	static const int SIZE[][2] = { { 1024, 768 }, { 1368, 768 }, { 1024, 1024 }, { 1184, 888 }, { 1624, 912 } };

	for (unsigned c = 0; c < sizeof SIZE / sizeof *SIZE; c++) {
		canvas_w = SIZE[c][0];
		canvas_h = SIZE[c][1];
		for (int lines = 0; lines <= DS_BOTTOM_LINES; lines++)
			for (int rows = 1; rows <= 9; rows++) {
				if (rows <= DS_BOTTOM_ROWS) one(lines, rows);
				for (int first = -1; first <= rows; first++)
					for (int sel = 0; sel < rows; sel++) windowed(lines, rows, first, sel);
			}
		for (int len = 1; len < 60; len++)
			for (int k = 0; k < 4; k++) valued(len, k & 1, k > 1);
	}
	if (fails) return 1;
	printf("bottom-menu: 5 canvases, 0 to %d lines, 1 to 9 rows, six in sight: in the panel, in order, its foot the screen's, risen in %d ms\n",
	       DS_BOTTOM_LINES, DS_MS_MOVE);
	return 0;
}
