/* SPDX-License-Identifier: GPL-3.0-only */
/* A video beside MP4's queue (src/mp4c.h, mp4c_aside), which Album's viewer
 * plays a recording by: src/mp4c.c against a stand-in for its daemon on a
 * socket of the check's own, in FOLDER. What was playing comes back where it
 * was.
 *
 *     mp4aside-check FOLDER */
#include "../src/mp4c.h"
#include "../src/mp4lib.h"
#include "../src/platform.h"

#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

static int fails, checks;

static void ck(int ok, const char *what)
{
	checks++;
	if (!ok) { printf("  FAIL %s\n", what); fails++; }
}

/* ---- what mp4c.c needs of the launcher ---- */

static unsigned g_ms = 1000;
unsigned plat_now_ms(void) { return g_ms; }
bool plat_spawn_detached(char *const argv[], const char *const envkv[], const char *workdir)
{
	(void)argv; (void)envkv; (void)workdir;
	return true;
}
void ml_track_name(const char *file, char *out, int n) { snprintf(out, (size_t)n, "%s", file); }

/* ---- the daemon ---- */

static int g_ls = -1, g_c = -1;
static char g_in[8192], g_file[512], g_said[8192];
static size_t g_have;
static const char *g_state = "stopped";
static double g_at;

static void say(const char *l)
{
	if (g_c >= 0 && send(g_c, l, strlen(l), 0) < 0) return;
}

static void state(void)
{
	char l[700];

	snprintf(l, sizeof l, "STATE\tstate=%s\tpath=%s\nPOS\tat=%.1f\tlen=100.0\n", g_state, g_file, g_at);
	say(l);
}

static void heard(const char *l)
{
	const char *at = strstr(l, "\tat="), *path = strstr(l, "path=");

	/* What is asked of it as it connects is not what this is about */
	if (!strncmp(l, "SINK", 4) || !strncmp(l, "CHANNELS", 8) || !strncmp(l, "VIDEO", 5) || !strncmp(l, "BANDS", 5)) return;
	snprintf(g_said + strlen(g_said), sizeof g_said - strlen(g_said), "%s\n", l);
	if (!strncmp(l, "PLAY", 4) && path) {
		snprintf(g_file, sizeof g_file, "%.*s", (int)strcspn(path + 5, "\t"), path + 5);
		g_at = at ? atof(at + 4) : 0;
		g_state = strstr(l, "\tpaused=1") ? "paused" : "playing";
		state();
	} else if (!strcmp(l, "PAUSE") || !strcmp(l, "RESUME") || !strcmp(l, "STOP")) {
		g_state = l[0] == 'P' ? "paused" : l[0] == 'R' ? "playing" : "stopped";
		state();
	}
}

static void daemon_step(void)
{
	int c = accept(g_ls, NULL, NULL);
	ssize_t k;
	char *nl;

	if (c >= 0) {
		if (g_c >= 0) close(g_c);
		g_c = c;
		fcntl(c, F_SETFL, O_NONBLOCK);
		g_have = 0;
		say("READY\tproto=7\n");
		state();
		say("SINK\tdevice=default\n");
	}
	while (g_c >= 0 && (k = recv(g_c, g_in + g_have, sizeof g_in - 1 - g_have, 0)) > 0) {
		g_have += (size_t)k;
		g_in[g_have] = '\0';
		while ((nl = strchr(g_in, '\n'))) {
			*nl = '\0';
			heard(g_in);
			g_have -= (size_t)(nl + 1 - g_in);
			memmove(g_in, nl + 1, g_have + 1);
		}
	}
}

static void turn(void)
{
	for (int i = 0; i < 20; i++) {
		mp4c_poll();
		daemon_step();
		g_ms += 5;
	}
}

static void ends(void)
{
	char l[700];

	snprintf(l, sizeof l, "END\tpath=%s\n", g_file);
	g_state = "stopped";
	say(l);
	state();
	turn();
}

static bool asked(const char *what)
{
	const bool there = strstr(g_said, what) != NULL;

	if (!there) printf("       not said: %s; said: %s\n", what, g_said);
	g_said[0] = '\0';
	return there;
}

