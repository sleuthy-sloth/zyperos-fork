/* SPDX-License-Identifier: GPL-3.0-only */
/* A built FreeJ2ME-Plus lets its Java app be saved: what Diatom asks of it
 * around a save state (diatom/src/procstate.c), without the saving, which
 * needs CRIU and a kernel that has checkpoints (mk/freej2me-states-check.sh,
 * which mk/build-freej2me.sh runs on what it builds).
 *
 * It runs KeyProbe (tools/freej2me-repeat-check/KeyProbe.java), which counts
 * the keys a game gets and times them, and holds the core to:
 *
 *   - retro_freej2me_let_go answers, names the app's process and the folder
 *     of the game's records;
 *   - the app then has nothing open that a saved process could not come back
 *     with: its two pipes, and files it only reads. A log or a sound device
 *     left open is a state that does not load;
 *   - after retro_freej2me_go_on the game plays on, a tap one press and one
 *     release, twice over;
 *   - the game's clock stood still in between: a key held over a gap of
 *     GAP_MS is, to the game, not held for that long.
 *
 *   freej2me-states-check CORE.so SYSDIR SAVEDIR GAME.jar
 *
 * Exit 0 when all hold. */
#define _GNU_SOURCE
#include <dirent.h>
#include <dlfcn.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "libretro.h"

#define MARKER   0x12AB34u
#define FRAME_NS 16666667L
#define GAP_MS   3000

static const char *sysdir, *savedir;
static int fails, down;
static uint32_t sq[5];          /* the five squares KeyProbe paints */

static void check(int ok, const char *fmt, ...)
{
	va_list a;

	printf(ok ? "  ok   " : "  FAIL ");
	va_start(a, fmt);
	vprintf(fmt, a);
	va_end(a);
	printf("\n");
	if (!ok) fails++;
}

static void core_log(enum retro_log_level l, const char *fmt, ...)
{
	va_list a;

	if (l < RETRO_LOG_WARN) return;
	va_start(a, fmt);
	vprintf(fmt, a);
	va_end(a);
}

static bool env(unsigned cmd, void *data)
{
	switch (cmd) {
	case RETRO_ENVIRONMENT_GET_SYSTEM_DIRECTORY: *(const char **)data = sysdir; return true;
	case RETRO_ENVIRONMENT_GET_SAVE_DIRECTORY:   *(const char **)data = savedir; return true;
	case RETRO_ENVIRONMENT_SET_PIXEL_FORMAT:
		return *(const enum retro_pixel_format *)data == RETRO_PIXEL_FORMAT_XRGB8888;
	case RETRO_ENVIRONMENT_GET_LOG_INTERFACE:
		((struct retro_log_callback *)data)->log = core_log;
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE_UPDATE:
		*(bool *)data = false;
		return true;
	case RETRO_ENVIRONMENT_SET_MESSAGE_EXT:
	case RETRO_ENVIRONMENT_SET_VARIABLES:
	case RETRO_ENVIRONMENT_SET_KEYBOARD_CALLBACK:
	case RETRO_ENVIRONMENT_SET_GEOMETRY:
	case RETRO_ENVIRONMENT_SET_SYSTEM_AV_INFO:
	case RETRO_ENVIRONMENT_SET_INPUT_DESCRIPTORS:
	case RETRO_ENVIRONMENT_SET_CONTROLLER_INFO:
		return true;
	case RETRO_ENVIRONMENT_GET_VARIABLE: {
		struct retro_variable *v = data;

		if (!strcmp(v->key, "freej2me_resolution")) { v->value = "240x320"; return true; }
		if (!strcmp(v->key, "freej2me_backlightcolor")) { v->value = "Disabled"; return true; }
		return false;
	}
	default: return false;
	}
}

static void video(const void *d, unsigned w, unsigned h, size_t pitch)
{
	if (!d || w < 40 || h < 8) return;
	for (int i = 0; i < 5; i++)
		sq[i] = ((const uint32_t *)((const uint8_t *)d + 3 * pitch))[i * 8 + 3] & 0xFFFFFF;
}
static void audio1(int16_t l, int16_t r) { (void)l; (void)r; }
static size_t audio(const int16_t *d, size_t f) { (void)d; return f; }
static void poll_(void) {}
static int16_t input(unsigned port, unsigned dev, unsigned idx, unsigned id)
{
	(void)idx;
	return port == 0 && dev == RETRO_DEVICE_JOYPAD && id == RETRO_DEVICE_ID_JOYPAD_DOWN && down;
}

static void (*core_run)(void);

static double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * 1e3 + t.tv_nsec / 1e6;
}

/* n frames at 60 Hz, from now */
static void frames(int n)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	while (n-- > 0) {
		core_run();
		t.tv_nsec += FRAME_NS;
		if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }
		clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &t, NULL);
	}
}

