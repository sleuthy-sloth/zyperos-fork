/* SPDX-License-Identifier: GPL-3.0-only */
/* zycap: what the handheld shows and plays, whoever draws and plays it, for
 * the programs that record or stream it (src/capshare.h, DESIGN.md 11.61).
 *
 *     zycap [--sock PATH] [--show] [--stay] [--cpu]
 *
 * One runs while something is recorded and no longer: it leaves three seconds
 * after its last reader did, and with no reader it reads and wakes nothing.
 * The picture is the panel's own (panel.c), made by the GPU (gpu.c), so
 * nothing another program draws on a plane of its own is in it: the volume
 * bar, the recording's pill. The sound is the codec's ring (ear.h).
 *
 * --show gives the picture whatever the screens say (serve_hidden), for a
 * measurement from a terminal; nothing of ZyperOS's passes it. --stay does not
 * leave. --cpu has the CPU read the panel.
 *
 * The picture has this thread and the sound its own, since a full GPU is
 * waited for longer than the codec's ring lasts. */
#include "pace.h"
#include "serve.h"
#include "share.h"
#include "source.h"

#include <pthread.h>
#include <signal.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#define RATE      48000
#define MS        1000000ll
#define SECOND    1000000000ll
#define LINGER    (3 * SECOND)
#define FIRST     (10 * SECOND)       /* for its first reader */
#define SOUND_MS  10                  /* a turn of the sound's */
#define NOTE_MS   20                  /* the readers hear of new sound this often */
#define STILL     SECOND              /* a picture that stands still is given again this often */

/* The card a hidden screen is in the picture: near black, in each format */
#define CARD_Y 16
#define CARD_C 128

static struct {
	share       mem;
	serve       door;
	pace        pace;
	atomic_bool hidden, listen;
	pthread_t   ear;
	bool        hears;
	uint8_t    *card;
	size_t      card_n;
} Z;

static volatile sig_atomic_t g_stop;
static void on_stop(int s) { (void)s; g_stop = 1; }

static int64_t now_ns(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return t.tv_sec * SECOND + t.tv_nsec;
}

static void nap(int64_t ns)
{
	const struct timespec t = { ns / SECOND, ns % SECOND };

	nanosleep(&t, NULL);
}

/* ---- the sound ----------------------------------------------------------- */

static void *hear(void *unused)
{
	static ear e;
	static int16_t got[2 * EAR_KEEP];
	ear_clock clock = { 0 };
	ear_codec codec;
	bool open = false, placed = false;
	int64_t base = 0, ask_at = 0, missed = 0;
	unsigned rate = RATE;

	(void)unused;
#ifdef __linux__
	/* This thread alone: the ring does not wait as a picture can */
	setpriority(PRIO_PROCESS, 0, 0);
#endif
	/* On from where the readers' clock is, should this be another reader's turn */
	ask_at = now_ns();
	ear_clock_said(&clock, ask_at, cap_at(Z.mem.base, ask_at), RATE);
	while (atomic_load(&Z.listen)) {
		int64_t now = now_ns(), from, at;
		int n;

		/* None to be had, or its rate another: silence, and asked again in a
		 * second (a headset pulled out, the codec asleep) */
		if (!open && now >= ask_at) {
			ask_at = now + SECOND;
			if (source_sound(&codec, &rate)) {
				open = rate == RATE;
				if (!open) source_mute();
				ear_start(&e, codec.ring);
				placed = false;
				now = now_ns();
			}
		}
		if (open) {
			source_feed();
			n = ear_turn(&e, &codec, &from, got, &at);
			now = now_ns();
			if (n < 0) {
				source_mute();
				open = false;
				ask_at = now + SECOND / 10;
				continue;
			}
			/* Where the codec's count begins on the readers' clock */
			if (!placed) base = ear_clock_at(&clock, now, RATE) - at;
			placed = true;
			ear_clock_said(&clock, now, base + at, RATE);
			share_sound(&Z.mem, base + from, atomic_load(&Z.hidden) ? NULL : got, n);
			missed = e.missed;
		} else {
			/* No codec: the clock goes on by itself */
			const int64_t to = ear_clock_at(&clock, now, RATE);
			const int64_t end = ((const cap_head *)(const void *)Z.mem.base)->sound_end;

			if (to > end) share_sound(&Z.mem, end, NULL, to - end);
		}
		share_tick(&Z.mem, ear_clock_at(&clock, now, RATE), now);
		nap(SOUND_MS * MS);
	}
	if (open) source_mute();
	if (missed) fprintf(stderr, "zycap: %lld frame(s) of sound played before they were read\n", (long long)missed);
	return NULL;
}

