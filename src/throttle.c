/* SPDX-License-Identifier: GPL-3.0-only */
/* Slow Down At's choices. See src/throttle.h. */
#include "throttle.h"

int throttle_choice(int tree_c, int i)
{
	if (tree_c <= 0 || i < 0 || i >= THROTTLE_CHOICES) return 0;
	return tree_c + i * THROTTLE_STEP_C;
}

int throttle_index(int tree_c, int c)
{
	int i;

	for (i = 0; i < THROTTLE_CHOICES; i++)
		if (tree_c > 0 && throttle_choice(tree_c, i) == c) return i;
	return -1;
}

int throttle_valid(int tree_c, int def_c, int saved)
{
	if (tree_c <= 0) return 0;
	if (throttle_index(tree_c, saved) >= 0) return saved;
	return throttle_index(tree_c, def_c) >= 0 ? def_c : tree_c;
}

int throttle_step(int tree_c, int c, int d)
{
	int i = throttle_index(tree_c, c);

	if (tree_c <= 0) return 0;
	if (i < 0) i = 0;
	i = (i + (d < 0 ? -1 : 1) + THROTTLE_CHOICES) % THROTTLE_CHOICES;
	return throttle_choice(tree_c, i);
}
