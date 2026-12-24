/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-hwreport: the log pack's hardware report (src/hwreport.c): its
 * lines from the facts, "-" for what isn't known, nothing cut past its
 * buffer, and the readers of the kernel's text it is made from. */
#include <stdio.h>
#include <string.h>

#include "../src/hwreport.h"

static int fails, checks;

static void ck(int cond, const char *what)
{
	checks++;
	if (!cond) {
		fails++;
		printf("  FAIL %s\n", what);
	}
}

int main(void)
{
	hw_facts f;
	char out[2048], line[96], in[HW_INPUTS][64];
	static const char devices[] =
		"I: Bus=0019 Vendor=0001 Product=0001 Version=0100\n"
		"N: Name=\"axp2202-pek\"\nP: Phys=m1kbd/input2\n\n"
		"I: Bus=0003 Vendor=0000 Product=0000 Version=0000\n"
		"N: Name=\"brick-pad\"\nH: Handlers=event3 js0\n\n";
	static const char klog[] =
		"<6>[    0.512345] brick panel: 0x0b = 01 02 03 04 (11)\n"
		"<6>[    0.512400] brick panel: jd9168, with TrimUI's waits\n"
		"<6>[    1.002000] PVR_K:  301: Read BVNC 22.102.54.38 from HW device registers\n";

	memset(&f, 0, sizeof f);
	strcpy(f.panel, "jd9168, with TrimUI's waits");
	f.n_inputs = 2;
	strcpy(f.inputs[0], "brick-pad");
	strcpy(f.inputs[1], "axp2202-pek");
	strcpy(f.gpu_kernel, "PVR_K: 301: Read BVNC 22.102.54.38");
	strcpy(f.gpu_user, "PowerVR Rogue GE8300, OpenGL ES 3.2 build 1.19@6345021");
	strcpy(f.wifi, "xr829");
	f.closed_present = 14;
	f.closed_total = 14;
	strcpy(f.boot_times, "0.61 init\n0.72 closed\n\n1.43 card\n");
	strcpy(f.leds, "2: sunxi_led0r sunxi_led0g");
	strcpy(f.motor_rail, "axp2202-bldo3, 3300000 uV, enabled");
	hwreport_build(&f, out, sizeof out);
	ck(!strcmp(out,
	           "Hardware:\n"
	           "  Panel: jd9168, with TrimUI's waits\n"
	           "  Inputs: brick-pad, axp2202-pek\n"
	           "  GPU driver: PVR_K: 301: Read BVNC 22.102.54.38\n"
	           "  Graphics: PowerVR Rogue GE8300, OpenGL ES 3.2 build 1.19@6345021\n"
	           "  Wi-Fi: xr829\n"
	           "  Closed files: 14 of 14\n"
	           "  LEDs: 2: sunxi_led0r sunxi_led0g\n"
	           "  Motor rail: axp2202-bldo3, 3300000 uV, enabled\n"
	           "Boot times:\n"
	           "  0.61 init\n"
	           "  0.72 closed\n"
	           "  1.43 card\n"),
	   "the Brick's facts, a line each, the boot times indented and no empty line");

	memset(&f, 0, sizeof f);
	f.closed_total = -1;
	hwreport_build(&f, out, sizeof out);
	ck(!strcmp(out, "Hardware:\n  Panel: -\n  Inputs: -\n  GPU driver: -\n  Graphics: -\n  Wi-Fi: -\n"
	                "Boot times:\n  -\n"),
	   "nothing known: every value -, and no closed files, LEDs or motor rail line on a device "
	   "without them (the Pixel 2's report as before)");

	memset(&f, 0, sizeof f);
	memset(f.panel, 'x', sizeof f.panel - 1);
	memset(f.boot_times, 'y', sizeof f.boot_times - 1);
	ck(hwreport_build(&f, line, sizeof line) == sizeof line - 1 && strlen(line) == sizeof line - 1,
	   "a report longer than its buffer is cut there, never past it");

	ck(hw_inputs_from(devices, in, HW_INPUTS) == 2 && !strcmp(in[0], "axp2202-pek") && !strcmp(in[1], "brick-pad"),
	   "the input devices' names from /proc/bus/input/devices");
	ck(hw_inputs_from(devices, in, 1) == 1, "no more names than asked for");
	ck(hw_klog_line(klog, "brick panel: ", line, sizeof line) &&
	   !strcmp(line, "brick panel: jd9168, with TrimUI's waits"),
	   "the panel: the kernel log's last line about it");
	ck(hw_klog_line(klog, "PVR_K:", line, sizeof line) && !strncmp(line, "PVR_K:  301: Read BVNC", 22),
	   "the GPU driver's line");
	ck(!hw_klog_line(klog, "panfrost", line, sizeof line), "no line with it: false");

	/* The memory line: plastron's zram swap as Linux 7.1 shows it (mm_stat
	 * with nine numbers) and as the Brick's 4.9 does (seven), none, and a
	 * swap file a port added beside it */
	{
		static const char meminfo[] =
			"MemTotal:         998272 kB\nMemFree:          401234 kB\nMemAvailable:     626688 kB\n"
			"Buffers:               0 kB\n";
		static const char swaps[] =
			"Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n"
			"/dev/zram0                              partition\t499132\t\t31744\t\t100\n";
		static const char swaps2[] =
			"Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n"
			"/dev/zram0                              partition\t499132\t\t0\t\t100\n"
			"/mnt/SDCARD/swapfile                    file\t\t393212\t\t0\t\t-2\n";
		static const char none[] = "Filename\t\t\t\tType\t\tSize\t\tUsed\t\tPriority\n";
		static const char zcomp[] = "[lz4] \n";
		static const char mm71[] = "32505856  9437184 10485760        0 10485760      120        0        3        0\n";
		static const char mm49[] = "32505856  9437184 10485760        0 10485760      120        0\n";
		char mem[256];

		hw_memory_from(meminfo, swaps, zcomp, mm71, mem, sizeof mem);
		ck(!strcmp(mem, "975 MB, 612 MB available; swap /dev/zram0 487 MB, 31 MB used (10 MB in RAM, lz4), priority 100"),
		   "memory: the RAM, what is available, and zram0 with its compressor and the RAM its pages take");
		hw_memory_from(meminfo, swaps, "lzo [lz4] deflate \n", mm49, mem, sizeof mem);
		ck(!strcmp(mem, "975 MB, 612 MB available; swap /dev/zram0 487 MB, 31 MB used (10 MB in RAM, lz4), priority 100"),
		   "memory: the 4.9 kernel's zram, its other compressors and its shorter mm_stat");
		hw_memory_from(meminfo, none, "", "", mem, sizeof mem);
		ck(!strcmp(mem, "975 MB, 612 MB available; no swap"), "memory: no swap says so");
		hw_memory_from(meminfo, swaps2, zcomp, "", mem, sizeof mem);
		ck(!strcmp(mem, "975 MB, 612 MB available; swap /dev/zram0 487 MB, 0 MB used (lz4), priority 100"
		                "; swap /mnt/SDCARD/swapfile 384 MB, 0 MB used, priority -2"),
		   "memory: a swap file beside zram, each with its priority, and no mm_stat read");
		hw_memory_from("MemFree: 1 kB\n", swaps, zcomp, mm71, mem, sizeof mem);
		ck(!mem[0], "memory: no MemTotal, no line");
		hw_memory_from(meminfo, swaps2, zcomp, mm71, line, 40);
		ck(strlen(line) == 39, "memory: a line longer than its buffer is cut there");

		memset(&f, 0, sizeof f);
		f.closed_total = -1;
		hw_memory_from(meminfo, swaps, zcomp, mm71, f.memory, sizeof f.memory);
		hwreport_build(&f, out, sizeof out);
		ck(!strcmp(out, "Hardware:\n  Panel: -\n  Inputs: -\n  GPU driver: -\n  Graphics: -\n  Wi-Fi: -\n"
		                "  Memory: 975 MB, 612 MB available; swap /dev/zram0 487 MB, 31 MB used (10 MB in RAM, "
		                "lz4), priority 100\n"
		                "Boot times:\n  -\n"),
		   "the report: the memory line after Wi-Fi, where it was read");

		/* The memory's rate: at its one step; left by a driver that could
		 * not move it; a DDR of several steps slowed on purpose; and no
		 * driver, where no file says the rate */
		hw_memory_rate_from("528000000\n", "528000000\n", "performance\n", f.memory_rate, sizeof f.memory_rate);
		ck(!strcmp(f.memory_rate, "528 MHz (steps 528, performance)"), "memory rate: at its one step");
		hwreport_build(&f, out, sizeof out);
		ck(strstr(out, "priority 100\n  Memory rate: 528 MHz (steps 528, performance)\nBoot times:") != NULL,
		   "the report: the rate's line after the memory's");
		hw_memory_rate_from("333000000\n", "528000000\n", "userspace\n", mem, sizeof mem);
		ck(!strcmp(mem, "333 MHz, NOT at its top step, 528 MHz (steps 528, userspace)"),
		   "memory rate: a driver that did not move it says so");
		hw_memory_rate_from("328000000\n", "328000000 666000000 786000000 \n", "performance\n", mem, sizeof mem);
		ck(!strcmp(mem, "328 MHz, NOT at its top step, 786 MHz (steps 328 666 786, performance)"),
		   "memory rate: every step it has");
		hw_memory_rate_from("", "", "", mem, sizeof mem);
		ck(!strcmp(mem, "as the loader set it, no driver moves it"), "memory rate: no driver says so");
		hw_memory_rate_from("528000000", "528000000", "performance", line, 12);
		ck(strlen(line) == 11, "memory rate: a line longer than its buffer is cut there");
	}
#ifdef ZYPEROS_KIT_BUILD
	/* A test kit's report (src/kit.h; make check-kitbuild builds this with
	 * ZYPEROS_KIT_BUILD): the lights' facts a line each and the PMIC's
	 * registers eight a line, after the motor rail and before the boot
	 * times */
	memset(&f, 0, sizeof f);
	f.closed_total = -1;
	strcpy(f.motor_rail, "axp2202-bldo3, 3300000 uV, enabled");
	strcpy(f.led_facts, "LEDs: 23 (69 devices, max_brightness 255)\n\n5 V pin: gpio107 (PD11) out, 0\n"
	                    "led_anim: none");
	strcpy(f.pmic_regs, "00: 1f\n01: 00\n02: 3a\n03: 4b\n04: 00\n05: 80\n06: 01\n07: ff\n08: 12\n\n09: 34\n");
	hwreport_build(&f, out, sizeof out);
	ck(!strcmp(out, "Hardware:\n  Panel: -\n  Inputs: -\n  GPU driver: -\n  Graphics: -\n  Wi-Fi: -\n"
	                "  Motor rail: axp2202-bldo3, 3300000 uV, enabled\n"
	                "  LED facts:\n"
	                "    LEDs: 23 (69 devices, max_brightness 255)\n"
	                "    5 V pin: gpio107 (PD11) out, 0\n"
	                "    led_anim: none\n"
	                "  PMIC registers:\n"
	                "    00: 1f  01: 00  02: 3a  03: 4b  04: 00  05: 80  06: 01  07: ff\n"
	                "    08: 12  09: 34\n"
	                "Boot times:\n  -\n"),
	   "a kit: the lights' facts a line each, then the PMIC's registers eight a line, an empty line skipped");
#endif
	if (fails) {
		printf("hwreport: %d of %d checks failed\n", fails, checks);
		return 1;
	}
	printf("hwreport: %d checks passed\n", checks);
	return 0;
}
