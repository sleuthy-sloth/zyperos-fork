/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36HPROMAX_GPIO_H
#define ZYPEROS_R36HPROMAX_GPIO_H

/* The R36H Pro Max's GPIO lines (src/device/devgpio.h): the R36S's tree's,
 * which it boots (r36s_gpio.h), but for the two its board's overlay gives
 * the joypad (plastron's board/r36s/overlays/board-r45hv22.dts): FN on
 * GPIO0_B5, active low and pulled up, and the motor's line, GPIO2_C5,
 * active high, as board HL-R46H-V20 has it. No unit's motor has been felt
 * yet: the one tried stayed still at every strength. */
#include "r36s_gpio.h"

static const dev_gpio R36HPROMAX_GPIO[] = {
	R36S_GPIO_BEFORE_FN,
	{  13, "gpio0 PB5", "BTN_FN",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_MENU },
	R36S_GPIO_AFTER_FN,
	{  85, "gpio2 PC5", "motor (rumble-gpios)", DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
};

#endif