int main(int argc, char **argv)
{
	static const char *const SONGS[] = { "Music/A/01.mp3", "Music/A/02.mp3", "Music/A/03.mp3" };
	struct sockaddr_un sa = { .sun_family = AF_UNIX };

	if (argc != 2) return 2;
	signal(SIGPIPE, SIG_IGN);      /* the daemon's word to a client that has gone */
	snprintf(sa.sun_path, sizeof sa.sun_path, "%s/mp4aside.sock", argv[1]);
	setenv("ZYPEROS_MP4_SOCKET", sa.sun_path, 1);
	g_ls = socket(AF_UNIX, SOCK_STREAM, 0);
	if (bind(g_ls, (struct sockaddr *)&sa, sizeof sa) != 0 || listen(g_ls, 4) != 0) { perror("socket"); return 1; }
	fcntl(g_ls, F_SETFL, O_NONBLOCK);
	mp4c_init("/nothing", "/card");
	mp4c_set_video_mode(MUQ_REPEAT_ONE);

	/* Nothing before it */
	mp4c_aside("Screenshots/SNES/a.mp4");
	ck(mp4c_aside_on() && (mp4c_waiting() || mp4c_playing()), "a video is asked for");
	turn();
	ck(asked("PLAY\tpath=/card/Screenshots/SNES/a.mp4"), "and plays");
	ck(mp4c_playing() && !mp4c_waiting() && mp4c_is_videos(), "as a video");
	mp4c_toggle();
	turn();
	ck(asked("PAUSE") && mp4c_now()->state == MU_PAUSED, "held");
	mp4c_toggle();
	turn();
	ck(asked("RESUME") && mp4c_playing(), "and on");
	ends();
	ck(!mp4c_playing() && !mp4c_waiting() && mp4c_now()->state == MU_STOPPED && !strstr(g_said, "PLAY"),
	   "at its end it stops, whatever Repeat says");
	mp4c_aside_end();
	turn();
	ck(!mp4c_aside_on() && !mp4c_heard() && !mp4c_track(0) && !strstr(g_said, "PLAY"), "nothing was playing, and nothing is");
	ck(asked("STOP") && !strcmp(g_state, "stopped"), "the daemon is told to stop");
	/* Left in its middle, the same: never a video heard with no screen */
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	mp4c_aside_end();
	turn();
	ck(!strcmp(g_state, "stopped") && !mp4c_heard(), "left in its middle it stops too");
	ck(mp4c_video_mode() == MUQ_REPEAT_ONE, "Repeat is as it was set");
	g_said[0] = '\0';

	/* A song in its middle */
	mp4c_play(SONGS, 3, 1, 0, false, 1.0, "An Artist", "An Album");
	turn();
	g_at = 42;
	state();
	turn();
	g_said[0] = '\0';
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	ck(asked("PLAY\tpath=/card/Screenshots/SNES/a.mp4\tat=0.0") && !strcmp(mp4c_track(0), "Screenshots/SNES/a.mp4") && !mp4c_track(1),
	   "over music, the video alone");
	mp4c_aside("Screenshots/SNES/b.mp4");
	turn();
	ck(asked("PLAY\tpath=/card/Screenshots/SNES/b.mp4"), "another in its place");
	mp4c_aside_end();
	turn();
	ck(!strcmp(g_file, "/card/Music/A/02.mp3"), "the video makes way");
	ck(mp4c_playing() && !strcmp(mp4c_path(), "Music/A/02.mp3") && mp4c_track(2) && !strcmp(mp4c_track(2), "Music/A/03.mp3") &&
	   !mp4c_is_videos(), "and the album is back, on its song");
	ck(fabs(g_at - 42) < 2, "where it was in it");
	ck(!strcmp(mp4c_now()->artist, "An Artist"), "with its names");
	ends();
	ck(!strcmp(g_file, "/card/Music/A/03.mp3") && mp4c_playing(), "and goes on to the next");

	/* A song that was paused */
	mp4c_toggle();
	turn();
	g_said[0] = '\0';
	mp4c_aside("Screenshots/SNES/a.mp4");
	turn();
	mp4c_aside_end();
	turn();
	ck(asked("\tpaused=1") && mp4c_now()->state == MU_PAUSED && !mp4c_playing() && !strcmp(mp4c_path(), "Music/A/03.mp3"),
	   "a paused song is back, paused");
	mp4c_aside_end();
	turn();
	ck(!strstr(g_said, "STOP"), "an end with none on does nothing");

	printf("mp4aside: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
