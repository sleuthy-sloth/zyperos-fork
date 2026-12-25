/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef ZYPEROS_R36MAX_GPIO_H
#define ZYPEROS_R36MAX_GPIO_H

/* The R36Max's GPIO lines (src/device/devgpio.h), from ZyperOS's clone tree
 * (plastron/buildroot/board/r36s/dts/rk3326-gameconsole-r36s-clone-zyperos.dts)
 * and the R36Max stock trees (arkos4clone's rk3326-r36max-type{1,2,3}-linux.dts):
 * the clone tree's joypad keys and sticks, the DC port's charger line, the
 * OTG port's 5 V switch, the red light, the jack, both card slots and the
 * panel's lines. The three R36Max hardware types differ in the panel's reset
 * and enable lines and the amplifier, so the lines that only some have name
 * their type. POWER is the RK817's own key, no GPIO. */
#include "devgpio.h"

static const dev_gpio R36MAX_GPIO[] = {
	/* Keys: the clone tree's pins, pulled up, active low */
	{ 118, "gpio3 PC6", "DPAD-UP",    DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_UP },
	{ 119, "gpio3 PC7", "DPAD-DOWN",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_DOWN },
	{ 116, "gpio3 PC4", "DPAD-LEFT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_LEFT },
	{ 117, "gpio3 PC5", "DPAD-RIGHT", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_RIGHT },
	{ 112, "gpio3 PC0", "BTN-A",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_ACCEPT },
	{ 113, "gpio3 PC1", "BTN-B",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_BACK },
	{ 114, "gpio3 PC2", "BTN-X",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_X },
	{ 115, "gpio3 PC3", "BTN-Y",      DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_Y },
	{ 109, "gpio3 PB5", "TOP-LEFT",   DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L1 },
	{ 107, "gpio3 PB3", "TOP-RIGHT",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R1 },
	{ 110, "gpio3 PB6", "TOP-LEFT2",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L2 },
	{ 108, "gpio3 PB4", "TOP-RIGHT2", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R2 },
	{  77, "gpio2 PB5", "BTN_THUMBL", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_L3 },
	{  78, "gpio2 PB6", "BTN_THUMBR", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_R3 },
	{ 120, "gpio3 PD0", "BTN_SELECT", DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_SELECT },
	{ 121, "gpio3 PD1", "BTN_START",  DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_START },
	{ 106, "gpio3 PB2", "BTN_FN",     DEV_GPIO_KEYS, false, true, DEV_PULL_UP, "rocknix-singleadc-joypad", IN_MENU },
	/* Power and lights */
	{ 101, "gpio3 PA5", "dc-charger", DEV_GPIO_POWER, false, false, DEV_PULL_NONE, "gpio-charger", IN_NONE },
	{ 100, "gpio3 PA4", "vcc_host",   DEV_GPIO_POWER, true, false, DEV_PULL_NONE, "regulator-fixed", IN_NONE },
	{  17, "gpio0 PC1", "red:status", DEV_GPIO_LIGHTS, true, false, DEV_PULL_NONE, "gpio-leds", IN_NONE },
	/* The jack, the cards and the sticks' multiplexer */
	{  86, "gpio2 PC6", "hp-det",      DEV_GPIO_OTHER, false, false, DEV_PULL_UP, "simple-audio-card", IN_NONE },
	{   3, "gpio0 PA3", "sdmmc cd",    DEV_GPIO_OTHER, false, true, DEV_PULL_NONE, "sdmmc", IN_NONE },
	{   2, "gpio0 PA2", "sdio cd (TF2)", DEV_GPIO_OTHER, false, true, DEV_PULL_NONE, "sdio", IN_NONE },
	{  80, "gpio2 PC0", "amux-a",      DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{  79, "gpio2 PB7", "amux-b",      DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	{  76, "gpio2 PB4", "amux-en",     DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "rocknix-singleadc-joypad", IN_NONE },
	/* The panel and speaker: Type 1 and Type 3 share the panel lines, Type 2
	 * has its own; Type 1 alone has the amplifier line, and Type 2 its pwm0
	 * backlight (gpio0 PB7, function 1) */
	{ 111, "gpio3 PB7", "panel reset (Type 1/3)", DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "panel", IN_NONE },
	{ 123, "gpio3 PD3", "panel reset (Type 2)",   DEV_GPIO_OTHER, true, true, DEV_PULL_NONE, "panel", IN_NONE },
	{  13, "gpio0 PB5", "panel enable (Type 1/3)", DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "panel", IN_NONE },
	{  99, "gpio3 PA3", "panel enable (Type 2)",   DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "panel", IN_NONE },
	{ 103, "gpio3 PA7", "speaker amp (Type 1)",    DEV_GPIO_OTHER, true, false, DEV_PULL_NONE, "simple-audio-amplifier", IN_NONE },
};

#endif
