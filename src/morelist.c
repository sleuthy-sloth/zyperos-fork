/* SPDX-License-Identifier: GPL-3.0-only */
/* See morelist.h. */
#include "morelist.h"

#include "menu_panel.h"
#include "uisound.h"

typedef struct {
	const char     *heading;
	const menu_row *rows;
	int             n, picked;
} more_ctx;

static int more_build(void *ctx, menu_row *rows, int max, const char **heading)
{
	const more_ctx *m = ctx;
	int i;

	*heading = m->heading;
	for (i = 0; i < m->n && i < max; i++) rows[i] = m->rows[i];
	return i;
}

static menu_result more_key(app *a, void *ctx, in_button key, int sel)
{
	more_ctx *m = ctx;

	(void)a;
	/* X closes it, the same button that opened it */
	if (key == IN_X) { uisound_play(DS_SOUND_BACK); return MENU_DONE; }
	if (key != IN_ACCEPT || sel < 0 || sel >= m->n || !m->rows[sel].live) return MENU_STAY;
	m->picked = sel;
	return MENU_DONE;
}

int more_list(app *a, const char *heading, const menu_row *rows, int n)
{
	more_ctx m = { heading, rows, n, -1 };

	menu_run(a, &(menu_style){ .accent = MENU_ZYPEROS, .fixed_w = menu_std_width(a) }, more_build, more_key, &m);
	return a->running ? m.picked : -1;
}
