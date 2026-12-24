/* SPDX-License-Identifier: GPL-3.0-only */
/* Vietnamese capitals with two marks over them, a circumflex or a breve and
 * a tone (Ấ, Ể, Ỗ, Ắ), stand 1.05 to 1.08 em over the baseline in Lexend,
 * whose ascent is one em: the only letters of ZyperOS's languages that go
 * over it. SDL_ttf then draws the whole line that many rows lower in its
 * surface (TTF_Size_Internal's ystart), and a line placed by its ascent from
 * its surface's top, as every caller places one, sat lower than its own
 * place: "Ổ USB" on the Flash Drive tile 5 rows low at 51 px of SemiBold.
 * ui_text_overhang says how many rows, and ui_text and the rest lift the
 * line by them (DESIGN.md 4). Here, in Lexend's two weights
 * at the roles' sizes, and in MP4's handwriting:
 *
 *   - those capitals do stand over the ascent, and no letter of the other
 *     eight languages does (a face that changes fails here);
 *   - a line drawn by ui_text with one has its baseline where the same line
 *     without the marks has it, and its marks are drawn, not cut;
 *   - the same with the word MENU in the line (its key mark), and in the
 *     hand, where the capital is a run of Lexend.
 *
 *   make check-textmarks
 */
#include "../src/ui.h"
#include "../src/design.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>

static int fails;

static void ck(int ok, const char *what)
{
	if (!ok) {
		fprintf(stderr, "FAIL %s\n", what);
		fails++;
	}
}

#define W 900
#define H 240
#define TOP 100   /* where each line's top goes, room over it for its marks */

/* The rows of `surface` with ink in columns x0..x1: the first and last */
static void ink_rows(SDL_Surface *s, int x0, int x1, int *first, int *last)
{
	*first = *last = -1;
	SDL_LockSurface(s);
	for (int y = 0; y < s->h; y++)
		for (int x = x0; x < x1 && x < s->w; x++) {
			Uint8 r, g, b, a;

			SDL_GetRGBA(((Uint32 *)((Uint8 *)s->pixels + y * s->pitch))[x], s->format, &r, &g, &b, &a);
			if (r > 128) {
				if (*first < 0) *first = y;
				*last = y;
				break;
			}
		}
	SDL_UnlockSurface(s);
}

/* `first` + rest and "Ổ" + rest, which differ in their first letter
 * alone, drawn by ui_text at the same place: the rest of the line stands
 * on the same rows in both, and so do the two capitals' feet. In Lexend
 * the first is O, and the marks over Ổ are drawn over the O's top by most
 * of a capital's height, and over the line's top: that is what the lift
 * is for. In the hand it is Ơ, which Caveat has not either, so both
 * capitals are runs of Lexend on the hand's baseline. */
static void same_line(SDL_Renderer *r, SDL_Surface *out, TTF_Font *f, const char *first,
                      const char *rest, const char *face, bool over_top)
{
	char plain[64], marked[64], what[256];
	int x0 = 20 + ui_text_width(f, first), a0, a1, b0, b1, o0, o1, m0, m1;

	snprintf(plain, sizeof plain, "%s%s", first, rest);
	snprintf(marked, sizeof marked, "\xe1\xbb\x94%s", rest);   /* Ổ */
	SDL_FillRect(out, NULL, 0);
	ui_text(r, f, plain, 20, TOP, -1, (SDL_Color){ 255, 255, 255, 255 });
	ink_rows(out, x0, W, &a0, &a1);
	ink_rows(out, 20, x0, &o0, &o1);
	SDL_FillRect(out, NULL, 0);
	ui_text(r, f, marked, 20, TOP, -1, (SDL_Color){ 255, 255, 255, 255 });
	ink_rows(out, x0, W, &b0, &b1);
	ink_rows(out, 20, x0, &m0, &m1);
	snprintf(what, sizeof what, "%s: \"%s\" stands on the rows \"%s\" does (%d..%d, want %d..%d)",
	         face, marked, plain, b0, b1, a0, a1);
	ck(a0 >= 0 && a0 == b0 && a1 == b1, what);
	snprintf(what, sizeof what, "%s: \"%s\" has its capital's foot on the row \"%s\" has (%d, want %d)",
	         face, marked, plain, m1, o1);
	ck(m1 >= 0 && m1 == o1, what);
	if (!over_top) return;
	snprintf(what, sizeof what, "%s: \"%s\" has its marks drawn over the O (ink from row %d, the O's %d)",
	         face, marked, m0, o0);
	ck(m0 >= 0 && o0 >= 0 && m0 < o0 - ui_cap_height(f) / 5, what);
	{
		snprintf(what, sizeof what, "%s: \"%s\" has its marks over the line's top (ink from row %d, top %d)",
		         face, marked, m0, TOP);
		ck(m0 < TOP, what);
	}
}

