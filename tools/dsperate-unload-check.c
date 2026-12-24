/* What a DS game leaves behind in a built DSperate core once it is unloaded
 * (mk/dsperate-unload-check.sh, which mk/build-dsperate.sh runs on each core
 * it builds).
 *
 * Diatom keeps the core loaded between games, so whatever a game leaves in it
 * stays until the handheld restarts. The JIT did: the wrapper's
 * retro_unload_game only detached it, which marks the game's translated
 * blocks dead and keeps their records and their code, until the 64 MiB code
 * arena or the block count filled up. On an R36S that was about 13 MB more
 * for each Mario Kart DS start (mk/patches/dsperate-lr-unload-jit.patch).
 *
 * This loads the core the way Diatom does, with the JIT, and plays the same
 * game six times on it: a ROM it writes itself whose ARM9 runs through 4096
 * one-branch blocks in a loop, each its own translation. After each game is
 * unloaded it reads the heap in use (mallinfo2) and how much of the JIT's
 * code arena is in memory (its rwx mapping in /proc/self/smaps). The first
 * game sets both: the heap the JIT's tables keep, the arena's pages one
 * game's code has touched. Every game after it plays the same ROM on the same
 * core, so it needs that again and must leave no more:
 *
 *   - the arena: not one page more than the first game left;
 *   - the heap: less than one JIT block's record more than the game before
 *     (a Block is a 432-byte chunk), where a game that kept its blocks keeps
 *     4096 of them. Not zero: DSperate's thread layout keeps the id of each
 *     thread it places (host_cores.cpp, g_placed), and the wrapper places
 *     its emulation thread at each game's first frame, 8 bytes a game, which
 *     the vector takes in doubling steps (32, 64, then 128 bytes by game 6).
 *
 * The heap is read with glibc's per-thread cache off and one malloc arena
 * (GLIBC_TUNABLES, set here before anything is allocated): a cached free
 * chunk counts as in use, and the worker threads' arenas come and go with
 * them, which moved the reading by up to 1 KB a game with nothing kept.
 * Without the patch each game left its 4096 blocks behind, 1.8 MB of heap and
 * 128 KB of the arena. Exit 0 when the five games after the first left
 * neither. */
#define _GNU_SOURCE
#include <dlfcn.h>
#include <malloc.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "libretro.h"

#define BLOCKS 4096   /* one-branch blocks in the ARM9's loop */
#define GAMES 6
#define FRAMES 30     /* a game's frames: every block is translated by then */
#define BLOCK_BYTES 432   /* one JIT Block's record on the heap, malloc's chunk */
#define TUNABLES "glibc.malloc.tcache_count=0:glibc.malloc.arena_max=1"

static char sysdir[512], savedir[512];
static int jit_off;

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	va_list a;

	(void)l;
	if (strstr(fmt, "no JIT")) jit_off = 1;
	va_start(a, fmt);
	printf("    core: ");
	vprintf(fmt, a);
	va_end(a);
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:   *(const char **)data = savedir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:     return true;
	case RETRO_ENVIRONMENT_SET_VARIABLES:        return true;
	case RETRO_ENVIRONMENT_SET_MEMORY_MAPS:      return true;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		/* the JIT, as Diatom runs the core: it is what a game left */
		if (!strcmp(v->key, "dsperate_jit")) { v->value = "enabled"; return true; }
		return false;
	}
	default: return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t p) { (void)d; (void)w; (void)h; (void)p; }
static void audio1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_(void) {}
static int16_t input(unsigned a, unsigned b, unsigned c, unsigned d) { (void)a; (void)b; (void)c; (void)d; return 0; }

static void put32(uint8_t *p, uint32_t v)
{
	p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24;
}

/* A card whose ARM9 runs BLOCKS one-word blocks, `b` to the next word, and
 * from the last back to the first; its ARM7 spins on one branch. A header,
 * the ARM9's code at 0x8000 (out of the secure area) loaded to main RAM, the
 * ARM7's at 0xD000 to its WRAM. DSperate's direct boot needs nothing else. */
static int write_rom(const char *path)
{
	static uint8_t rom[0xE000];
	FILE *f;
	int i;

	memcpy(rom, "ZYPEROS JIT ZJIT01", 18);
	put32(rom + 0x20, 0x8000);      put32(rom + 0x24, 0x02000000);
	put32(rom + 0x28, 0x02000000);  put32(rom + 0x2C, (BLOCKS + 1) * 4);
	put32(rom + 0x30, 0xD000);      put32(rom + 0x34, 0x037F8000);
	put32(rom + 0x38, 0x037F8000);  put32(rom + 0x3C, 0x10);
	put32(rom + 0x80, sizeof rom);  put32(rom + 0x84, 0x4000);
	for (i = 0; i < BLOCKS; i++)
		put32(rom + 0x8000 + 4 * i, 0xEAFFFFFF);   /* b to the next word */
	/* b back to the first: the offset counts from this word + 8 */
	put32(rom + 0x8000 + 4 * BLOCKS, 0xEA000000 | ((uint32_t)(-(BLOCKS + 2)) & 0xFFFFFF));
	for (i = 0; i < 4; i++)
		put32(rom + 0xD000 + 4 * i, 0xEAFFFFFE);   /* b . */
	f = fopen(path, "wb");
	if (!f || fwrite(rom, 1, sizeof rom, f) != sizeof rom) return -1;
	return fclose(f);
}

