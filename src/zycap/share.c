/* SPDX-License-Identifier: GPL-3.0-only */
/* See share.h. */
#include "share.h"

#include <fcntl.h>
#include <stdio.h>
#include <sys/mman.h>
#include <unistd.h>

_Static_assert(sizeof(cap_head) <= CAP_HEAD, "the head has its room");

/* Memory with no name, and a second descriptor of it that cannot write */
static bool memory(share *s)
{
	char name[48];

#ifdef __linux__
	if ((s->fd = memfd_create("zycap", MFD_CLOEXEC)) < 0) return false;
	snprintf(name, sizeof name, "/proc/self/fd/%d", s->fd);
	s->ro = open(name, O_RDONLY | O_CLOEXEC);
#else
	snprintf(name, sizeof name, "/zycap.%d", (int)getpid());
	if ((s->fd = shm_open(name, O_RDWR | O_CREAT | O_EXCL, 0600)) < 0) return false;
	s->ro = shm_open(name, O_RDONLY, 0);
	shm_unlink(name);
#endif
	return s->ro >= 0 && ftruncate(s->fd, (off_t)CAP_SIZE) == 0;
}

bool share_open(share *s, uint32_t rate)
{
	cap_head *h;
	void *m = MAP_FAILED;

	*s = (share){ NULL, -1, -1 };
	if (memory(s)) m = mmap(NULL, CAP_SIZE, PROT_READ | PROT_WRITE, MAP_SHARED, s->fd, 0);
	if (m == MAP_FAILED) {
		share_close(s);
		return false;
	}
	s->base = m;
	h = m;
	h->magic = CAP_MAGIC;
	h->version = CAP_VERSION;
	h->rate = rate;
	return true;
}

void share_close(share *s)
{
	if (s->base) munmap(s->base, CAP_SIZE);
	if (s->fd >= 0) close(s->fd);
	if (s->ro >= 0) close(s->ro);
	*s = (share){ NULL, -1, -1 };
}

uint8_t *share_begin(share *s, const cap_slot *is)
{
	cap_head *h = (cap_head *)(void *)s->base;
	const uint32_t i = (h->latest + 1) % CAP_SLOTS, seq = h->slot[i].seq | 1u;

	if (!cap_bytes(is)) return NULL;
	__atomic_store_n(&h->slot[i].seq, seq, __ATOMIC_RELAXED);
	__atomic_thread_fence(__ATOMIC_RELEASE);
	h->slot[i].w = is->w;
	h->slot[i].h = is->h;
	h->slot[i].fmt = is->fmt;
	h->slot[i].flags = is->flags;
	h->slot[i].aspect = is->aspect;
	h->slot[i].frame = h->frames + 1;
	return s->base + CAP_HEAD + (size_t)i * CAP_SLOT_BYTES;
}

void share_commit(share *s, int64_t at)
{
	cap_head *h = (cap_head *)(void *)s->base;
	const uint32_t i = (h->latest + 1) % CAP_SLOTS;

	h->slot[i].at = at;
	__atomic_store_n(&h->slot[i].seq, h->slot[i].seq + 1, __ATOMIC_RELEASE);
	__atomic_store_n(&h->latest, i, __ATOMIC_RELEASE);
	__atomic_store_n(&h->frames, h->frames + 1, __ATOMIC_RELEASE);
}

const uint8_t *share_newest(const share *s, cap_slot *is)
{
	const cap_head *h = (const cap_head *)(const void *)s->base;

	if (!h->frames) return NULL;
	*is = h->slot[h->latest];
	return cap_pixels(s->base, h->latest);
}

void share_sound(share *s, int64_t at, const int16_t *pcm, int64_t n)
{
	cap_head *h = (cap_head *)(void *)s->base;
	int16_t *ring = (int16_t *)(void *)(s->base + CAP_SOUND_AT);
	int64_t end = h->sound_end;

	if (at + n <= end) return;
	/* A hole longer than the ring is all of it, once */
	if (at - end > (int64_t)CAP_RING) end = at - (int64_t)CAP_RING;
	for (; end < at + n; end++) {
		int16_t *to = ring + 2 * ((uint64_t)end % CAP_RING);

		to[0] = pcm && end >= at ? pcm[2 * (end - at)] : 0;
		to[1] = pcm && end >= at ? pcm[2 * (end - at) + 1] : 0;
	}
	__atomic_store_n(&h->sound_end, end, __ATOMIC_RELEASE);
}

void share_tick(share *s, int64_t at, int64_t ns)
{
	cap_head *h = (cap_head *)(void *)s->base;

	__atomic_store_n(&h->tick_seq, h->tick_seq + 1, __ATOMIC_RELAXED);
	__atomic_thread_fence(__ATOMIC_RELEASE);
	__atomic_store_n(&h->tick_at, at, __ATOMIC_RELAXED);
	__atomic_store_n(&h->tick_ns, ns, __ATOMIC_RELAXED);
	__atomic_store_n(&h->tick_seq, h->tick_seq + 1, __ATOMIC_RELEASE);
}

void share_waited(share *s, double ms)
{
	__atomic_store_n(&((cap_head *)(void *)s->base)->waited, (uint32_t)(ms * 1000 + 0.5), __ATOMIC_RELEASE);
}
