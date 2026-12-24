/* SPDX-License-Identifier: GPL-3.0-or-later */
/*
 * Host checks for the AXP2202 gauge's counter word in the log:
 * axp2202_fg_word and axp2202_fg_say, with AXP2202_FG_MCOUL_H, taken out of
 * the kernel patch as they stand
 * (linux/patches/0074-AXP2202-the-gauge-s-counter-word-in-the-log.patch) into
 * rule.c, and run here against a power chip of registers whose FG_ADDR opens
 * the gauge's own words on FG_DATA_H and _L. plastron's `make
 * gauge-word-check` builds it; no Docker, no kernel, no device. The one write
 * is TrimUI's (0x2e to FG_ADDR), every FG register is touched under the
 * driver's lock, and the line says the word, whether it ran over, the level
 * and the voltage.
 */
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* The registers, as the kernel's axp2101.h has them, and the driver's mark */
#define AXP2202_GAUGE_CONFIG    0xa2
#define AXP2202_GAUGE_SOC       0xa4
#define AXP2202_GAUGE_FG_ADDR   0xb0
#define AXP2202_GAUGE_FG_DATA_H 0xb2
#define AXP2202_GAUGE_FG_DATA_L 0xb3
#define AXP2202_VBAT_H          0xc4
#define AXP2202_CFG_UPDATE_MARK (1u << 4)

struct regmap {
	unsigned int reg[256];
	unsigned int fg[256];    /* the gauge's words, by FG_ADDR */
	bool addr_wrong;         /* FG_ADDR reads back something else */
	int writes;
	unsigned int wreg, wval; /* the last write */
	bool unlocked_fg;        /* an FG register touched without the lock */
};
struct mutex { int held; };
struct axp2202_device_info {
	struct regmap *regmap;
	struct mutex limit_lock;
};

static int fails, checks;
static char said[256];

static void pr_info(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(said, sizeof said, fmt, ap);
	va_end(ap);
}

static struct axp2202_device_info *g_di;

static bool fg_reg(unsigned int r)
{
	return r == AXP2202_GAUGE_FG_ADDR || r == AXP2202_GAUGE_FG_DATA_H || r == AXP2202_GAUGE_FG_DATA_L;
}

static unsigned int chip_read(struct regmap *m, unsigned int r)
{
	if (fg_reg(r) && !g_di->limit_lock.held) m->unlocked_fg = true;
	switch (r) {
	case AXP2202_GAUGE_FG_ADDR: return m->addr_wrong ? (m->reg[r] ^ 1u) : m->reg[r];
	case AXP2202_GAUGE_FG_DATA_H: return m->fg[m->reg[AXP2202_GAUGE_FG_ADDR] & 0xff] >> 8;
	case AXP2202_GAUGE_FG_DATA_L: return m->fg[m->reg[AXP2202_GAUGE_FG_ADDR] & 0xff] & 0xff;
	default: return m->reg[r & 0xff];
	}
}

static int regmap_read(struct regmap *m, unsigned int r, unsigned int *v)
{
	*v = chip_read(m, r);
	return 0;
}

static int regmap_bulk_read(struct regmap *m, unsigned int r, void *out, size_t n)
{
	uint8_t *b = out;

	for (size_t i = 0; i < n; i++) b[i] = (uint8_t)chip_read(m, r + (unsigned int)i);
	return 0;
}

static int regmap_write(struct regmap *m, unsigned int r, unsigned int v)
{
	if (fg_reg(r) && !g_di->limit_lock.held) m->unlocked_fg = true;
	m->reg[r & 0xff] = v & 0xff;
	m->writes++;
	m->wreg = r;
	m->wval = v;
	return 0;
}

static void mutex_lock(struct mutex *l)
{
	if (l->held) { fails++; printf("FAIL: limit_lock taken twice\n"); }
	l->held = 1;
}

static void mutex_unlock(struct mutex *l)
{
	if (!l->held) { fails++; printf("FAIL: limit_lock let go without being held\n"); }
	l->held = 0;
}

#include "rule.c"