/* The JIT's code arena: the one private rwx mapping, 64 MiB. Its Rss in kB,
 * or -1 when there is none (no JIT ran). */
static long arena_kb(void)
{
	FILE *f = fopen("/proc/self/smaps", "r");
	char line[512], perms[8];
	long size = 0, rss, found = -1;
	int in = 0;

	if (!f) return -1;
	while (fgets(line, sizeof line, f)) {
		if (sscanf(line, "%*x-%*x %7s", perms) == 1 && strchr(line, '-') < strchr(line, ' ')) {
			in = !strcmp(perms, "rwxp");
			continue;
		}
		if (in && sscanf(line, "Size: %ld kB", &size) == 1) continue;
		if (in && size == 64 * 1024 && sscanf(line, "Rss: %ld kB", &rss) == 1) found = rss;
	}
	fclose(f);
	return found;
}

int main(int argc, char **argv)
{
	char rom[512];
	void *h;
	struct retro_game_info game;
	size_t heap[GAMES];
	long arena[GAMES];
	int g, i, fails = 0;

	if (argc != 3) {
		fprintf(stderr, "usage: %s core.so workdir\n", argv[0]);
		return 2;
	}
	/* glibc reads its tunables as the process starts: started again with
	 * them, once */
	if (!getenv("GLIBC_TUNABLES") || strcmp(getenv("GLIBC_TUNABLES"), TUNABLES)) {
		setenv("GLIBC_TUNABLES", TUNABLES, 1);
		execv("/proc/self/exe", argv);
		perror("execv");
		return 2;
	}
	snprintf(sysdir, sizeof sysdir, "%s/system", argv[2]);
	snprintf(savedir, sizeof savedir, "%s/saves", argv[2]);
	snprintf(rom, sizeof rom, "%s/jit.nds", argv[2]);
	mkdir(sysdir, 0755);   /* empty: FreeBIOS and a generated firmware */
	mkdir(savedir, 0755);
	if (write_rom(rom)) { perror(rom); return 2; }
	printf("what a DS game leaves in the loaded core, %d games of %d JIT blocks\n", GAMES, BLOCKS);
	/* The arena in 4 KB pages: with transparent huge pages one 2 MB page
	 * holds several games' code, and its Rss would not move. The handhelds'
	 * kernels have none. */
	if (prctl(PR_SET_THP_DISABLE, 1, 0, 0, 0)) { perror("PR_SET_THP_DISABLE"); return 2; }

	h = dlopen(argv[1], RTLD_NOW);
	if (!h) { printf("  FAIL dlopen: %s\n", dlerror()); return 1; }
#define SYM(ret, name, args) ret (*name)args = (ret (*)args)dlsym(h, #name); \
	if (!name) { printf("  FAIL no %s in the core\n", #name); return 1; }
	SYM(void, retro_set_environment, (retro_environment_t))
	SYM(void, retro_set_video_refresh, (retro_video_refresh_t))
	SYM(void, retro_set_audio_sample, (retro_audio_sample_t))
	SYM(void, retro_set_audio_sample_batch, (retro_audio_sample_batch_t))
	SYM(void, retro_set_input_poll, (retro_input_poll_t))
	SYM(void, retro_set_input_state, (retro_input_state_t))
	SYM(void, retro_init, (void))
	SYM(bool, retro_load_game, (const struct retro_game_info *))
	SYM(void, retro_run, (void))
	SYM(void, retro_unload_game, (void))

	retro_set_environment(env);
	retro_set_video_refresh(video);
	retro_set_audio_sample(audio1);
	retro_set_audio_sample_batch(audio);
	retro_set_input_poll(poll_);
	retro_set_input_state(input);
	retro_init();
	memset(&game, 0, sizeof game);
	game.path = rom;
	for (g = 0; g < GAMES; g++) {
		if (!retro_load_game(&game)) { printf("  FAIL the core did not load the ROM (game %d)\n", g + 1); return 1; }
		if (jit_off) { printf("  FAIL the core ran without its JIT: nothing to check\n"); return 1; }
		for (i = 0; i < FRAMES; i++) retro_run();
		retro_unload_game();
		heap[g] = mallinfo2().uordblks;
		arena[g] = arena_kb();
		if (arena[g] < 0) { printf("  FAIL no JIT code arena after game %d\n", g + 1); return 1; }
		printf("  game %d unloaded: heap in use %zu bytes, JIT arena in memory %ld kB\n", g + 1, heap[g], arena[g]);
	}
	for (g = 1; g < GAMES; g++) {
		if ((long)heap[g] - (long)heap[g - 1] >= BLOCK_BYTES) {
			printf("  FAIL game %d left %+ld bytes of heap: as much as a JIT block's record or more\n", g + 1,
			       (long)heap[g] - (long)heap[g - 1]);
			fails++;
		}
		if (arena[g] != arena[0]) {
			printf("  FAIL game %d left %+ld kB more of the JIT arena in memory\n", g + 1,
			       arena[g] - arena[g - 1]);
			fails++;
		}
	}
	if (!fails) printf("  ok   games 2 to %d left no JIT blocks on the heap (%+ld bytes in all) and no arena page\n",
	                   GAMES, (long)heap[GAMES - 1] - (long)heap[0]);
	printf(fails ? "%d FAILED\n" : "all ok\n", fails);
	return fails != 0;
}
