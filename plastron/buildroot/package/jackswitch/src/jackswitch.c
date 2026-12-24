/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * jackswitch: sound follows the headphone jack.
 *
 * The kernel sees headphones go in and out (the RK817's "Headphones" input
 * device reports SW_HEADPHONE_INSERT), but nothing in it moves the sound:
 * the codec's "Playback Mux" stays on whatever it was set to. This sets it
 * to HP while headphones are in and to the speaker's output otherwise, once
 * at startup and then on every change. It sleeps in read() in between.
 *
 * The mux powers one of the codec's two outputs (upstream rk817_codec.c):
 * HP, the headphone output, or SPK, the RK817's own class D. The speaker's
 * output is the sound card's: HP where the card has an "Internal Speakers
 * Switch", the pin switch of a speaker on an amplifier fed from the
 * headphone output (ROCKNIX's EE clone's rk817-sound-amplified, which the
 * R36S's clone boards with an amplifier line use), SPK everywhere else, as
 * alsa-ucm-conf picks it for these cards (ucm2/Rockchip/rk817-sound/
 * HiFi.conf, its "Internal Speakers Switch" condition, at v1.2.13).
 *
 * Or one output for good, where the jack cannot be trusted: OUTPUT=HP or
 * OUTPUT=SPK in /etc/default/jackswitch (the R36S's, board/r36s/
 * rootfs-overlay), or zyaudio=HP or zyaudio=SPK on the kernel's line, which
 * wins (on the R36S, zy_audio= in r36s-boot.txt), so a tester can try the
 * other one without building anything. zyaudio=JACK on the kernel's line
 * follows the jack over the file's output: the R36S's clone boards, whose
 * jack works, boot with it (board/r36s/boot-prelude.cmd).
 *
 * A speaker on the headphone output plays beside the headphones unless its
 * own switch turns it off, and a jack read the wrong way round would turn it
 * off with nothing in the jack. So it is turned off only on a board whose
 * device tree says its jack is proven (JACK_PROVEN below).
 */
#include <alsa/asoundlib.h>
#include <ctype.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#define BIT_IS_SET(array, bit) ((array)[(bit) / 8] & (1 << ((bit) % 8)))

static int open_headphone_jack(void)
{
	for (int i = 0; i < 32; i++) {
		char path[32];
		unsigned char switches[SW_MAX / 8 + 1] = { 0 };

		snprintf(path, sizeof(path), "/dev/input/event%d", i);
		int fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd < 0)
			continue;
		if (ioctl(fd, EVIOCGBIT(EV_SW, sizeof(switches)), switches) >= 0 &&
		    BIT_IS_SET(switches, SW_HEADPHONE_INSERT))
			return fd;
		close(fd);
	}
	return -1;
}

static int headphones_in(int fd)
{
	unsigned char switches[SW_MAX / 8 + 1] = { 0 };

	if (ioctl(fd, EVIOCGSW(sizeof(switches)), switches) < 0)
		return 0;
	return BIT_IS_SET(switches, SW_HEADPHONE_INSERT) != 0;
}

static void log_to_kernel(const char *text)
{
	int fd = open("/dev/kmsg", O_WRONLY | O_CLOEXEC);

	if (fd >= 0) {
		write(fd, text, strlen(text));
		close(fd);
	}
}

/* "HP", "SPK" or "JACK" after `key` in the file at `path` (a word starting
 * at a line's or a space's edge), else NULL. */
static const char *mode_in(const char *path, const char *key)
{
	static const char *const modes[] = { "HP", "SPK", "JACK" };
	static char buf[4096];
	size_t klen = strlen(key);
	ssize_t n;
	int fd = open(path, O_RDONLY | O_CLOEXEC);

	if (fd < 0)
		return NULL;
	n = read(fd, buf, sizeof(buf) - 1);
	close(fd);
	if (n <= 0)
		return NULL;
	buf[n] = 0;
	for (char *p = buf; (p = strstr(p, key)); p += klen) {
		const char *v = p + klen;

		if (p != buf && !isspace((unsigned char)p[-1]))
			continue;
		for (size_t m = 0; m < sizeof(modes) / sizeof(modes[0]); m++) {
			size_t len = strlen(modes[m]);

			if (!strncmp(v, modes[m], len) && (!v[len] || isspace((unsigned char)v[len])))
				return modes[m];
		}
	}
	return NULL;
}

/* The speaker's output: HP where the card has an "Internal Speakers Switch"
 * (a speaker on an amplifier fed from the headphone output), else SPK, the
 * codec's class D, as alsa-ucm-conf's rk817-sound HiFi.conf picks it */
static const char *speaker_output(snd_ctl_t *ctl)
{
	snd_ctl_elem_id_t *id;
	snd_ctl_elem_info_t *info;

	snd_ctl_elem_id_alloca(&id);
	snd_ctl_elem_info_alloca(&info);

	snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
	snd_ctl_elem_id_set_name(id, "Internal Speakers Switch");
	snd_ctl_elem_info_set_id(info, id);
	return snd_ctl_elem_info(ctl, info) < 0 ? "SPK" : "HP";
}

