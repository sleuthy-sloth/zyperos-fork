/* SPDX-License-Identifier: GPL-3.0-only */
/* A DS state's BIOS against the card's (src/dsbios.h) */
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "dsbios.h"
#include "statepeek.h"

#define HEAD_N    48u          /* through the BIOS's hash */
#define BIOS_AT   32u          /* in the payload: length 4, DSST 4, version 4, HEAD 4, size 4, code 4, ROM 8 */

#define FNV_BASIS 1469598103934665603ull
#define FNV_PRIME 1099511628211ull

bool dsb_state_bios(const char *state_path, uint64_t *id)
{
	uint8_t head[HEAD_N];
	int k;

	if (!state_path || !id || sp_peek(state_path, head, sizeof head, NULL, 0) < sizeof head) return false;
	if (memcmp(head + 4, "DSST", 4) || memcmp(head + 12, "HEAD", 4)) return false;
	*id = 0;
	for (k = 7; k >= 0; k--) *id = *id << 8 | head[BIOS_AT + (unsigned)k];
	return true;
}

/* A dump of exactly `size` bytes into the hash; false when it is not that */
static bool hash_dump(const char *path, size_t size, uint64_t *h)
{
	uint8_t buf[16384];
	FILE *f = fopen(path, "rb");
	size_t got, i;
	int extra;

	if (!f) return false;
	got = fread(buf, 1, size, f);
	extra = fgetc(f);
	fclose(f);
	if (got != size || extra != EOF) return false;
	for (i = 0; i < size; i++) *h = (*h ^ buf[i]) * FNV_PRIME;
	return true;
}

bool dsb_card_bios(const char *dir, uint64_t *id, bool *dumps)
{
	char p9[1024], p7[1024];
	bool have9, have7;
	uint64_t h = FNV_BASIS;

	if (!dir || !id) return false;
	snprintf(p9, sizeof p9, "%s/bios9.bin", dir);
	snprintf(p7, sizeof p7, "%s/bios7.bin", dir);
	/* There as DSperate's wrapper finds it: a file it can open */
	have9 = access(p9, R_OK) == 0;
	have7 = access(p7, R_OK) == 0;
	if (dumps) *dumps = have9 && have7;
	if (!have9 && !have7) {
		*id = DSB_FREEBIOS;
		return true;
	}
	if (have9 != have7 || !hash_dump(p9, 4096, &h) || !hash_dump(p7, 16384, &h)) return false;
	*id = h;
	return true;
}
