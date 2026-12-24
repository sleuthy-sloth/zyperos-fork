/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_CAPSHARE_H
#define ZYPEROS_CAPSHARE_H

/* What the handheld shows and plays, from the one program that captures it (src/zycap/zycap.c) to the
 * programs that use it: a recording (src/zyrec), a live stream.
 *
 * A reader connects to CAP_SOCK (SOCK_SEQPACKET, root's alone), sends a cap_hello and is sent back a
 * cap_welcome with one descriptor: CAP_SIZE bytes to map, read only. The newest picture there is what
 * shows now. From then on it is sent a cap_note as there is something new. A screen (below) is sent a
 * cap_welcome too, with no descriptor. The capture never waits for a reader, and with none it reads
 * nothing.
 *
 * HIDDEN IS THE START. A picture is shown to the readers only while the program that draws says it may
 * be (cap_say): one that crashed, or says nothing, hides. While hidden the capture itself puts a card in
 * the picture and silence in the sound, so a reader has no secret it could let out.
 *
 * WHO SAYS IT. A screen's last word holds for as long as it is connected, whether it draws or not, and
 * one that has not said CAP_CLEAR hides whatever the others said. So a program that gives the display
 * away and stays says CAP_CLEAR first, once its last frame with a secret has left the panel: the
 * launcher, which waits behind a Diatom game. One that ends takes its word with it: the launcher makes
 * way for a port or an app, and portkeys, which is there for as long as the program is, joins and says
 * it. Between the two nobody is connected, which is the card. An app from the store can
 * have the keyboard up at any time (the SDK's zy_type draws it, inside the app's box) and has no way to
 * say so: portkeys says CAP_HIDE for as long as a store app runs, until the library can say when. */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <sys/socket.h>

#define CAP_SOCK    "/run/zyperos/capture.sock"
#define CAP_MAGIC   0x5041435Au          /* "ZCAP" */
#define CAP_VERSION 1u

/* A Mac has no such socket: the check there takes a stream, every message being of one size */
#ifdef __linux__
#define CAP_SOCK_KIND SOCK_SEQPACKET
#else
#define CAP_SOCK_KIND SOCK_STREAM
#endif

#define CAP_MAX_W   1280u
#define CAP_MAX_H   960u
#define CAP_SLOTS   4u
#define CAP_HEAD    4096u
#define CAP_SLOT_BYTES (CAP_MAX_W * CAP_MAX_H * 4u)
#define CAP_RING    65536u                /* sound frames kept, 1.4 s at 48000; a power of two */
#define CAP_SOUND_AT ((size_t)CAP_HEAD + (size_t)CAP_SLOTS * CAP_SLOT_BYTES)
#define CAP_SIZE    (CAP_SOUND_AT + (size_t)CAP_RING * 4u)

/* A picture's pixels. CAP_NV12: h rows of w, then h / 2 rows of w, U and V by turns; it is what the GPU
 * makes and x264 takes as it is. CAP_I420: h rows of w, then the two quarter planes. Both BT.601 limited
 * range, w and h even. Always landscape, as the player sees it, with nothing between the rows. */
enum { CAP_XRGB8888 = 1, CAP_RGB565 = 2, CAP_I420 = 3, CAP_NV12 = 4 };

/* cap_slot.flags. CAP_HIDDEN: a secret is on the screen. The card is already in the picture and the
 * sound is already silence; a reader may say so in its own way and can show nothing it should not */
enum { CAP_HIDDEN = 1 };

typedef struct {
	uint32_t seq;                     /* odd while it is written */
	uint32_t w, h, fmt, flags;
	uint32_t aspect;                  /* the picture's shape, w/h in 1/65536; pixels may not be square */
	uint64_t frame;                   /* counted from 1; a gap is a picture this reader lost */
	int64_t  at;                      /* when it is shown, in sound frames (below) */
} cap_slot;

/* cap_head.waited above this: a game has the GPU full (src/zycap/pace.h) */
#define CAP_FULL 6000u

/* Time is the sound's. `at` counts sound frames at `rate` since the capture began and never jumps: where
 * no sound was to be had there is silence. (tick_at, tick_ns) say what CLOCK_MONOTONIC was at one
 * place, new at least four times a second, so a reader can go from one to the other. */
typedef struct {
	uint32_t magic, version;
	uint32_t rate;                    /* 48000 for the whole system; a game's own where it is the source */
	uint32_t latest;                  /* the slot with the newest whole picture */
	uint64_t frames;                  /* pictures so far; 0: none yet */
	int64_t  sound_end;               /* sound is whole up to here, and back CAP_RING frames at most */
	uint32_t tick_seq;                /* odd while the pair is written */
	uint32_t waited;                  /* microseconds the GPU was waited for, the middle of the last second's
	                                   * pictures, 1 for no wait at all; 0: not known yet, or the screen hides */
	int64_t  tick_at, tick_ns;
	cap_slot slot[CAP_SLOTS];
} cap_head;

