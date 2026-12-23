/* SPDX-License-Identifier: GPL-3.0-only */
/* Details: what X opens on a list, everywhere the same (DESIGN.md 11.4). The
 * item under the cursor by its name, and what can be done with it as rows:
 * Favorite, Forget, Delete. X again closes it, as B does, so nothing is
 * marked, forgotten or deleted by the press that opened it. */
#ifndef ZYPEROS_MORELIST_H
#define ZYPEROS_MORELIST_H

#include "panel.h"

/* The row A chose, or -1: closed with X, B or MENU, or no longer running.
 * `rows` are the caller's, read while it is open. */
int more_list(app *a, const char *heading, const menu_row *rows, int n);

#endif