static void check(bool ok, const char *what)
{
	checks++;
	if (ok) {
		printf("  ok   %s\n", what);
	} else {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

/* A chip with the model's mark, the level, 3712 mV (with the two bits over
 * VBAT's 14 set, which the driver masks) and the counter's word */
static void chip(struct regmap *m, unsigned int word)
{
	memset(m, 0, sizeof *m);
	m->reg[AXP2202_GAUGE_CONFIG] = AXP2202_CFG_UPDATE_MARK | 0x01;
	m->reg[AXP2202_GAUGE_SOC] = 51;
	m->reg[AXP2202_VBAT_H] = 0xc0 | (3712 >> 8);
	m->reg[AXP2202_VBAT_H + 1] = 3712 & 0xff;
	m->reg[AXP2202_GAUGE_FG_ADDR] = 0x07;   /* left elsewhere before */
	m->fg[0x2e] = word;
	m->fg[0x07] = 0x5a5a;                   /* the word another address holds */
}

int main(void)
{
	struct regmap m;
	struct axp2202_device_info di = { .regmap = &m };
	unsigned int word = 0;
	char want[256];

	g_di = &di;
	printf("gauge-word-check: the AXP2202 gauge's counter word (kernel patch 0074)\n");

	chip(&m, 0x0000);
	axp2202_fg_say(&di, "at the start");
	check(!strcmp(said, "axp2202: the gauge's counter at the start: 0x0000 (in range), level 51%, 3712 mV\n"),
	      "0x0000: in range, with the level and the voltage (VBAT's top two bits masked)");
	check(m.writes == 1 && m.wreg == AXP2202_GAUGE_FG_ADDR && m.wval == 0x2e,
	      "  ...one write, TrimUI's: 0x2e to FG_ADDR, and nothing else written");
	check(!m.unlocked_fg && !di.limit_lock.held, "  ...every FG register under the driver's lock, and the lock let go");

	chip(&m, 0xffff);
	axp2202_fg_say(&di, "every 10 minutes");
	check(!strcmp(said, "axp2202: the gauge's counter every 10 minutes: 0xffff (in range), level 51%, 3712 mV\n"),
	      "0xffff: in range (a counter just under nought)");

	chip(&m, 0x0123);
	axp2202_fg_say(&di, "every 10 minutes");
	check(!strcmp(said, "axp2202: the gauge's counter every 10 minutes: 0x0123 (ran over), level 51%, 3712 mV\n"),
	      "0x0123: ran over");
	chip(&m, 0x8000);
	axp2202_fg_say(&di, "at the start");
	check(strstr(said, ": 0x8000 (ran over),") != NULL, "0x8000: ran over");

	chip(&m, 0x0042);
	check(axp2202_fg_word(&di, &word) == 0 && word == 0x0042,
	      "the word as the gauge_word file gives it: 0x0042, not the 0x5a5a the old address held");
	check(m.writes == 1 && !m.unlocked_fg && !di.limit_lock.held, "  ...one write, under the lock, let go");

	chip(&m, 0x0123);
	m.reg[AXP2202_GAUGE_CONFIG] = 0x01;
	axp2202_fg_say(&di, "at the start");
	snprintf(want, sizeof want, "axp2202: the gauge's counter at the start: not read (%d), level 51%%, 3712 mV\n", -ENODATA);
	check(!strcmp(said, want), "no battery model loaded (GAUGE_CONFIG bit 4 clear): not read, the level and voltage still said");
	check(m.writes == 1 && m.wreg == AXP2202_GAUGE_FG_ADDR && !di.limit_lock.held,
	      "  ...still only the one write, and the lock let go");

	chip(&m, 0x0123);
	m.addr_wrong = true;
	axp2202_fg_say(&di, "at the start");
	snprintf(want, sizeof want, "axp2202: the gauge's counter at the start: not read (%d), level 51%%, 3712 mV\n", -EIO);
	check(!strcmp(said, want), "FG_ADDR not reading back 0x2e: not read, no word of another address said");
	check(!di.limit_lock.held, "  ...and the lock let go");

	if (fails) {
		printf("gauge-word-check: %d of %d failed\n", fails, checks);
		return 1;
	}
	printf("gauge-word-check: all %d passed\n", checks);
	return 0;
}