static void listen_on(void)
{
	if (Z.hears) return;
	atomic_store(&Z.listen, true);
	Z.hears = pthread_create(&Z.ear, NULL, hear, NULL) == 0;
	if (!Z.hears) fprintf(stderr, "zycap: no thread for the sound\n");
}

static void listen_off(void)
{
	if (!Z.hears) return;
	atomic_store(&Z.listen, false);
	pthread_join(Z.ear, NULL);
	Z.hears = false;
}

/* ---- the picture --------------------------------------------------------- */

static const uint8_t *card(const cap_slot *is)
{
	const size_t n = cap_bytes(is), y = (size_t)is->w * is->h;

	if (!n) return NULL;
	if (n > Z.card_n) {
		uint8_t *c = realloc(Z.card, n);

		if (!c) return NULL;
		Z.card = c;
		Z.card_n = n;
	}
	if (is->fmt == CAP_NV12 || is->fmt == CAP_I420) {
		memset(Z.card, CARD_Y, y);
		memset(Z.card + y, CARD_C, n - y);
	} else memset(Z.card, 0, n);
	return Z.card;
}

/* The picture that shows now, to the readers; whether there was one */
static bool picture(int64_t now, int64_t *given)
{
	const bool hidden = atomic_load(&Z.hidden), half = serve_size(&Z.door) == CAP_HALF;
	const int64_t at = cap_at(Z.mem.base, now);
	const uint8_t *px, *was;
	double waited = 0;
	cap_slot is = { 0 }, old;
	uint8_t *to;

	if (hidden) px = source_is(half, &is) ? card(&is) : NULL;
	else px = source_look(half, &is, &waited);
	if (!px) return false;
	is.flags = hidden ? CAP_HIDDEN : 0;
	was = share_newest(&Z.mem, &old);
	/* The same as the last one: nothing for an encoder to do */
	if (!was || now - *given >= STILL || old.w != is.w || old.h != is.h || old.fmt != is.fmt || old.flags != is.flags ||
	    memcmp(was, px, cap_bytes(&is)) != 0) {
		if ((to = share_begin(&Z.mem, &is))) {
			memcpy(to, px, cap_bytes(&is));
			share_commit(&Z.mem, at);
			*given = now;
		}
	}
	if (!hidden) {
		source_done();
		if (pace_took(&Z.pace, now, waited)) {
			fprintf(stderr, "zycap: %d pictures a second\n", Z.pace.fps);
			serve_note(&Z.door, CAP_CHANGED, (uint32_t)Z.pace.fps, serve_size(&Z.door));
		}
		share_waited(&Z.mem, Z.pace.mid);
	}
	return true;
}

/* The last picture is a card once nobody reads, so the next reader finds
 * nothing of what this one was shown */
static void leave_a_card(void)
{
	cap_slot is;
	const uint8_t *px;
	uint8_t *to;

	if (!share_newest(&Z.mem, &is) || (is.flags & CAP_HIDDEN) || !(px = card(&is))) return;
	is.flags = CAP_HIDDEN;
	if (!(to = share_begin(&Z.mem, &is))) return;
	memcpy(to, px, cap_bytes(&is));
	share_commit(&Z.mem, cap_at(Z.mem.base, now_ns()));
}

