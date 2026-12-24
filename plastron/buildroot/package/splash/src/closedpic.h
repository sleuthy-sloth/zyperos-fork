/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * The missing-files picture: what a TrimUI handheld shows when its card lacks
 * the closed files ZyperOS Installer adds (its init's closed_check, the
 * player's own copy in the boot partition's closed/), most often a card
 * written from the image by another tool. ZyperOS's design/tools/genclosed.py
 * draws it, one a language, as closed-missing.bin and closed-missing-CODE.bin
 * beside the splash's frames: "TSPZ", one frame of every row, each byte less
 * the same byte of the pixel to its left, zlib'd, at the panel's size (the
 * Smart Pro S's turned onto its portrait panel already).
 *
 * The framebuffer splash (splash-fb.c, the Brick's and the Smart Pro's) shows
 * it as `splash missing`, which init.d/brick starts; the DRM splash (splash.c,
 * the Smart Pro S's) shows it when the start says the card can't start
 * (/tmp/zyperos-no-start). Either way it holds until POWER, then powers the
 * handheld off. ZyperOS's tools/closedpic-check.c holds this to the pictures.
 */
#ifndef SPLASH_CLOSEDPIC_H
#define SPLASH_CLOSEDPIC_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <zlib.h>

/* The picture for the boot screen's language (zylang, as the splash reads
 * it from the kernel's line), or English's: base is the path less ".bin" */
static inline const char *closedpic_path(const char *base)
{
	static char path[320];
	const char *lang = getenv("zylang");

	if (lang && *lang && strcmp(lang, "-") && strcmp(lang, "en") && !strchr(lang, '/')) {
		snprintf(path, sizeof path, "%s-%s.bin", base, lang);
		if (access(path, R_OK) == 0) return path;
	}
	snprintf(path, sizeof path, "%s.bin", base);
	return path;
}

static inline uint32_t closedpic_u32(const uint8_t *p)
{
	return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}

/* file's picture into out (w x h pixels, a row after another): 0, or -1 for
 * a file that is not "TSPZ", is another size, or does not unpack whole */
static inline int closedpic_decode(const uint8_t *file, size_t n, uint32_t *out, unsigned w, unsigned h)
{
	size_t stride = (size_t)w * 4;

	if (n < 24 || memcmp(file, "TSPZ", 4) ||
	    (unsigned)(file[4] | file[5] << 8) != w || (unsigned)(file[6] | file[7] << 8) != h ||
	    !(file[8] | file[9] << 8))
		return -1;
	uint32_t at = closedpic_u32(file + 12);
	if ((size_t)at + 8 > n) return -1;
	unsigned first = file[at] | file[at + 1] << 8, rows = file[at + 2] | file[at + 3] << 8;
	uint32_t length = closedpic_u32(file + at + 4);
	if (first != 0 || rows != h || (size_t)at + 8 + length > n) return -1;
	uLongf size = (uLongf)stride * h;
	if (uncompress((uint8_t *)out, &size, file + at + 8, length) != Z_OK || size != stride * h) return -1;
	for (unsigned y = 0; y < h; y++) {
		uint8_t *row = (uint8_t *)out + y * stride;

		for (size_t i = 4; i < stride; i++) row[i] += row[i - 4];
	}
	return 0;
}

/* The picture for the boot screen's language from base (closedpic_path)
 * into out: 0, or -1 when there is none of this size */
static inline int closedpic_load(const char *base, uint32_t *out, unsigned w, unsigned h)
{
	FILE *f = fopen(closedpic_path(base), "rb");
	uint8_t *file = NULL;
	long len = -1;
	int got = -1;

	if (!f) return -1;
	if (fseek(f, 0, SEEK_END) == 0 && (len = ftell(f)) > 0 && fseek(f, 0, SEEK_SET) == 0 &&
	    (file = malloc(len)) && fread(file, 1, len, f) == (size_t)len)
		got = closedpic_decode(file, len, out, w, h);
	fclose(f);
	free(file);
	return got;
}

#ifdef __linux__
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <sys/ioctl.h>

/* Until POWER is pressed on any input device that has it: the pad's, the
 * PMIC's power key */
static inline void closedpic_wait_power(void)
{
	struct pollfd fds[16];
	int n = 0;
	DIR *dir = opendir("/dev/input");
	struct dirent *e;

	while (dir && n < 16 && (e = readdir(dir))) {
		char path[300];
		unsigned long keys[KEY_MAX / (8 * sizeof(long)) + 1] = { 0 };

		if (strncmp(e->d_name, "event", 5)) continue;
		snprintf(path, sizeof path, "/dev/input/%s", e->d_name);
		int fd = open(path, O_RDONLY | O_CLOEXEC);
		if (fd < 0) continue;
		if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof keys), keys) >= 0 &&
		    keys[KEY_POWER / (8 * sizeof(long))] >> (KEY_POWER % (8 * sizeof(long))) & 1) {
			fds[n].fd = fd;
			fds[n++].events = POLLIN;
		} else {
			close(fd);
		}
	}
	if (dir) closedir(dir);
	if (!n) {
		/* No power key to wait for: the picture stays */
		for (;;) pause();
	}
	for (;;) {
		if (poll(fds, n, -1) <= 0) continue;
		for (int i = 0; i < n; i++) {
			struct input_event ev;

			if (!(fds[i].revents & POLLIN)) continue;
			while (read(fds[i].fd, &ev, sizeof ev) == sizeof ev)
				if (ev.type == EV_KEY && ev.code == KEY_POWER && ev.value == 1) return;
		}
	}
}
#endif

#endif