/* Picks the mux item by name, so it doesn't depend on the order */
static int set_output(snd_ctl_t *ctl, const char *output)
{
	snd_ctl_elem_id_t *id;
	snd_ctl_elem_info_t *info;
	snd_ctl_elem_value_t *value;

	snd_ctl_elem_id_alloca(&id);
	snd_ctl_elem_info_alloca(&info);
	snd_ctl_elem_value_alloca(&value);

	snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
	snd_ctl_elem_id_set_name(id, "Playback Mux");
	snd_ctl_elem_info_set_id(info, id);
	if (snd_ctl_elem_info(ctl, info) < 0)
		return -1;

	unsigned int items = snd_ctl_elem_info_get_items(info);
	for (unsigned int item = 0; item < items; item++) {
		snd_ctl_elem_info_set_item(info, item);
		if (snd_ctl_elem_info(ctl, info) < 0)
			return -1;
		if (strcmp(snd_ctl_elem_info_get_item_name(info), output))
			continue;
		snd_ctl_elem_value_set_id(value, id);
		snd_ctl_elem_value_set_enumerated(value, 0, item);
		return snd_ctl_elem_write(ctl, value) < 0 ? -1 : 0;
	}
	return -1;
}

/* A property at the root of the device tree of a board where a log shows the
 * jack reading "out" with nothing in it. plastron/scripts/r36s-panel.py
 * writes it into the overlays of the boards in its JACK_PROVEN, each with its
 * proof. */
#define JACK_PROVEN "/proc/device-tree/zyperos,jack-proven"

/* The speaker's own switch, where it has one: the pin switch of a speaker on
 * an amplifier fed from the headphone output. That speaker hears whatever
 * the headphone output plays, so with headphones in it is turned off, and
 * on again when they come out, as alsa-ucm-conf's rk817-sound HiFi.conf
 * turns "Internal Speakers Switch" off for its Headphones device. Without
 * it the speaker played on with headphones in (board Y3506_V04_20250529
 * 2548, 2026-12-18). Without a proven jack it stays on: a board that read
 * "in" with nothing in its jack (Y3506_V05_20251215 2601, 2026-12-21) would
 * play nothing at all. */
static int set_speaker(snd_ctl_t *ctl, int on)
{
	snd_ctl_elem_id_t *id;
	snd_ctl_elem_value_t *value;

	snd_ctl_elem_id_alloca(&id);
	snd_ctl_elem_value_alloca(&value);

	snd_ctl_elem_id_set_interface(id, SND_CTL_ELEM_IFACE_MIXER);
	snd_ctl_elem_id_set_name(id, "Internal Speakers Switch");
	snd_ctl_elem_value_set_id(value, id);
	snd_ctl_elem_value_set_boolean(value, 0, on);
	return snd_ctl_elem_write(ctl, value) < 0 ? -1 : 0;
}

/* The mux's output for a state of the jack, and the speaker's own switch
 * where it hangs on the headphone output, logged so a card's log says which
 * output played */
static int follow(snd_ctl_t *ctl, const char *speaker, int proven, int headphones)
{
	const char *output = headphones ? "HP" : speaker;
	int ret = set_output(ctl, output);
	int on_hp = !strcmp(speaker, "HP");
	int off = headphones && proven;
	char line[160];

	if (ret >= 0 && on_hp)
		ret = set_speaker(ctl, !off);
	if (ret < 0)
		snprintf(line, sizeof(line), "jackswitch: can't set Playback Mux %s%s\n", output,
			 on_hp ? " or the speaker's switch" : "");
	else
		snprintf(line, sizeof(line), "jackswitch: headphones %s, Playback Mux %s (the speaker on %s%s%s)\n",
			 headphones ? "in" : "out", output, speaker,
			 on_hp ? (off ? ", its switch off" : ", its switch on") : "",
			 on_hp && !proven ? ", this board's jack not proven" : "");
	log_to_kernel(line);
	return ret;
}

int main(void)
{
	const char *fixed = mode_in("/proc/cmdline", "zyaudio=");
	const char *speaker;
	int proven = access(JACK_PROVEN, F_OK) == 0;
	snd_ctl_t *ctl = NULL;
	int fd;

	if (!fixed)
		fixed = mode_in("/etc/default/jackswitch", "OUTPUT=");
	if (fixed && !strcmp(fixed, "JACK"))
		fixed = NULL;
	if (fixed) {
		char line[64];

		if (snd_ctl_open(&ctl, "hw:0", 0) < 0 || set_output(ctl, fixed) < 0) {
			log_to_kernel("jackswitch: can't set Playback Mux\n");
			sleep(10);
			return 1;
		}
		snprintf(line, sizeof(line), "jackswitch: Playback Mux %s for good\n", fixed);
		log_to_kernel(line);
		/* init respawns us if we end */
		for (;;)
			pause();
	}

	fd = open_headphone_jack();

	if (fd < 0 || snd_ctl_open(&ctl, "hw:0", 0) < 0) {
		log_to_kernel("jackswitch: no headphone jack or no sound card\n");
		/* init respawns us; don't spin */
		sleep(10);
		return 1;
	}

	speaker = speaker_output(ctl);
	if (follow(ctl, speaker, proven, headphones_in(fd)) < 0) {
		sleep(10);
		return 1;
	}

	struct input_event event;
	while (read(fd, &event, sizeof(event)) == sizeof(event)) {
		if (event.type == EV_SW && event.code == SW_HEADPHONE_INSERT)
			follow(ctl, speaker, proven, event.value);
	}
	return 1;
}
