/* SPDX-License-Identifier: GPL-3.0-only */
/* A Game Boy Advance state's BIOS against the run's (src/gbabios.h), on
 * this computer, with states made as Diatom makes them
 * (diatom/src/statefile.c, LZ4 and all):
 *
 *   - the BIOS's checksum and PC an mGBA state was made with read back,
 *     packed (version 2, LZ4) and not (version 1, and version 2 raw);
 *   - not one: another core's state, a Game Boy one of mGBA's, one cut
 *     short, a file that is no state;
 *   - the card's gba_bios.bin as mGBA loads it: 16 KB, its seven vectors
 *     branches, its checksum the sum of its words; none when it is not
 *     there, of another size, no BIOS by its vectors, or the broken one;
 *   - what a resume needs, by GBADeserialize's rule (libretro/mgba
 *     e31759b, src/gba/serialize.c): The Minish Cap's on a Brick on 1.1.2
 *     (made with mGBA's own BIOS B6FA50C5 at PC in the BIOS, the official
 *     one put in after) on mGBA's own again, and every other way round.
 *
 *   build-native/gbabios-check */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../diatom/src/statefile.h"
#include "../src/gbabios.h"

static int failures, checks;

#define CHECK(c, ...) do { \
	checks++; \
	if (!(c)) { \
		failures++; \
		fprintf(stderr, "FAIL %s:%d: ", __FILE__, __LINE__); \
		fprintf(stderr, __VA_ARGS__); \
		fputc('\n', stderr); \
	} \
} while (0)

#define HLE      0xB6FA50C5u    /* mGBA e31759b's own BIOS (src/gba/hle-bios.c) */
#define DS_BIOS  0xBAAE1880u    /* GBA_DS_BIOS_CHECKSUM */
#define IN_BIOS  0x000001F8u    /* the PC of a real state, Mario Kart: Super Circuit on an R36S */
#define IN_ROM   0x08000ABCu

static char scratch[256];

static void put32(unsigned char *p, uint32_t v)
{
	int k;

	for (k = 0; k < 4; k++) p[k] = (unsigned char)(v >> (8 * k));
}

/* An mGBA state as retro_serialize gives it (GBASerializedState first:
 * its magic, the BIOS's checksum, the ROM's CRC, the title, the
 * registers; zeros and a pattern after, as a real one is), in a Diatom
 * state file of `core`: version 2 packed, version 2 raw, or version 1 */
static void make_state(const char *path, const char *core, uint32_t magic, uint32_t bios,
                       uint32_t pc, int how)
{
	size_t n = 405568, len;
	unsigned char *payload = calloc(1, n), *file;
	FILE *f;

	put32(payload, magic);
	put32(payload + 4, bios);
	put32(payload + 8, 0xED316E37u);
	memcpy(payload + 0x10, "MARIO KART\0\0AMKE", 16);
	put32(payload + 0x20 + 13 * 4, 0x03007F00u);     /* SP */
	put32(payload + 0x20 + 15 * 4, pc);
	for (len = 0x200; len < 6000; len++) payload[len] = (unsigned char)(len * 31);
	file = malloc(SF_HEADER + n);
	sf_header(file, core, "0.11.0", n);
	memcpy(file + SF_HEADER, payload, n);
	len = SF_HEADER + n;
	if (how == 2) file = sf_pack(file, &len);
	f = fopen(path, "wb");
	if (how == 1) {
		/* version 1: the 112 bytes before the codec, the bytes as they are */
		memcpy(file + 8, &(uint32_t){ 1 }, 4);
		fwrite(file, 1, 112, f);
		fwrite(payload, 1, n, f);
	} else
		fwrite(file, 1, len, f);
	fclose(f);
	free(file);
	free(payload);
}

/* A BIOS file in `dir` of `n` bytes: its seven vectors branches when
 * `vectors`, a pattern after, its last word set so the words sum to
 * `sum` when `sum` is not 0; the sum it has */