static void run(bool stay)
{
	const cap_head *h = (const cap_head *)(const void *)Z.mem.base;
	int64_t next = 0, given = 0, noted = 0, heard = 0, alone = now_ns() + FIRST - LINGER;
	uint64_t frames = 0;
	bool on = false, dark = false;

	while (!g_stop) {
		int64_t now = now_ns(), wait = on ? next - now : 500 * MS;
		bool said;

		if (on && wait > NOTE_MS * MS) wait = NOTE_MS * MS;
		said = serve_turn(&Z.door, wait > 0 ? (int)((wait + MS - 1) / MS) : 0);
		/* Before the answer: what is drawn after it is not read, and not
		 * heard (this thread reads nothing now) */
		if (serve_hidden(&Z.door) != atomic_load(&Z.hidden)) {
			atomic_store(&Z.hidden, !atomic_load(&Z.hidden));
			fprintf(stderr, "zycap: the screen %s\n", atomic_load(&Z.hidden) ? "is hidden" : "may be seen");
		}
		if (!serve_readers(&Z.door)) {
			if (said) serve_answer(&Z.door, 0, CAP_WHOLE);
			if (on) {
				on = false;
				listen_off();
				source_close();
				leave_a_card();
				alone = now_ns();
			}
			if (!stay && now_ns() - alone > LINGER) return;
			continue;
		}
		if (!on) {
			on = true;
			pace_open(&Z.pace, (int)serve_fps(&Z.door));
			share_waited(&Z.mem, 0);
			listen_on();
			given = 0;
			fprintf(stderr, "zycap: %d pictures a second, %s\n", Z.pace.fps, source_name());
			/* Before the welcome: what shows now is there with it, where
			 * one that stands still is not given again for a second */
			next = now_ns();
			dark = !picture(next, &given);
			next += SECOND / Z.pace.fps;
		}
		pace_most(&Z.pace, (int)serve_fps(&Z.door));
		pace_least(&Z.pace, serve_size(&Z.door) == CAP_HALF ? PACE_LEAST_HALF : PACE_LEAST);
		if (said) serve_answer(&Z.door, (uint32_t)Z.pace.fps, serve_size(&Z.door));
		now = now_ns();
		if (now >= next) {
			const int64_t one = SECOND / Z.pace.fps;
			const bool there = picture(now, &given);

			if (there == dark) {
				dark = !there;
				fprintf(stderr, "zycap: the panel is %s\n", dark ? "dark" : "lit");
			}
			next += one;
			if (next < now_ns()) next = now_ns() + one / 4;
		}
		now = now_ns();
		if (h->frames != frames || now - noted >= NOTE_MS * MS) {
			const int64_t end = __atomic_load_n(&h->sound_end, __ATOMIC_ACQUIRE);
			const uint32_t what = (h->frames != frames ? CAP_NEW_FRAME : 0) | (end != heard ? CAP_NEW_SOUND : 0);

			frames = h->frames;
			heard = end;
			noted = now;
			if (what) serve_note(&Z.door, what, 0, 0);
		}
	}
	serve_note(&Z.door, CAP_END, 0, 0);
}

int main(int argc, char **argv)
{
	const char *sock = CAP_SOCK;
	bool show = false, stay = false;
	struct sigaction sa = { .sa_handler = on_stop };

	setvbuf(stderr, NULL, _IOLBF, 0);
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--sock") && i + 1 < argc) sock = argv[++i];
		else if (!strcmp(argv[i], "--show")) show = true;
		else if (!strcmp(argv[i], "--stay")) stay = true;
		else if (!source_arg(argv[i])) {
			fprintf(stderr, "usage: zycap [--sock PATH] [--show] [--stay] [--cpu]\n");
			return 2;
		}
	}
	/* Below the game */
	setpriority(PRIO_PROCESS, 0, 5);
	signal(SIGPIPE, SIG_IGN);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGINT, &sa, NULL);
	atomic_store(&Z.hidden, true);
	if (!share_open(&Z.mem, RATE)) {
		perror("zycap: the shared memory");
		return 1;
	}
	share_tick(&Z.mem, 0, now_ns());
	if (!serve_open(&Z.door, sock, Z.mem.ro)) {
		fprintf(stderr, "zycap: %s is another capture's, or cannot be made\n", sock);
		return 1;
	}
	Z.door.show = show;
	run(stay);
	listen_off();
	source_close();
	serve_close(&Z.door);
	share_close(&Z.mem);
	free(Z.card);
	return 0;
}
