/* SPDX-License-Identifier: GPL-3.0-only */
/* A frame with a secret goes up only once the capture is hidden, and the
 * capture looks again only once the last one has left the panel
 * (src/private.c over src/capsay.c), against a capture of its own at the
 * other end of a socket pair: one that answers, one that is slow, one that
 * never answers, one that ends. The panel is a queue of flips, as SDL's
 * turned swap has it. */
#include "capsay.h"
#include "capshare.h"
#include "private.h"

#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int bad;
#define CHECK(c, ...) do { if (!(c)) { bad++; printf("  FAIL private-gate: " __VA_ARGS__); putchar('\n'); } } while (0)

/* ---- the capture ---------------------------------------------------------- */

static int g_end = -1;                  /* its end of the pair */
static volatile int g_answers;          /* false: it reads and says nothing */
static volatile int g_hidden;           /* what it does with the panel now */
static volatile int g_hides, g_clears;
static pthread_t g_th;

static void *capture(void *arg)
{
	cap_hello h;
	cap_welcome w = { .magic = CAP_MAGIC, .version = CAP_VERSION, .ok = 1 };
	uint32_t owed[64];
	int n = 0, i;

	(void)arg;
	if (recv(g_end, &h, sizeof h, 0) != (ssize_t)sizeof h || h.magic != CAP_MAGIC || h.role != CAP_SCREEN) return NULL;
	if (send(g_end, &w, sizeof w, 0) < 0) return NULL;
	for (;;) {
		struct pollfd p = { .fd = g_end, .events = POLLIN };
		cap_say m;

		if (poll(&p, 1, 2) > 0) {
			const ssize_t got = recv(g_end, &m, sizeof m, 0);

			if (got != (ssize_t)sizeof m || m.say > CAP_HIDE) break;
			if (n < 64) owed[n++] = m.say;
		}
		if (!g_answers) continue;
		for (i = 0; i < n; i++) {
			m.say = owed[i];
			g_hidden = m.say == CAP_HIDE;
			if (g_hidden) g_hides++; else g_clears++;
			if (send(g_end, &m, sizeof m, 0) < 0) break;
		}
		n = 0;
	}
	return NULL;
}

static bool start(void)
{
	int p[2];

	if (socketpair(AF_UNIX, CAP_SOCK_KIND, 0, p) != 0) { perror("socketpair"); return false; }
	g_end = p[1];
	g_answers = 1;
	g_hidden = 1;
	g_hides = g_clears = 0;
	pthread_create(&g_th, NULL, capture, NULL);
	return private_begin_on(p[0], "check");
}

static void stop(void)
{
	private_end();
	pthread_join(g_th, NULL);       /* it reads the end of the connection */
	close(g_end);
}

/* The capture ends by itself, as with its last reader gone */
static void die(void)
{
	shutdown(g_end, SHUT_RDWR);
	pthread_join(g_th, NULL);
	close(g_end);
}

/* The capture has done what was said to it by now */
static void settle(void)
{
	nanosleep(&(struct timespec){ 0, 20 * 1000000L }, NULL);
}

/* ---- the panel ------------------------------------------------------------- */

/* What is on it, what a flip is under way for, and the newest waiting behind
 * that one: a swap never waits (SDL's turned swap) */
static bool g_glass, g_queued, g_ready, g_has_queued, g_has_ready;
static bool g_lands = true;
static int  g_landings;

static void vblank(void)
{
	if (g_has_queued) { g_glass = g_queued; g_has_queued = false; }
}

static void swap(bool secret)
{
	g_ready = secret;
	g_has_ready = true;
	if (!g_has_queued) { g_queued = g_ready; g_has_queued = true; g_has_ready = false; }
}

/* On the panel, by the display's word: a refresh goes by */
static bool landed(int ms)
{
	(void)ms;
	g_landings++;
	if (!g_lands) return false;
	vblank();
	return true;
}

/* One frame as src/platform.c takes it: what went up is what was drawn, or
 * black; the capture never sees a secret */
static bool frame(bool secret, const char *when)
{
	bool up;

	if (secret) private_mark();
	up = private_may_show();
	CHECK(!(secret && up && private_on() && !g_hidden), "%s: a secret goes up and the capture looks", when);
	swap(secret && up);
	private_shown(landed);
	return up;
}

