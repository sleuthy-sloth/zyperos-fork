/* SPDX-License-Identifier: GPL-3.0-only */
/* POWER, to turn the handheld on: how long it is held, kept by the power
 * chip (1.1.3).
 *
 * A handheld that is off is started by its power chip, which waits for the
 * key to be down for a time of its own before it turns anything on, and
 * keeps that time in a register for as long as it has a battery: 500 ms on
 * the RK817 as the Pixel 2 and the R36S come (0xF7 read 0x06 on mine), one
 * second on the AXP717 as TrimUI left the Brick's. The shortest the chip has
 * is what a start should need, so ZyperOS sets that, at every start, for the
 * next one, and MENU > System > Power Button > Turn On gives the longer
 * ones back to a player whose handheld starts in a bag (my pick, 2026-12-22:
 * the shortest by default, the chip's other times to choose from).
 *
 * The chips (src/device/pwron_chips.h), each from its datasheet:
 *   RK817 (RK809 the same), PMIC_PWRON_KEY 0xF7, bit 7 PWRON_ON_TIME:
 *     0 is 500 ms, 1 is 100 ms (RK817 datasheet Rev 2.1, the register's
 *     table). The other bits are the long press that forces it off and the
 *     key's interrupt times, and stay as they are.
 *   AXP717 (the AXP2202 of Allwinner's kernels), 0x26, bits 1:0 ONLEVEL:
 *     128 ms, 512 ms, 1 s, 2 s (AXP717 datasheet V1.2, 6.15.2.25). Bits 3:2
 *     and 5:4 are the forced power-off and the long press, and stay.
 * On my Pixel 2 and R36S, bit 7 set from Linux, a press started each after a
 * power-off, and a restart through the chip's own off and on kept it
 * (2026-12-22). A battery run flat or taken out puts the chip's own time
 * back, until the next start sets it again.
 *
 * The register is reached over the I2C bus's device file with the address
 * taken beside the kernel's own driver for the chip (I2C_SLAVE_FORCE), one
 * read and at most one write: no kernel here has a file for this time (the
 * RK817's key driver has none; Linux's axp20x-pek has one, on a register
 * the AXP717 does not have it in). Only the time's own bits are written.
 *
 * Plain C, no SDL, so tools/pwron-check.c links it. */
#ifndef ZYPEROS_PWRON_H
#define ZYPEROS_PWRON_H

#include <stdbool.h>

#define PWRON_TIMES 4
/* The setting in the device database: the time in ms. None, or 0, is the
 * chip's shortest, the default. */
#define PWRON_KEY "power.on_ms"

typedef struct { unsigned short ms; unsigned char bits; } pwron_time;

typedef struct pwron_chip {
	/* What the chip's kernel device is named (/sys/bus/i2c/devices/
	 * N-00AA/name), any of these words in it, space separated */
	const char   *names;
	unsigned char addr;   /* on its bus */
	unsigned char reg;    /* the register the time is in */
	unsigned char mask;   /* the time's bits in it */
	unsigned char n;      /* how many times it has */
	pwron_time    times[PWRON_TIMES];   /* the shortest first */
} pwron_chip;

/* The chips themselves are in src/device/pwron_chips.h, for the profiles */

/* A chip's registers: the real ones (pwron_open), or a check's own */
typedef struct pwron_bus {
	int  (*get)(void *ctx, unsigned char reg);                   /* 0 to 255, or -1 */
	int  (*set)(void *ctx, unsigned char reg, unsigned char v);  /* 0, or -1 */
	void  *ctx;
} pwron_bus;

/* Which of the chip's times `ms` asks for: that one, else the nearest, the
 * shorter of two as near; 0 (the shortest) for 0 */
int pwron_index(const pwron_chip *c, unsigned ms);

/* The time the chip has now, in ms. False when it cannot be read, or the
 * register says none of the chip's times. */
bool pwron_get(const pwron_chip *c, const pwron_bus *b, unsigned *ms);

/* The chip's time set to the one `ms` asks for (pwron_index): only the
 * time's bits change, nothing is written when it is that already, and it is
 * read back. False when the chip did not take it. */
bool pwron_set(const pwron_chip *c, const pwron_bus *b, unsigned ms);

/* The I2C bus the chip is on, from `sysdir` (/sys/bus/i2c/devices): the
 * entry at the chip's address whose name has one of the chip's words. -1
 * for none. */
int pwron_find_bus(const pwron_chip *c, const char *sysdir);

/* The handheld's own chip, found and opened: false where it is not there
 * (a computer, a kernel without the bus's device file). pwron_close after. */
bool pwron_open(const pwron_chip *c, pwron_bus *out);
void pwron_close(pwron_bus *b);

#endif