static uint32_t make_bios(const char *dir, size_t n, bool vectors, uint32_t sum)
{
	char p[512];
	unsigned char *b = calloc(1, n > 4 ? n : 4);
	uint32_t s = 0;
	size_t i;
	FILE *f;

	for (i = 0; i < n; i++) b[i] = (unsigned char)((i * 13 + 5) & 0xFF);
	if (vectors)
		for (i = 0; i < 7; i++) {
			b[4 * i + 3] = 0xEA;
			b[4 * i + 2] = 0;
		}
	for (i = 0; i + 4 <= n; i += 4)
		s += (uint32_t)b[i] | (uint32_t)b[i + 1] << 8 | (uint32_t)b[i + 2] << 16 | (uint32_t)b[i + 3] << 24;
	if (sum && n >= 4) {
		uint32_t last = (uint32_t)b[n - 4] | (uint32_t)b[n - 3] << 8 | (uint32_t)b[n - 2] << 16 |
		                (uint32_t)b[n - 1] << 24;

		put32(b + n - 4, last + (sum - s));
		s = sum;
	}
	snprintf(p, sizeof p, "%s/%s", dir, GBB_FILE_NAME);
	f = fopen(p, "wb");
	fwrite(b, 1, n, f);
	fclose(f);
	free(b);
	return s;
}

static const char *run_name(gbb_run r)
{
	return r == GBB_AS_IS ? "as is" : r == GBB_FILE ? "the file" : r == GBB_BUILTIN ? "mGBA's own" : "refused";
}

