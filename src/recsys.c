/* SPDX-License-Identifier: GPL-3.0-only */
/* See recsys.h. */
#include "recsys.h"

#include <string.h>
#include <unistd.h>

#include "device/profile.h"
#include "platform.h"

bool recsys_any(void)
{
	const char *const *s = plat_profile()->rec_systems;

	return s && s[0];
}

recsys recsys_of(const char *tag)
{
	const char *const *s = plat_profile()->rec_systems;

	if (access(plat_flag(RECSYS_ALL_FLAG), F_OK) == 0) return RECSYS_ALL;
	if (!recsys_any()) return RECSYS_NONE;
	for (; *s; s++)
		if (!strcmp(*s, tag)) return RECSYS_ON;
	return RECSYS_OFF;
}
