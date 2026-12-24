/* SPDX-License-Identifier: GPL-3.0-only */
/* A Game Boy Advance state's BIOS against the run's (src/gbabios.h) */
#include <stdio.h>
#include <string.h>

#include "gbabios.h"
#include "statepeek.h"

#define GBB_SIZE    16384u      /* GBA_SIZE_BIOS */
#define STATE_HEAD  0x60u       /* through PC */
#define AT_BIOS     4u
#define AT_PC       (0x20u + 15u * 4u)

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

bool gbb_state_bios(const char *state_path, uint32_t *sum, uint32_t *pc)
{
	uint8_t head[STATE_HEAD];
	char core[64];

	if (!state_path || !sum || !pc ||
	    sp_peek(state_path, head, sizeof head, core, sizeof core) < sizeof head)
		return false;
	/* mGBA's, and a Game Boy Advance one: GBASavestateMagic, 0x01000000,
	 * plus its version (a Game Boy state's is 0x00400000 and up) */
	if (strcmp(core, "mGBA") || head[3] != 0x01) return false;
	*sum = le32(head + AT_BIOS);
	*pc = le32(head + AT_PC);
	return true;
}

bool gbb_card_bios(const char *dir, uint32_t *sum)
{
	char path[1024];
	uint8_t buf[GBB_SIZE];
	FILE *f;
	size_t got, i;
	uint32_t s = 0;
	int extra;

	if (!dir || !sum) return false;
	if (snprintf(path, sizeof path, "%s/%s", dir, GBB_FILE_NAME) >= (int)sizeof path ||
	    !(f = fopen(path, "rb")))
		return false;
	got = fread(buf, 1, sizeof buf, f);
	extra = fgetc(f);
	fclose(f);
	/* GBALoadBIOS: exactly 16 KB, or "Incorrect BIOS size" */
	if (got != sizeof buf || extra != EOF) return false;
	/* GBAIsBIOS: the seven exception vectors, each a branch (0xEA) */
	for (i = 0; i < 7; i++)
		if (buf[4 * i + 3] != 0xEA || buf[4 * i + 2]) return false;
	for (i = 0; i < sizeof buf; i += 4) s += le32(buf + i);
	/* "Known broken GBA BIOS detected, disabling" */
	if (s == GBB_DEBUG) return false;
	*sum = s;
	return true;
}

gbb_run gbb_resume(uint32_t made, uint32_t pc, bool use_bios, bool file, uint32_t file_sum)
{
	bool in_bios = pc >= 0x20 && pc < GBB_SIZE, with_file = use_bios && file, refused;

	/* GBADeserialize's rule, the run's BIOS the file's or mGBA's own (never
	 * the official one's checksum) */
	if (with_file)
		refused = made != file_sum && in_bios && (made == GBB_OFFICIAL || file_sum == GBB_OFFICIAL);
	else
		refused = made == GBB_OFFICIAL && in_bios;
	if (!refused) return GBB_AS_IS;
	if (file && made == file_sum) return GBB_FILE;
	/* Made with mGBA's own BIOS, or with a file not on the card now that is
	 * not the official one: mGBA's own takes it */
	if (made != GBB_OFFICIAL) return GBB_BUILTIN;
	return GBB_REFUSED;
}