int main(void)
{
	char st[sizeof scratch + sizeof "/game.auto.state"], bios[sizeof scratch + sizeof "/Bios"],
	     p[sizeof scratch + sizeof "/none.state"];
	uint32_t sum = 0, pc = 0, file = 0;
	int how;

	snprintf(scratch, sizeof scratch, "/tmp/zyperos-gbabios-check-XXXXXX");
	if (!mkdtemp(scratch)) return 2;
	snprintf(st, sizeof st, "%s/game.auto.state", scratch);
	snprintf(bios, sizeof bios, "%s/Bios", scratch);
	mkdir(bios, 0755);

	/* The state's */
	for (how = 0; how < 3; how++) {
		make_state(st, "mGBA", 0x0100000Bu, HLE, IN_BIOS, how);
		sum = pc = 0;
		CHECK(gbb_state_bios(st, &sum, &pc) && sum == HLE && pc == IN_BIOS,
		      "%s: the BIOS and the PC read back, got %08X at %08X",
		      how == 2 ? "packed" : how == 1 ? "version 1" : "version 2 raw", (unsigned)sum, (unsigned)pc);
	}
	{
		struct stat s;

		make_state(st, "mGBA", 0x0100000Bu, GBB_OFFICIAL, IN_ROM, 2);
		stat(st, &s);
		CHECK(s.st_size < 100000 && gbb_state_bios(st, &sum, &pc) && sum == GBB_OFFICIAL && pc == IN_ROM,
		      "a packed state's (%lld bytes): the official BIOS, the CPU in the game", (long long)s.st_size);
	}
	make_state(st, "gpSP", 0x0100000Bu, HLE, IN_BIOS, 2);
	CHECK(!gbb_state_bios(st, &sum, &pc), "gpSP's state: not one");
	make_state(st, "mGBA", 0x00400002u, HLE, IN_BIOS, 2);
	CHECK(!gbb_state_bios(st, &sum, &pc), "a Game Boy state of mGBA's: not one");
	{
		FILE *f = fopen(st, "wb");

		fputs("DIATOMST", f);
		fclose(f);
		CHECK(!gbb_state_bios(st, &sum, &pc), "a state cut short: not one");
		f = fopen(st, "wb");
		fputs("not a state at all, but long enough to read a header out of, and then some more bytes "
		      "for good measure, past the hundred and twenty that a header is", f);
		fclose(f);
		CHECK(!gbb_state_bios(st, &sum, &pc), "not a Diatom state");
	}
	snprintf(p, sizeof p, "%s/none.state", scratch);
	CHECK(!gbb_state_bios(p, &sum, &pc), "no file");

	/* The card's */
	CHECK(!gbb_card_bios(bios, &file), "no gba_bios.bin: mGBA's own");
	sum = make_bios(bios, 16384, true, 0);
	CHECK(gbb_card_bios(bios, &file) && file == sum, "a BIOS: its words' sum, got %08X", (unsigned)file);
	make_bios(bios, 16384, true, GBB_OFFICIAL);
	CHECK(gbb_card_bios(bios, &file) && file == GBB_OFFICIAL, "one that sums to the official one's");
	make_bios(bios, 16000, true, 0);
	CHECK(!gbb_card_bios(bios, &file), "another size: mGBA's own (\"Incorrect BIOS size\")");
	make_bios(bios, 16388, true, 0);
	CHECK(!gbb_card_bios(bios, &file), "a longer one: mGBA's own");
	make_bios(bios, 16384, false, 0);
	CHECK(!gbb_card_bios(bios, &file), "no BIOS by its vectors (GBAIsBIOS): mGBA's own");
	make_bios(bios, 16384, true, GBB_DEBUG);
	CHECK(!gbb_card_bios(bios, &file), "the broken one mGBA will not run: mGBA's own");

	/* What a resume needs: made, PC, Use BIOS, the file there and its sum */
	{
		static const struct {
			uint32_t made, pc;
			bool use, file;
			uint32_t sum;
			gbb_run want;
			const char *what;
		} T[] = {
			{ HLE, IN_BIOS, true, true, GBB_OFFICIAL, GBB_BUILTIN,
			  "The Minish Cap on the Brick: made with mGBA's own, the official one put in after" },
			{ HLE, IN_ROM, true, true, GBB_OFFICIAL, GBB_AS_IS,
			  "the same, made with the CPU in the game: mGBA takes it with the file" },
			{ GBB_OFFICIAL, IN_BIOS, true, true, GBB_OFFICIAL, GBB_AS_IS, "made with the file it has" },
			{ GBB_OFFICIAL, IN_BIOS, true, false, 0, GBB_REFUSED, "made with the official one, none now" },
			{ GBB_OFFICIAL, IN_ROM, true, false, 0, GBB_AS_IS, "  ...the CPU in the game: mGBA takes it" },
			{ GBB_OFFICIAL, IN_BIOS, false, true, GBB_OFFICIAL, GBB_FILE,
			  "made with the file, Use BIOS turned off since: on for it" },
			{ HLE, IN_BIOS, true, false, 0, GBB_AS_IS, "made with mGBA's own, none now either" },
			{ HLE, IN_BIOS, false, true, GBB_OFFICIAL, GBB_AS_IS, "made with mGBA's own, Use BIOS off" },
			{ DS_BIOS, IN_BIOS, true, true, GBB_OFFICIAL, GBB_BUILTIN,
			  "made with a DS's GBA BIOS, the official one now: mGBA's own takes it" },
			{ GBB_OFFICIAL, IN_BIOS, true, true, DS_BIOS, GBB_REFUSED,
			  "made with the official one, a DS's now: no run takes it" },
			{ DS_BIOS, IN_BIOS, true, true, DS_BIOS, GBB_AS_IS, "made with the DS's it has" },
			{ DS_BIOS, IN_BIOS, true, true, 0x12345678u, GBB_AS_IS,
			  "two BIOSes, neither the official one: mGBA only warns" },
			{ GBB_OFFICIAL, 0x1F, true, false, 0, GBB_AS_IS, "PC 0x1F: below the BIOS's code" },
			{ GBB_OFFICIAL, 0x20, true, false, 0, GBB_REFUSED, "PC 0x20: in it" },
			{ GBB_OFFICIAL, 0x3FFF, true, false, 0, GBB_REFUSED, "PC 0x3FFF: in it" },
			{ GBB_OFFICIAL, 0x4000, true, false, 0, GBB_AS_IS, "PC 0x4000: past it" },
		};
		size_t i;

		for (i = 0; i < sizeof T / sizeof T[0]; i++) {
			gbb_run r = gbb_resume(T[i].made, T[i].pc, T[i].use, T[i].file, T[i].sum);

			CHECK(r == T[i].want, "%s: %s, wanted %s", T[i].what, run_name(r), run_name(T[i].want));
		}
	}

	{
		char cmd[300];

		snprintf(cmd, sizeof cmd, "rm -rf '%s'", scratch);
		if (system(cmd)) { }
	}
	if (failures) {
		fprintf(stderr, "gbabios-check: %d of %d failed\n", failures, checks);
		return 1;
	}
	printf("gbabios-check: %d checks passed\n", checks);
	return 0;
}