/* The first message, a reader's or a screen's */
enum { CAP_READER = 1, CAP_SCREEN = 2 };
typedef struct {
	uint32_t magic, version, role;
	uint32_t fps;                     /* a reader: the most pictures a second it can use */
	uint32_t size;                    /* a reader: CAP_WHOLE or CAP_HALF */
	char     name[16];                /* for the log */
} cap_hello;
/* The panel's size, or half of each side. One size at a time for all: the welcome and the answer to a
 * cap_want say what there is, and each picture has its own w and h, which can change from one to the next. */
enum { CAP_WHOLE = 0, CAP_HALF = 1 };
typedef struct { uint32_t magic, version, ok, fps, size; } cap_welcome;

/* From a reader, any time after its welcome: another size or rate, as a game loses frames. Answered with
 * a cap_note, CAP_CHANGED, and what there is from the next picture on. */
typedef struct { uint32_t fps, size; } cap_want;

/* To a reader: something is new. One that is not taken from the socket in time is not sent again, so
 * look at the head and never count notes. CAP_END: the capture ends (the screen off); close. */
enum { CAP_NEW_FRAME = 1, CAP_NEW_SOUND = 2, CAP_END = 4, CAP_CHANGED = 8 };
typedef struct { uint32_t what, fps, size; } cap_note;   /* the last two with CAP_CHANGED alone */

/* From a screen: the program that draws now. It holds its connection while it draws; with no such
 * connection, or with one that said CAP_HIDE, the capture is hidden. The answer is the same message, one
 * for each and in their order:
 * after a CAP_HIDE's, nothing drawn from now on is read. CAP_CLEAR is sent once the last frame with the
 * secret has left the panel. */
enum { CAP_CLEAR = 1, CAP_HIDE = 2 };
typedef struct { uint32_t say; } cap_say;

/* The place in the sound that is heard at `ns` of CLOCK_MONOTONIC */
static inline int64_t cap_at(const void *base, int64_t ns)
{
	const cap_head *h = base;

	for (;;) {
		const uint32_t seq = __atomic_load_n(&h->tick_seq, __ATOMIC_ACQUIRE);
		const int64_t at = __atomic_load_n(&h->tick_at, __ATOMIC_RELAXED), t = __atomic_load_n(&h->tick_ns, __ATOMIC_RELAXED);

		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (!(seq & 1u) && __atomic_load_n(&h->tick_seq, __ATOMIC_RELAXED) == seq)
			return at + (int64_t)((double)(ns - t) * h->rate / 1e9);
	}
}

static inline const uint8_t *cap_pixels(const void *base, uint32_t s)
{
	return (const uint8_t *)base + CAP_HEAD + (size_t)(s % CAP_SLOTS) * CAP_SLOT_BYTES;
}

static inline size_t cap_bytes(const cap_slot *s)
{
	const size_t n = (size_t)s->w * s->h;

	if (!s->w || !s->h || s->w > CAP_MAX_W || s->h > CAP_MAX_H) return 0;
	return s->fmt == CAP_XRGB8888 ? n * 4 : s->fmt == CAP_RGB565 ? n * 2 : (s->fmt == CAP_I420 || s->fmt == CAP_NV12) && !((s->w | s->h) & 1) ? n * 3 / 2 : 0;
}

/* The newest picture after `have`, copied to `px` (`cap` bytes) with what it is in `is`; false for none
 * newer, or for one that was written over twice as it was read (the next note comes soon) */
static inline bool cap_frame(const void *base, uint64_t have, uint8_t *px, size_t cap, cap_slot *is)
{
	const cap_head *h = base;

	for (int go = 0; go < 2; go++) {
		const uint32_t s = __atomic_load_n(&h->latest, __ATOMIC_ACQUIRE) % CAP_SLOTS;
		const uint32_t seq = __atomic_load_n(&h->slot[s].seq, __ATOMIC_ACQUIRE);
		size_t n;

		if (seq & 1u) continue;
		memcpy(is, &h->slot[s], sizeof *is);
		n = cap_bytes(is);
		if (n && n <= cap && is->frame > have) memcpy(px, cap_pixels(base, s), n);
		__atomic_thread_fence(__ATOMIC_ACQUIRE);
		if (__atomic_load_n(&h->slot[s].seq, __ATOMIC_RELAXED) != seq) continue;
		return n && n <= cap && is->frame > have;
	}
	return false;
}

/* Sound from *at on, 16-bit stereo, `most` frames at most, into `out`; how many, and *at moved past
 * them. A reader that was away longer than the ring keeps is moved on: *lost says by how much, and that
 * much is silence in what it makes. Half the ring is the most it is let fall behind, so that what it
 * reads is not written over meanwhile. */
static inline uint32_t cap_sound(const void *base, int64_t *at, int16_t *out, uint32_t most, int64_t *lost)
{
	const cap_head *h = base;
	const int16_t *ring = (const int16_t *)(const void *)((const uint8_t *)base + CAP_SOUND_AT);
	const int64_t end = __atomic_load_n(&h->sound_end, __ATOMIC_ACQUIRE), old = end - (int64_t)CAP_RING / 2;
	uint32_t n = 0;

	*lost = 0;
	if (old > 0 && *at < old) *lost = old - *at, *at = old;
	while (n < most && *at < end) {
		memcpy(out + 2 * n, ring + 2 * ((uint64_t)*at % CAP_RING), 4);
		n++, (*at)++;
	}
	return n;
}

#endif
