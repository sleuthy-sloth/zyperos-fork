/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_ALBUMKEYS_H
#define ZYPEROS_ALBUMKEYS_H

/* Album's shortcuts (DESIGN.md 11.68): what each button does on its page
 * and in its viewer, which MENU > Shortcuts there changes. Four actions, a
 * button each, one of L1, R1, L2, R2 and START. The rest are the same
 * everywhere and are never one of these: A opens, B goes back, X is Details,
 * MENU, SELECT is MP4's, and the d-pad; Y does nothing here.
 *
 * Kept in the handheld's database as the four names in the actions' order,
 * "L2 R2 L1 R1". No SDL and no file: tools/album-check.c holds it. */
#include "inbutton.h"

#include <stdbool.h>
#include <stddef.h>

typedef enum {
	ABK_OUT,      /* Zoom Out: more pictures in a row; a picture smaller */
	ABK_IN,       /* Zoom In */
	ABK_PREV,     /* the tab before; in the viewer, the day before */
	ABK_NEXT,     /* the tab after, the day after */
	ABK_ACTS
} abk_act;

typedef struct { in_button key[ABK_ACTS]; } abk_keys;

void abk_default(abk_keys *k);
/* As abk_text wrote them. False, and as they ship, for anything else: a
 * name that is no button here, one twice, too few, too many, NULL. */
bool abk_read(abk_keys *k, const char *text);
void abk_text(const abk_keys *k, char *out, size_t n);

/* Whether a button can be a shortcut, and its printed name */
bool abk_can(in_button b);
const char *abk_name(in_button b);
/* What `b` does, or -1 */
int abk_of(const abk_keys *k, in_button b);
/* `act` on `b`; where another shortcut has it, the two trade */
void abk_give(abk_keys *k, abk_act act, in_button b);

#endif