int main(void)
{
	/* Ấ Ể Ỗ Ắ: a circumflex or a breve, a tone over it */
	static const char *const TALL[] = { "\xe1\xba\xa4", "\xe1\xbb\x82", "\xe1\xbb\x96", "\xe1\xba\xae" };
	/* The other languages' tallest: Latin-1's and Latin Extended-A's
	 * capitals with a mark, and Vietnamese's lowercase with two */
	static const char *const LOW[] = { "\xc3\x89", "\xc3\x85", "\xc3\x8a", "\xc3\x9c", "\xc5\xa0", "\xc4\x9e",
	                                   "\xe1\xba\xab", "\xe1\xbb\x85", "\xe1\xbb\x97" };
	static const struct { ui_font_role role; const char *name; } ROLES[] = {
		{ UI_F_TITLE, "title" }, { UI_F_MENU, "menu" }, { UI_F_META, "meta" },
	};
	SDL_Surface *out;
	SDL_Renderer *r;
	TTF_Font *f;
	char what[160];

	if (SDL_Init(0) != 0) return 1;
	out = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_ARGB8888);
	r = out ? SDL_CreateSoftwareRenderer(out) : NULL;
	if (!r || !ui_init(r, "design/fonts/menu.ttf")) {
		fprintf(stderr, "FAIL the launcher's faces would not open\n");
		return 1;
	}
	for (size_t i = 0; i < sizeof ROLES / sizeof ROLES[0]; i++) {
		f = ui_font(ROLES[i].role);
		for (size_t k = 0; k < sizeof TALL / sizeof TALL[0]; k++) {
			snprintf(what, sizeof what, "%s: %s stands over the ascent", ROLES[i].name, TALL[k]);
			ck(ui_text_overhang(f, TALL[k]) > 0, what);
		}
		for (size_t k = 0; k < sizeof LOW / sizeof LOW[0]; k++) {
			snprintf(what, sizeof what, "%s: %s stays under the ascent", ROLES[i].name, LOW[k]);
			ck(ui_text_overhang(f, LOW[k]) == 0, what);
		}
		ck(ui_text_overhang(f, "O USB") == 0, "a line of ASCII stays under the ascent");
		same_line(r, out, f, "O", " USB", ROLES[i].name, true);
		same_line(r, out, f, "O", " USB MENU", ROLES[i].name, true);
	}
	/* MP4's handwriting: the capital is Lexend's, in a line of Caveat */
	if ((f = ui_hand_face(DS_TYPE_TITLE * 13 / 10, true))) {
		same_line(r, out, f, "\xc6\xa0", " USB", "hand", false);   /* Ơ */
	} else ck(0, "the hand face would not open");
	ui_quit();
	SDL_DestroyRenderer(r);
	SDL_FreeSurface(out);
	SDL_Quit();
	if (fails) {
		fprintf(stderr, "check-textmarks: %d failed\n", fails);
		return 1;
	}
	printf("check-textmarks: Vietnamese capitals with two marks keep their line's baseline, their marks drawn\n");
	return 0;
}
