/* SPDX-License-Identifier: GPL-3.0-only */
/* The BatleXP G350's core options (src/device/profile.h, coreopts), given at
 * run time under the player's own rows (src/coreopts.h); the ones every device
 * takes are in src/coreopts.c.
 *
 * None is measured on a G350 yet. It has the Pixel 2's chip, GPU and PWM0
 * rumble motor (RK3326, Mali-G31 under Panfrost, FF_RUMBLE on the joypad), so
 * it starts with the Pixel 2's options (src/device/pixel2_coreopts.c), whose
 * measurements are written there — including the N64 Rumble Pak and PrBoom's
 * rumble. */
#include "profile.h"

const dev_default dev_coreopts_g350[] = {
	/* flycast2021, the Dreamcast's, at 320x240 */
	{ "coreopt..reicast_internal_resolution", "320x240" },
	/* Mupen64Plus-Next, the Nintendo 64's second core: GLideN64 at 320x240,
	 * no framebuffer emulation (Panfrost on the Mali-G31), Rumble Pak in */
	{ "coreopt..mupen64plus-43screensize", "320x240" },
	{ "coreopt.N64.mupen64plus-EnableFBEmulation", "False" },
	{ "coreopt.N64.mupen64plus-pak1", "rumble" },
	/* ParallelN64, the Nintendo 64's default, with the Rumble Pak in */
	{ "coreopt.N64.parallel-n64-gfxplugin", "glide64" },
	{ "coreopt.N64.parallel-n64-gfxplugin-accuracy", "medium" },
	{ "coreopt.N64.parallel-n64-framerate", "fullspeed" },
	{ "coreopt.N64.parallel-n64-rspplugin", "hle" },
	{ "coreopt.N64.parallel-n64-cpucore", "dynamic_recompiler" },
	{ "coreopt.N64.parallel-n64-screensize", "320x240" },
	{ "coreopt.N64.parallel-n64-pak1", "rumble" },
	/* The PlayStation's DualShock turns analog on L3+R3, the two sticks'
	 * clicks together, which a game's own buttons do not press as they
	 * can L1+R1+SELECT, the core's default */
	{ "coreopt.PS1.pcsx_rearmed_analog_combo", "l3+r3" },
	/* Opera, the 3DO's: its DSP on a thread of its own */
	{ "coreopt..opera_dsp_threaded", "enabled" },
	/* PPSSPP, the PSP's, as on the Pixel 2 */
	/* Vulkan, as on the Pixel 2 (the same RK3326 and Mali-G31) */
	{ "coreopt.PSP.ppsspp_backend",                       "vulkan" },
	{ "coreopt.PSP.ppsspp_cpu_core",                      "JIT" },
	{ "coreopt.PSP.ppsspp_fast_memory",                   "enabled" },
	{ "coreopt.PSP.ppsspp_internal_resolution",           "480x272" },
	{ "coreopt.PSP.ppsspp_auto_frameskip",                "disabled" },
	{ "coreopt.PSP.ppsspp_frameskip",                     "disabled" },
	{ "coreopt.PSP.ppsspp_frame_duplication",             "disabled" },
	{ "coreopt.PSP.ppsspp_gpu_hardware_transform",        "enabled" },
	{ "coreopt.PSP.ppsspp_software_skinning",             "enabled" },
	{ "coreopt.PSP.ppsspp_lazy_texture_caching",          "enabled" },
	{ "coreopt.PSP.ppsspp_spline_quality",                "Low" },
	{ "coreopt.PSP.ppsspp_skip_gpu_readbacks",            "enabled" },
	{ "coreopt.PSP.ppsspp_texture_anisotropic_filtering", "disabled" },
	{ "coreopt.PSP.ppsspp_texture_scaling_level",         "disabled" },
	/* God of War's fights at 30 pictures a second and the game's full speed,
	 * as on the R36S, the same chip */
	{ "coreopt.PSP.ppsspp_gow_half_rate",                 "enabled" },
	/* PrBoom's rumble: the G350 has a PWM0 rumble motor */
	{ "coreopt.DOOM.prboom-rumble",                       "enabled" },
	{ NULL, NULL },
};
