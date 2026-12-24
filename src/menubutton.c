/* SPDX-License-Identifier: GPL-3.0-only */
/* See menubutton.h. The choices and their words, and nothing else. */
#include "menubutton.h"

#include <stdio.h>
#include <string.h>

static const char *const WORD[MB_COUNT] = { "menu", "r3", "l3", "select" };

/* The printed button for each choice; SELECT held needs none of its own */
static const in_button BUTTON[MB_COUNT] = { IN_MENU, IN_R3, IN_L3, IN_SELECT };

/* This unit has no MENU key, whatever its profile prints (mb_no_key) */
static bool g_no_key;

void mb_no_key(bool none) { g_no_key = none; }

/* Whether `p` prints `b` (its buttons table; src/profile.c's dev_button_of,
 * which portkeys does not link) */
static bool prints(const device_profile *p, in_button b)
{
	int i;

	for (i = 0; p && i < p->n_buttons; i++)
		if (p->buttons[i].id == b) return true;
	return false;
}

bool mb_offered(const device_profile *p, mb_choice c)
{
	if ((unsigned)c >= MB_COUNT) return false;
	if (c == MB_SELECT) return true;
	if (c == MB_OWN && g_no_key) return false;
	return prints(p, BUTTON[c]);
}

mb_choice mb_stick(const device_profile *p)
{
	return mb_offered(p, MB_R3) ? MB_R3 : mb_offered(p, MB_L3) ? MB_L3 : MB_COUNT;
}

int mb_options(const device_profile *p, mb_choice out[MB_COUNT])
{
	int n = 0, c;

	for (c = 0; c < MB_COUNT; c++)
		if (mb_offered(p, (mb_choice)c)) out[n++] = (mb_choice)c;
	return n;
}

mb_choice mb_default(const device_profile *p)
{
	mb_choice o[MB_COUNT];

	mb_options(p, o);
	return o[0];
}

mb_choice mb_step(const device_profile *p, mb_choice c, int dir)
{
	mb_choice o[MB_COUNT];
	const int n = mb_options(p, o);
	int i, at = 0;

	for (i = 0; i < n; i++)
		if (o[i] == c) at = i;
	return o[((at + (dir < 0 ? -1 : 1)) % n + n) % n];
}

const char *mb_word(mb_choice c)
{
	return (unsigned)c < MB_COUNT ? WORD[c] : WORD[MB_OWN];
}

bool mb_of_word(const char *word, mb_choice *out)
{
	int c;

	for (c = 0; word && c < MB_COUNT; c++)
		if (!strcmp(word, WORD[c])) {
			*out = (mb_choice)c;
			return true;
		}
	return false;
}

mb_choice mb_parse(const device_profile *p, const char *word)
{
	int c;

	for (c = 0; word && c < MB_COUNT; c++)
		if (!strcmp(word, WORD[c]) && mb_offered(p, (mb_choice)c)) return (mb_choice)c;
	return mb_default(p);
}

void mb_store(const device_profile *p, mb_choice c, char *out, size_t n)
{
	if (!n) return;
	out[0] = '\0';
	if (mb_offered(p, c) && (g_no_key || c != mb_default(p))) snprintf(out, n, "%s", WORD[c]);
}

in_button mb_button(mb_choice c)
{
	return (unsigned)c < MB_COUNT ? BUTTON[c] : IN_MENU;
}

in_button mb_stand_in(mb_choice c)
{
	return (unsigned)c < MB_COUNT && c != MB_OWN ? BUTTON[c] : IN_NONE;
}

mb_choice mb_shown(const device_profile *p, mb_choice c)
{
	return mb_offered(p, MB_OWN) ? MB_OWN : c;
}

const char *mb_menu_word(const device_profile *p, mb_choice c)
{
	switch (c) {
	case MB_R3:     return "R3";
	case MB_L3:     return "L3";
	case MB_SELECT: return "SELECT";
	case MB_OWN:
	case MB_COUNT:  break;
	}
	return dev_menu_word(p);
}