/* The capture looks: nothing with a secret is on the panel or on its way */
static void seen(const char *when)
{
	settle();
	if (g_hidden) return;
	CHECK(!g_glass && !(g_has_queued && g_queued) && !(g_has_ready && g_ready),
	      "%s: the capture looks while a secret is still there", when);
}

static long ms_now(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (long)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

int main(void)
{
	const char *name = "Home", *was;
	char line[64], one[16];
	long t;
	int i;

	setvbuf(stdout, NULL, _IOLBF, 0);
	/* With no recording: all as it is, nothing asked of the display */
	for (i = 0; i < 1000; i++) CHECK(frame(i & 1, "no recording"), "no recording: a frame is held back");
	CHECK(g_landings == 0, "no recording: the display is asked %d times", g_landings);
	CHECK(!private_on(), "no recording: one is on");

	/* A name keeps its text, and marks the frame of whatever text it is in */
	was = private_name(name);
	snprintf(line, sizeof line, "Connected to %s.", was);
	CHECK(was != name && !strcmp(private_plain(was), name), "a name is not itself under its tag");
	CHECK(private_name(name) == was && private_name(was) == was, "a name is kept twice, or tagged twice");
	CHECK(!strcmp(private_plain(line), "Connected to Home."), "a tag stays in a text drawn");
	CHECK(private_plain(name) == name && private_drawn(name) == name, "a text with no tag is copied");
	CHECK(private_name("") && !private_name("")[0] && !private_name(NULL) && !private_plain(NULL),
	      "no name gets a tag");
	for (i = 0; i < 100; i++) {
		snprintf(one, sizeof one, "net%d", i);
		private_name(one);
	}
	CHECK(!strcmp(private_plain(was), name), "a hundred names later a kept one is another");

	/* Asked again and again with none there: at once, and nothing changes */
	t = ms_now();
	for (i = 0; i < 1000; i++) CHECK(!private_begin("check"), "no recording: joined one");
	private_end();
	CHECK(ms_now() - t < 200, "no recording: asking 1000 times takes %ld ms", ms_now() - t);
	CHECK(!private_wants_frame(), "no recording: a still screen is kept drawing");

	/* A recording begins on a screen with a secret: hidden, and it stays so */
	CHECK(start(), "the capture did not take it");
	for (i = 0; i < 5; i++) CHECK(frame(true, "first"), "first: a frame is held back while it is hidden already");
	seen("first");
	CHECK(g_hidden && !g_clears && !g_hides, "the first secret: the capture was told to look");

	CHECK(!private_wants_frame(), "first: a still secret keeps the screen drawing");

	/* The secret leaves: it looks again, after the last one is gone, and a
	 * still screen is asked for the frames that takes and no more */
	for (i = 0; i < 8 && !g_clears; i++) {
		CHECK(!i || private_wants_frame(), "leaves: a still screen stops short of telling the capture");
		frame(false, "leaves");
		seen("leaves");
	}
	CHECK(!private_wants_frame(), "leaves: a still screen is kept drawing");
	CHECK(!g_hidden && g_clears == 1, "a secret left and the capture stays hidden");
	CHECK(i >= 2, "the capture looks after %d frames", i);
	for (i = 0; i < 50; i++) frame(false, "plain");
	settle();
	CHECK(g_clears == 1 && g_hides == 0, "plain frames say something");

	/* In and out, a frame each: never seen */
	for (i = 0; i < 60; i++) { CHECK(frame(i % 7 < 2, "in and out"), "in and out: held back"); seen("in and out"); }
	for (i = 0; i < 5; i++) frame(false, "after");
	settle();
	CHECK(!g_hidden, "in and out: hidden at the end");

	/* A text made before, with a name in it, hides the frame it is drawn in */
	private_drawn(line);
	private_may_show();
	settle();
	CHECK(g_hidden, "a name is drawn and the capture looks");
	swap(true);
	private_shown(landed);
	for (i = 0; i < 5; i++) { private_plain(line); frame(false, "a name measured"); seen("a name measured"); }
	settle();
	CHECK(!g_hidden, "a name measured, not drawn: hidden for good");

	/* A display that says nothing: it stays hidden */
	frame(true, "no landing");
	g_lands = false;
	for (i = 0; i < 20; i++) frame(false, "no landing");
	settle();
	CHECK(!private_wants_frame(), "no landing: a display that says nothing keeps the screen drawing");
	CHECK(g_hidden, "no landing: the capture looks, and nobody knows what is on the panel");
	g_lands = true;
	for (i = 0; i < 5; i++) frame(false, "landing");
	settle();
	CHECK(!g_hidden, "landing: hidden for good");

	/* It does not answer: the secret does not go up, one short wait, and it
	 * goes up once the answer comes */
	g_answers = 0;
	t = ms_now();
	CHECK(!frame(true, "no answer"), "no answer: the secret goes up");
	t = ms_now() - t;
	CHECK(t >= CAPSAY_WAIT_MS - 10 && t < CAPSAY_WAIT_MS * 4, "no answer: waited %ld ms", t);
	CHECK(private_wants_frame(), "no answer: a still screen does not ask again");
	t = ms_now();
	for (i = 0; i < 20; i++) CHECK(!frame(true, "still none"), "still none: the secret goes up");
	CHECK(ms_now() - t < CAPSAY_WAIT_MS, "still none: every frame waits");
	g_answers = 1;
	settle();
	CHECK(frame(true, "at last"), "the answer came and the secret is held back");
	/* It leaves before the answer: the two words in their order */
	for (i = 0; i < 5; i++) frame(false, "between");
	settle();
	g_answers = 0;
	frame(true, "left early");
	for (i = 0; i < 5; i++) frame(false, "left early");
	g_answers = 1;
	settle();
	CHECK(!g_hidden, "left early: hidden for good");
	CHECK(frame(true, "again"), "again: held back");
	seen("again");
	stop();

	/* It ended: all as it is */
	CHECK(!private_on(), "ended: still on");
	CHECK(frame(true, "ended") && frame(false, "ended"), "ended: a frame is held back");

	/* It ends by itself on a plain screen: seen with no word said to it */
	CHECK(start(), "the second capture did not take it");
	for (i = 0; i < 5; i++) frame(false, "second");
	CHECK(private_on(), "second: not on");
	die();
	CHECK(!private_on(), "the capture ended and nobody noticed");
	private_end();

	/* It begins while a game has the panel: told with no frame from here */
	CHECK(private_away(), "no recording: away is not free to look");
	CHECK(start(), "a capture over a game did not take it");
	CHECK(private_away(), "over a game: the capture is not told to look");
	settle();
	CHECK(!g_hidden && g_clears == 1, "over a game: hidden");
	for (i = 0; i < 100; i++) private_away();
	settle();
	CHECK(g_clears == 1, "over a game: told again and again");
	/* A menu over it, closed on a private page: not before the page is gone */
	CHECK(frame(true, "menu over a game"), "menu over a game: held back");
	CHECK(!private_away(), "a secret is on the panel and the capture is told to look");
	frame(false, "menu closing");
	CHECK(!private_away(), "a secret may be on the panel and the capture is told to look");
	for (i = 0; i < 4 && private_wants_frame(); i++) frame(false, "menu closed");
	CHECK(private_away(), "the menu closed and the game stays hidden");
	seen("menu closed");
	CHECK(!g_hidden, "the menu closed and the capture stays hidden");
	frame(true, "last before a capture");
	stop();
	CHECK(start(), "a capture over a secret did not take it");
	CHECK(!private_away(), "a secret from before the capture is on the panel and it is told to look");
	stop();

	/* And with a secret on its way: nothing captures, and it goes up */
	CHECK(start(), "the third capture did not take it");
	for (i = 0; i < 5; i++) frame(false, "third");
	settle();
	die();
	private_mark();
	CHECK(private_may_show(), "the capture died and the secret is held back");
	CHECK(!private_on(), "the capture died and nobody noticed");

	if (bad) return 1;
	printf("  ok private-gate: no recording costs nothing; a name marks the text it is in; a secret goes up once the capture is hidden and is gone when it looks; "
	       "no answer shows no secret\n");
	return 0;
}