/* What process pid has open that a saved one could not come back with, said;
 * how many */
static int left_open(int pid)
{
	char dir[64], path[320], to[1024], line[128];
	DIR *d;
	struct dirent *e;
	int bad = 0;

	snprintf(dir, sizeof dir, "/proc/%d/fd", pid);
	d = opendir(dir);
	if (!d) { printf("  no %s\n", dir); return 1; }
	while ((e = readdir(d))) {
		unsigned flags = 0;
		ssize_t n;
		FILE *f;

		if (e->d_name[0] == '.') continue;
		snprintf(path, sizeof path, "%s/%s", dir, e->d_name);
		n = readlink(path, to, sizeof to - 1);
		if (n < 0) continue;
		to[n] = '\0';
		if (atoi(e->d_name) <= 2) continue; /* the two pipes, and the frontend's own log */
		snprintf(path, sizeof path, "/proc/%d/fdinfo/%s", pid, e->d_name);
		if ((f = fopen(path, "r"))) {
			while (fgets(line, sizeof line, f)) sscanf(line, "flags: %o", &flags);
			fclose(f);
		}
		if (to[0] == '/' && strncmp(to, "/dev/", 5) && (flags & O_ACCMODE) == O_RDONLY) continue;
		if (!strcmp(to, "/dev/random") || !strcmp(to, "/dev/urandom")) continue;
		printf("  open: %s %s\n", e->d_name, to);
		bad++;
	}
	closedir(d);
	return bad;
}

int main(int argc, char **argv)
{
	bool (*let_go)(int, int *, char *, size_t);
	void (*go_on)(void);
	struct retro_game_info game = {0};
	char records[1024];
	void *h;
	double start;

	if (argc != 5) {
		fprintf(stderr, "usage: %s CORE.so SYSDIR SAVEDIR GAME.jar\n", argv[0]);
		return 2;
	}
	sysdir = argv[2];
	savedir = argv[3];
	setvbuf(stdout, NULL, _IOLBF, 0);
	h = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
	if (!h) { fprintf(stderr, "%s\n", dlerror()); return 1; }
#define SYM(n) ((typeof(&n))dlsym(h, #n))
	*(void **)&let_go = dlsym(h, "retro_freej2me_let_go");
	*(void **)&go_on = dlsym(h, "retro_freej2me_go_on");
	check(let_go && go_on && dlsym(h, "retro_freej2me_take_up"), "the core has let_go, go_on and take_up");
	if (fails) return 1;
	SYM(retro_set_environment)(env);
	SYM(retro_set_video_refresh)(video);
	SYM(retro_set_audio_sample)(audio1);
	SYM(retro_set_audio_sample_batch)(audio);
	SYM(retro_set_input_poll)(poll_);
	SYM(retro_set_input_state)(input);
	SYM(retro_init)();
	game.path = argv[4];
	if (!SYM(retro_load_game)(&game)) { printf("  FAIL the core took no game\n"); return 1; }
	core_run = SYM(retro_run);
	start = now_ms();
	while (sq[0] != MARKER && now_ms() - start < 60000) frames(1);
	check(sq[0] == MARKER, "KeyProbe is up, after %.1f s", (now_ms() - start) / 1e3);
	if (fails) return 1;
	frames(30);

	for (int i = 0; i < 2; i++) {
		uint32_t was = sq[1];
		int pid = 0;
		double t = now_ms();
		bool ok;

		records[0] = '\0';
		ok = let_go(5000, &pid, records, sizeof records);
		check(ok && pid > 0, "let go %d: the app answers in %.0f ms", i + 1, now_ms() - t);
		check(ok && records[0], "its records are in %s", records);
		if (pid > 0) check(!left_open(pid), "it has nothing open that a saved process cannot have");
		go_on();
		frames(30);
		down = 1; frames(6);
		down = 0; frames(30);
		check((sq[1] >> 16) == ((was >> 16) + 1) % 256 && ((sq[1] >> 8) & 0xFF) == (((was >> 8) & 0xFF) + 1) % 256,
		      "it plays on: a tap is one press and one release");
	}

	/* A key down over the gap: the last repeat, on the game's own clock */
	{
		int pid;

		down = 1; frames(40);
		check(let_go(5000, &pid, records, sizeof records), "let go with a key held");
		usleep(GAP_MS * 1000);
		go_on();
		frames(40);
		down = 0; frames(30);
		check(sq[4] != 0xFFFFFF && sq[4] > 500 && sq[4] < GAP_MS,
		      "the game's clock stood still over a gap of %d ms (held for %u ms, to the game)", GAP_MS, sq[4]);
	}

	SYM(retro_unload_game)();
	SYM(retro_deinit)();
	printf(fails ? "freej2me-states-check: %d FAILED\n" : "freej2me-states-check: all hold\n", fails);
	return fails ? 1 : 0;
}
