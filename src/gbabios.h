/* SPDX-License-Identifier: GPL-3.0-only */
/* Whether a Game Boy Advance game's resume loads with the BIOS this run
 * gives mGBA, and which BIOS the run needs for it to.
 *
 * mGBA (libretro/mgba e31759b, src/gba/serialize.c, GBADeserialize) keeps
 * in each save state the checksum of the BIOS it was made with: the sum of
 * the BIOS's 32-bit words, 0xBAAE187F for the official one, B6FA50C5 for
 * mGBA's own (src/gba/hle-bios.c), which it runs when Bios/ has no
 * gba_bios.bin or Use BIOS is off. A state made with another BIOS than the
 * run's is refused when either of the two is the official one and the CPU
 * was inside the BIOS (PC 0x20 up to 0x4000) when it was made, which most
 * are: a game waits for the next frame in the BIOS. Diatom then starts the
 * game from its battery save, nothing said, and writes its new auto state
 * over the one refused. A TrimUI Brick on 1.1.2 (2026-12-19) lost The
 * Minish Cap's resume and its four save slots so, gba_bios.bin put in
 * after they were made ("expected BAAE187F, got B6FA50C5"), as the guide
 * says to for the boot animation.
 *
 * So the launcher reads the BIOS a state was made with, and the run takes
 * the same one: Use BIOS on for a state made with the card's gba_bios.bin,
 * off for one made with mGBA's own, for that run only; the next start
 * from the beginning is the player's own again. A state made with the
 * official BIOS on a card that has none to give is not handed to Diatom:
 * the game starts from its own save, and the start says why over the
 * game (src/launch_screen.c), as a DS game's does (src/dsbios.h).
 *
 * The state's file is Diatom's (diatom/src/statefile.h), mGBA's bytes in
 * it as retro_serialize gives them: its GBASerializedState first, "the
 * version magic" (0x01000000 and its version) at 0, the BIOS's checksum
 * at 4 and the CPU's registers from 0x20, PC the sixteenth (0x5C). A
 * Game Boy state of mGBA's starts with another magic and is not looked at.
 *
 * Plain C, no SDL: tools/gbabios-check.c holds it. */
#ifndef ZYPEROS_GBABIOS_H
#define ZYPEROS_GBABIOS_H

#include <stdbool.h>
#include <stdint.h>

#define GBB_FILE_NAME    "gba_bios.bin"
/* The core option, ON (the core's default) or OFF */
#define GBB_USE_BIOS_KEY "mgba_use_bios"
/* mGBA's include/mgba/internal/gba/bios.h: the official BIOS, and the
 * broken one it will not run */
#define GBB_OFFICIAL  0xBAAE187Fu
#define GBB_DEBUG     0x242CEF81u

/* The BIOS an mGBA Game Boy Advance state in a Diatom state file was made
 * with (`sum`) and where the CPU was then (`pc`). False when it is not one,
 * or cannot be read. */
bool gbb_state_bios(const char *state_path, uint32_t *sum, uint32_t *pc);

/* The BIOS mGBA would load from the card's Bios/ (`dir`), as the core does
 * (src/platform/libretro/libretro.c, src/gba/gba.c): gba_bios.bin there,
 * 16 KB, a BIOS by its first seven vectors (GBAIsBIOS) and not the broken
 * one; its checksum in `sum`. False when mGBA runs its own instead. */
bool gbb_card_bios(const char *dir, uint32_t *sum);

typedef enum {
	GBB_AS_IS,      /* the run's BIOS takes the state */
	GBB_FILE,       /* made with the card's gba_bios.bin: Use BIOS on */
	GBB_BUILTIN,    /* made with mGBA's own BIOS: Use BIOS off */
	GBB_REFUSED,    /* made with the official BIOS, which the card has not:
	                 * the game from its own save */
} gbb_run;

/* What a resume made with `made` (the CPU at `pc`) needs, the run giving
 * gba_bios.bin when `use_bios` (the player's Use BIOS) and `file` (it
 * loads, its checksum `file_sum`), mGBA's own BIOS otherwise */
gbb_run gbb_resume(uint32_t made, uint32_t pc, bool use_bios, bool file, uint32_t file_sum);

#endif
