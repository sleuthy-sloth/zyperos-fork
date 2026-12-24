// SPDX-License-Identifier: GPL-3.0-only
/*
 * How the RG35XX SP's boot loader tells an LPDDR3 board from an LPDDR4 one:
 * sunxi_dram_strap as board/rg35xxsp/u-boot/patches/0003 writes it (strap.h,
 * cut out of the patch by tools/rg35xxsp-memory-check.sh), its pins made up
 * here. 1.2 V is too much for LPDDR4, so it may come only from ten reads of
 * 14; every other answer has to be the configuration's memory and voltage.
 */
#include <stdio.h>
#include <stdlib.h>

typedef unsigned char u8;
typedef unsigned int u32;
#define ARRAY_SIZE(a) ((int)(sizeof(a) / sizeof *(a)))
#define SUNXI_GPH(n) (n)
#define __section(s)
enum { SUNXI_GPIO_INPUT = 0, SUNXI_GPIO_PULL_DISABLE = 0, SUNXI_GPIO_PULL_UP = 1 };
enum { SUNXI_DRAM_TYPE_LPDDR3 = 7, SUNXI_DRAM_TYPE_LPDDR4 };
struct dram_para {
	u32 clk;
	int type;
	u32 dx_odt, dx_dri, ca_dri, odt_en, tpr0, tpr2, tpr6, tpr10, tpr11, tpr12;
};
/* What the defconfig says, LPDDR4 */
#define CONFIG_DRAM_CLK 672
#define CONFIG_DRAM_SUNXI_TPR0 0
#define CONFIG_DRAM_SUNXI_TPR2 1
#define CONFIG_AXP_DCDC3_VOLT 1100
static const struct dram_para para = { .clk = CONFIG_DRAM_CLK, .type = SUNXI_DRAM_TYPE_LPDDR4 };

/* Port H: each pin's function and pull, and what the pins read each time */
static int fn[16], pull[16], seq[10], reads, ms, early;

static int sunxi_gpio_get_cfgpin(u32 p) { return fn[p]; }
static void sunxi_gpio_set_cfgpin(u32 p, u32 v) { fn[p] = v; }
static void sunxi_gpio_set_pull(u32 p, u32 v) { pull[p] = v; }
static void mdelay(int n) { ms += n; }
static int gpio_get_value(unsigned p)
{
	int s = reads++ / 4;

	/* An input, pulled up for 10 ms, and one of ten reads */
	if (fn[p] != SUNXI_GPIO_INPUT || pull[p] != SUNXI_GPIO_PULL_UP || ms < 10 || s > 9) {
		early = 1;
		return 0;
	}
	return seq[s] >> (p == 10 ? 3 : p - 6) & 1;
}

#include "strap.h"

static int lpddr3s;

static int run(void)
{
	int i, want = 1, mv, left = 0;

	for (i = 0; i < 16; i++) {
		fn[i] = 7;
		pull[i] = 0;
	}
	reads = ms = early = 0;
	board_para = &para;
	mv = sunxi_dram_strap();
	for (i = 0; i < 10; i++)
		if (seq[i] != 14)
			want = 0;
	for (i = 0; i < 16; i++)
		if (fn[i] != 7 || pull[i])
			left = 1;
	lpddr3s += mv == 1200;
	return !early && !left && reads == 40 &&
	       (want ? mv == 1200 && board_para->type == SUNXI_DRAM_TYPE_LPDDR3 && board_para->clk == 672
		     : mv == 1100 && board_para == &para);
}

int main(void)
{
	int fails = 0, bad = 0, n = 0, b, o, f, e, k;

	for (b = 0; b < 16; b++) {
		for (k = 0; k < 10; k++)
			seq[k] = b;
		if (!run()) {
			printf("  FAIL a board whose pins read %d\n", b);
			fails++;
		}
	}
	if (!fails)
		printf("  ok   pins that read 14 ten times are LPDDR3 at 1.2 V, the 15 other answers LPDDR4 at 1.1 V\n");
	if (lpddr3s != 1) {
		printf("  FAIL %d of the 16 answers get 1.2 V\n", lpddr3s);
		fails++;
	}

	/* One read, or a run of them, of another value, at every place */
	lpddr3s = 0;
	for (b = 0; b < 16; b++)
		for (o = 0; o < 16; o++)
			for (f = 0; f < 10; f++)
				for (e = f; e < 10; e++) {
					if (o == b || (!f && e == 9))
						continue;
					for (k = 0; k < 10; k++)
						seq[k] = k >= f && k <= e ? o : b;
					bad += !run();
					n++;
				}
	if (bad || lpddr3s) {
		printf("  FAIL reads that do not agree: %d of %d wrong, %d at 1.2 V\n", bad, n, lpddr3s);
		fails++;
	} else {
		printf("  ok   reads that do not agree are LPDDR4 at 1.1 V, never 1.2 V (%d of them)\n", n);
	}
	return fails != 0;
}
