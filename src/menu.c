/* The pieces of menu behavior that are pure enough to live away from the
 * renderer: where the cursor goes next, and how a row sounds. See src/menu.h. */
#include "menu.h"

#include <stdio.h>

const char MENU_TICK[] = "";
const char MENU_KEY_X[] = "";

bool menu_keys_is(const char *label)
{
	return label && label[0] == MENU_KEYS_MARK[0] && label[1] == MENU_KEYS_MARK[1];
}

const char *menu_keys_names(const char *label)
{
	return menu_keys_is(label) ? label + sizeof MENU_KEYS_MARK - 1 : label;
}

bool menu_glyph_is(const char *value)
{
	return value && value[0] == MENU_GLYPH_MARK[0] && value[1] == MENU_GLYPH_MARK[1] && value[2] >= 'A';
}

int menu_glyph_of(const char *value)
{
	return menu_glyph_is(value) ? value[2] - 'A' : -1;
}

const char *menu_glyph_words(const char *value)
{
	return menu_glyph_is(value) ? value + 3 : value;
}

void menu_glyph_value(int glyph, const char *words, char *out, size_t n)
{
	snprintf(out, n, "%s%c%s", MENU_GLYPH_MARK, 'A' + glyph, words ? words : "");
}

int menu_step_sel(const menu_row *rows, int n, int sel, int dir)
{
	int k;

	if (n <= 0) return 0;
	/* No wrap: the walk runs out at the first or the last row and stays on
	 * the row it started from. */
	for (k = sel + dir; k >= 0 && k < n; k += dir)
		if (rows[k].live) return k;
	return sel;
}

int menu_step_round(const menu_row *rows, int n, int sel, int dir)
{
	int k, i;

	if (n <= 0) return 0;
	if (sel < 0 || sel >= n) sel = dir > 0 ? n - 1 : 0;
	for (i = 1, k = sel; i <= n; i++) {
		k = ((k + dir) % n + n) % n;
		if (rows[k].live) return k;
	}
	return sel;
}

int menu_step_index(int n, int sel, int dir, bool fresh)
{
	int to = sel + dir;

	if (n <= 0) return 0;
	if (to >= 0 && to < n) return to;
	if (!fresh) return sel;
	return to < 0 ? n - 1 : 0;
}

int menu_loop_row(int n, int slot)
{
	int r;

	if (n <= 0) return -1;
	r = ((slot % (n + 1)) + (n + 1)) % (n + 1);
	return r == n ? -1 : r;
}

int menu_loop_slot(int n, int sel, int near)
{
	int len = n + 1, base, best, d, k;

	if (n <= 0) return 0;
	/* the copy of `sel` in near's lap, and the ones either side of it */
	base = near - ((near % len) + len) % len + sel;
	best = base;
	d = base - near < 0 ? near - base : base - near;
	for (k = -1; k <= 1; k += 2) {
		int c = base + k * len, e = c - near < 0 ? near - c : c - near;

		if (e < d) { d = e; best = c; }
	}
	return best;
}

int menu_loop_first(const menu_row *rows, int n, int slot, int vis, int first)
{
	int top = slot, k;

	if (n <= 0 || vis <= 0) return slot;
	/* The dead rows above the cursor come with it, as menu_window_first
	 * says why; never past the seam, which is the list's own top, and never
	 * more than a window's worth */
	for (k = 0; k < vis - 1; k++) {
		int r = menu_loop_row(n, top - 1);

		if (r < 0 || rows[r].live) break;
		top--;
	}
	if (top < first)            first = top;
	/* And the caption under the cursor's row comes into view with it: body
	 * lines right below it that say what the row does (Display Mode's,
	 * 1.0.6), which no cursor can step onto to bring them in */
	{
		int bot = slot;

		for (k = 0; k < vis - 1; k++) {
			int r = menu_loop_row(n, bot + 1);

			if (r < 0 || rows[r].live || !ROW_IS_BODY(rows[r])) break;
			bot++;
		}
		if (bot > first + vis - 1) first = bot - vis + 1;
	}
	if (slot < first)           first = slot;
	if (slot > first + vis - 1) first = slot - vis + 1;
	return first;
}

int menu_window_first(const menu_row *rows, int n, int sel, int vis, int first)
{
	int top = sel;

	if (n <= 0 || vis <= 0) return 0;
	if (vis >= n) return 0;
	if (sel < 0) return first;
	/* The dead rows directly above the cursor come with it.
	 *
	 * A dead row cannot be selected, so it can never pull the window up to
	 * itself - and a window that only moves when the CURSOR would leave it
	 * therefore leaves those rows behind for good. On the game info screen the
	 * two rows above the first selectable one are Cheevos and Year, which is
	 * the half of the screen people open it to read: walk down to Favorite
	 * once and they scroll off the top and never come back.
	 *
	 * Reported from the device 2026-09-16, the day the reordered rows were
	 * deployed. It is not a scrolling bug so much as a consequence of the
	 * cursor being the only thing that scrolls: as soon as a screen puts
	 * unselectable rows ABOVE every selectable one, there has to be something
	 * else that speaks for them, and the nearest cursor is it.
	 *
	 * The sel clamp below still wins when the dead run is taller than the
	 * window, because a cursor off the screen is worse than a fact off it. */
	while (top > 0 && !rows[top - 1].live) top--;
	if (top < first)                first = top;
	if (sel < first)                first = sel;
	if (sel > first + vis - 1)      first = sel - vis + 1;
	if (first > n - vis)            first = n - vis;
	if (first < 0)                  first = 0;
	return first;
}

bool menu_row_moves(menu_row row, bool selected, bool visits_all)
{
	return selected || (!row.live && !visits_all);
}

bool menu_rows_landable(const menu_row *rows, int n, bool visits_all)
{
	int i;

	if (visits_all) return n > 0;
	for (i = 0; i < n; i++)
		if (rows[i].live) return true;
	return false;
}

unsigned menu_sound_at(const unsigned char *sound, int n, int sel)
{
	return sound && sel >= 0 && sel < n ? sound[sel] : 0;
}

const menu_choice *menu_choice_at(const menu_choice *choices, int n, int sel)
{
	return choices && sel >= 0 && sel < n && choices[sel].n ? &choices[sel] : (const menu_choice *)0;
}

int menu_choice_steps(const menu_choice *c, int to, bool *right)
{
	int k;

	*right = true;
	if (!c || to < 0 || to >= c->n) return 0;
	k = to - c->cur;
	if (k == 0) return c->none && c->n > 1 ? 2 : 0;
	*right = k > 0;
	return k < 0 ? -k : k;
}
