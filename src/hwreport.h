/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_HWREPORT_H
#define ZYPEROS_HWREPORT_H

/* The log pack's hardware report (about.txt's Hardware lines, src/xfer_screen.c):
 * what a tester's handheld has, in their logs, so nobody asks them to look
 * it up. Each device's platform file gathers the facts (plat_hw_facts, read
 * on the handheld from the kernel's log and /sys); this formats them and
 * holds the small readers of the kernel's text, which the host checks
 * (tools/hwreport-check.c). */

#include <stdbool.h>
#include <stddef.h>

#define HW_INPUTS 10

typedef struct {
	char panel[96];          /* which panel the kernel found, "" when it doesn't say */
	char inputs[HW_INPUTS][64];
	int  n_inputs;
	char gpu_kernel[128];    /* the GPU driver's own line in the kernel's log */
	char gpu_user[160];      /* the GL renderer and version the launcher got */
	char wifi[64];           /* the Wi-Fi chip's driver, "" for none up */
	int  closed_present;     /* the closed files on the card, of closed_total */
	int  closed_total;       /* -1: a device without closed files */
	/* The LEDs the kernel has (/sys/class/leds), how many and their names,
	 * "" where none is read; and a motor's power rail, its regulator's name,
	 * microvolts and state, "" where none is read: for the Brick's lights
	 * and rumble, which its next work needs facts about */
	char leds[256];
	char motor_rail[96];
	/* The memory and the swap, hw_memory_from's line, "" where unread (the
	 * host): whether a port that ran out of memory had zram to go to */
	char memory[256];
	/* The rate the memory runs at, hw_memory_rate_from's line, "" where
	 * unread (the host): how fast every game's memory is */
	char memory_rate[128];
#ifdef ZYPEROS_KIT_BUILD
	/* A test kit's (src/kit.h): the PMIC's registers as its kernel's
	 * regmap shows them, "addr: value" a line, "" where unread; and the
	 * lights' facts, a line each (src/device/brick_kit.c's hc_led_facts) */
	char pmic_regs[6144];
	char led_facts[2048];
#endif
	char boot_times[1024];   /* the start's own marks, a line each */
} hw_facts;

/* Room a test kit's report needs past a release's (src/xfer_screen.c's
 * buffers): its PMIC registers, eight a line, and its lights' facts */
#ifdef ZYPEROS_KIT_BUILD
#define HWREPORT_KIT_ROOM 10240
#else
#define HWREPORT_KIT_ROOM 0
#endif

/* The facts as about.txt's lines into out (n bytes): "Hardware:", then one
 * "  name: value" a fact, "-" for what is not known, and the start's marks
 * under "Boot times:". The length written. */
size_t hwreport_build(const hw_facts *f, char *out, size_t n);

/* The memory as one line of the report, into out (n bytes): the RAM the
 * kernel has and what is available, from /proc/meminfo's text (MemTotal,
 * MemAvailable), then each swap in /proc/swaps' text with its size, what is
 * in use and its priority, and for /dev/zram0, plastron's swap at every
 * start (its /etc/init.d/zram), the compressor (zcomp, its comp_algorithm's
 * text: the one in brackets) and the RAM its pages take (zmm, its mm_stat's
 * text: the third number, mem_used_total, in bytes); "no swap" for none.
 * "" where meminfo has no MemTotal. Any text may be "". In MB, rounded:
 *
 *   975 MB, 612 MB available; swap /dev/zram0 487 MB, 31 MB used
 *   (9 MB in RAM, lz4), priority 100 */
void hw_memory_from(const char *meminfo, const char *swaps, const char *zcomp,
                    const char *zmm, char *out, size_t n);

/* The same, from the files where it runs; "" on the host */
void hw_memory_text(char *out, size_t n);

/* The memory's rate as one line of the report, into out (n bytes), from its
 * devfreq device's files' text: cur_freq and available_frequencies in Hz,
 * and governor. "528 MHz (steps 528, performance)"; "333 MHz, NOT at its top
 * step, 528 MHz (...)" where the driver did not move it; and with no driver
 * for it (cur ""), that it runs as the loader set it, a rate no file says. */
void hw_memory_rate_from(const char *cur, const char *steps, const char *governor,
                         char *out, size_t n);

/* The same, from the kernel's devfreq device of the memory where it runs (the
 * RK3326's dmc, the H700's mbus); "" on the host */
void hw_memory_rate_text(char *out, size_t n);

/* The input devices' names from /proc/bus/input/devices' text, into out
 * (max of them): the number found */
int hw_inputs_from(const char *devices, char (*out)[64], int max);

/* The last line of the kernel's log text with `needle` in it, into out:
 * from the needle on, its timestamp gone. False when no line has it. */
bool hw_klog_line(const char *klog, const char *needle, char *out, size_t n);

/* The kernel's log as it is now into out (n bytes), "" where it can't be
 * read (the host) */
void hw_klog_text(char *out, size_t n);

/* The GL renderer and version, noted once the launcher's renderer is made
 * (main.c), "" on a renderer without GL; and what was noted */
void hw_note_gl(void);
const char *hw_gl(void);

/* The device's facts, read where it runs (src/device/<id>.c) */
void plat_hw_facts(hw_facts *f);   /* optional: the common facts only */

#endif
