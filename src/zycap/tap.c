/* SPDX-License-Identifier: GPL-3.0-only */
/* source.h's sound: the ring of the codec that all programs are mixed into
 * (/etc/asound.conf's dmix), by a client of the mix that plays silence.
 *
 * A dmix client holds the codec's own file, which is what is read; and as a
 * client that plays, it keeps the codec going while nobody else does, so the
 * clock never stops. It changes nothing in what is heard. */
#include "source.h"
#include "tap.h"

#include <alsa/asoundlib.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#define MIX  "mixed"
#define FEED 2048

static struct {
	snd_pcm_t  *pcm;
	int         fd;               /* the codec's, alsa-lib's to close */
	const void *ring;
	unsigned    frames, bytes;    /* the ring, and a frame of it */
} T;

/* A line of what the codec was opened with, as the kernel tells it */
static bool codec_has(unsigned card, unsigned dev, const char *what, char *to, size_t n)
{
	char p[64], line[96];
	const size_t w = strlen(what);
	bool got = false;
	FILE *f;

	snprintf(p, sizeof p, "/proc/asound/card%u/pcm%up/sub0/hw_params", card, dev);
	if (!(f = fopen(p, "r"))) return false;
	while (!got && fgets(line, sizeof line, f))
		if (!strncmp(line, what, w) && line[w] == ':') {
			line[strcspn(line, "\n")] = '\0';
			snprintf(to, n, "%s", line + w + 2);
			got = true;
		}
	fclose(f);
	return got;
}

/* The codec's file among this program's, alsa-lib having opened it or been
 * sent it by the mix's first client */
static int codec_fd(unsigned *card, unsigned *dev)
{
	for (int i = 3; i < 256; i++) {
		char l[32], t[64], end;
		ssize_t n;

		snprintf(l, sizeof l, "/proc/self/fd/%d", i);
		if ((n = readlink(l, t, sizeof t - 1)) <= 0) continue;
		t[n] = '\0';
		if (sscanf(t, "/dev/snd/pcmC%uD%u%c", card, dev, &end) == 3 && end == 'p') return i;
	}
	return -1;
}

static int64_t at(void *me)
{
	(void)me;
	return tapraw_at(T.fd);
}

static void copy(void *me, int64_t from, int16_t *to, unsigned n)
{
	const uint8_t *r = T.ring;

	(void)me;
	for (unsigned i = 0; i < n;) {
		const unsigned here = (unsigned)((uint64_t)(from + i) % T.frames), run = T.frames - here < n - i ? T.frames - here : n - i;

		if (T.bytes == 4) memcpy(to + 2 * i, r + (size_t)here * 4, (size_t)run * 4);
		else for (unsigned k = 0; k < run; k++) {       /* 24 bits in 3 bytes: their upper 16 */
			memcpy(to + 2 * (i + k), r + (size_t)(here + k) * 6 + 1, 2);
			memcpy(to + 2 * (i + k) + 1, r + (size_t)(here + k) * 6 + 4, 2);
		}
		i += run;
	}
}

void source_feed(void)
{
	static const int16_t quiet[2 * FEED];
	const snd_pcm_sframes_t room = snd_pcm_avail_update(T.pcm);

	if (room < 0) snd_pcm_prepare(T.pcm);
	else if (room > 0) snd_pcm_writei(T.pcm, quiet, room < FEED ? (snd_pcm_uframes_t)room : FEED);
	if (snd_pcm_state(T.pcm) == SND_PCM_STATE_PREPARED) snd_pcm_start(T.pcm);
}

void source_mute(void)
{
	if (T.ring) munmap((void *)(uintptr_t)T.ring, (size_t)T.frames * T.bytes);
	if (T.pcm) snd_pcm_close(T.pcm);
	memset(&T, 0, sizeof T);
}

bool source_sound(ear_codec *c, unsigned *rate)
{
	char fmt[24], ring[24], hz[24];
	snd_pcm_hw_params_t *hw;
	unsigned card, dev, hz_near = 48000;
	int r;

	if ((r = snd_pcm_open(&T.pcm, MIX, SND_PCM_STREAM_PLAYBACK, SND_PCM_NONBLOCK)) < 0) {
		T.pcm = NULL;
		return false;
	}
	snd_pcm_hw_params_alloca(&hw);
	snd_pcm_hw_params_any(T.pcm, hw);
	if ((r = snd_pcm_hw_params_set_access(T.pcm, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 ||
	    (r = snd_pcm_hw_params_set_format(T.pcm, hw, SND_PCM_FORMAT_S16_LE)) < 0 ||
	    (r = snd_pcm_hw_params_set_channels(T.pcm, hw, 2)) < 0 ||
	    (r = snd_pcm_hw_params_set_rate_near(T.pcm, hw, &hz_near, NULL)) < 0 || (r = snd_pcm_hw_params(T.pcm, hw)) < 0) {
		fprintf(stderr, "zycap: %s: %s\n", MIX, snd_strerror(r));
		source_mute();
		return false;
	}
	source_feed();
	if ((T.fd = codec_fd(&card, &dev)) < 0 || !codec_has(card, dev, "format", fmt, sizeof fmt) ||
	    !codec_has(card, dev, "buffer_size", ring, sizeof ring) || !codec_has(card, dev, "rate", hz, sizeof hz)) {
		fprintf(stderr, "zycap: the codec behind %s is not to be found\n", MIX);
		source_mute();
		return false;
	}
	T.frames = (unsigned)strtoul(ring, NULL, 10);
	T.bytes = !strcmp(fmt, "S16_LE") ? 4 : !strcmp(fmt, "S24_3LE") ? 6 : 0;
	*rate = (unsigned)strtoul(hz, NULL, 10);
	if (T.bytes && T.frames >= 512) T.ring = tapraw_ring(T.fd, (unsigned long)T.frames * T.bytes);
	if (!T.ring) {
		fprintf(stderr, "zycap: the codec's ring (%s, %u) cannot be read\n", fmt, T.frames);
		source_mute();
		return false;
	}
	*c = (ear_codec){ at, copy, NULL, T.frames };
	return true;
}
