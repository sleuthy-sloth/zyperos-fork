/* SPDX-License-Identifier: GPL-3.0-only */
/* See tap.h. */
#include "tap.h"

#include <stddef.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>

#include <sound/asound.h>

const void *tapraw_ring(int fd, unsigned long bytes)
{
	const void *p = mmap(NULL, bytes, PROT_READ, MAP_SHARED, fd, SNDRV_PCM_MMAP_OFFSET_DATA);

	return p == MAP_FAILED ? NULL : p;
}

/* Only asks: the flags have the kernel say what it has and take nothing */
int64_t tapraw_at(int fd)
{
	struct snd_pcm_sync_ptr s;

	memset(&s, 0, sizeof s);
	s.flags = SNDRV_PCM_SYNC_PTR_APPL | SNDRV_PCM_SYNC_PTR_AVAIL_MIN | SNDRV_PCM_SYNC_PTR_HWSYNC;
	if (ioctl(fd, SNDRV_PCM_IOCTL_SYNC_PTR, &s) < 0) return -1;
	if (s.s.status.state != SNDRV_PCM_STATE_RUNNING) return -1;
	return (int64_t)s.s.status.hw_ptr;
}
