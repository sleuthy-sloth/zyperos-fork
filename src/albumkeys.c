/* SPDX-License-Identifier: GPL-3.0-only */
/* Album's shortcuts. See src/albumkeys.h. */
#include "albumkeys.h"

#include <stdio.h>
#include <string.h>

static const struct { in_button b; const char *name; } CAN[] = {
	{ IN_L1, "L1" }, { IN_R1, "R1" }, { IN_L2, "L2" }, { IN_R2, "R2" }, { IN_START, "START" },
};
#define CANS ((int)(sizeof CAN / sizeof *CAN))

void abk_default(abk_keys *k)
{
	*k = (abk_keys){ { [ABK_OUT] = IN_L2, [ABK_IN] = IN_R2, [ABK_PREV] = IN_L1, [ABK_NEXT] = IN_R1 } };
}

bool abk_can(in_button b)
{
	return abk_name(b)[0] != 0;
}

const char *abk_name(in_button b)
{
	for (int i = 0; i < CANS; i++)
		if (CAN[i].b == b) return CAN[i].name;
	return "";
}

int abk_of(const abk_keys *k, in_button b)
{
	for (int i = 0; i < ABK_ACTS; i++)
		if (k->key[i] == b) return i;
	return -1;
}

bool abk_read(abk_keys *k, const char *text)
{
	abk_keys got;
	int n = 0;

	abk_default(k);
	while (text && *text) {
		size_t len = strcspn(text, " ");
		int i;

		for (i = 0; i < CANS; i++)
			if (strlen(CAN[i].name) == len && !memcmp(CAN[i].name, text, len)) break;
		if (i == CANS || n == ABK_ACTS) return false;
		for (int j = 0; j < n; j++)
			if (got.key[j] == CAN[i].b) return false;
		got.key[n++] = CAN[i].b;
		text += len;
		if (*text == ' ') text++;
	}
	if (n != ABK_ACTS) return false;
	*k = got;
	return true;
}

void abk_text(const abk_keys *k, char *out, size_t n)
{
	size_t at = 0;

	if (n) out[0] = 0;
	for (int i = 0; i < ABK_ACTS && at < n; i++)
		at += (size_t)snprintf(out + at, n - at, "%s%s", i ? " " : "", abk_name(k->key[i]));
}

void abk_give(abk_keys *k, abk_act act, in_button b)
{
	int other = abk_of(k, b);

	if (!abk_can(b) || act < 0 || act >= ABK_ACTS) return;
	if (other >= 0) k->key[other] = k->key[act];
	k->key[act] = b;
}
