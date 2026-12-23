/* SPDX-License-Identifier: GPL-3.0-only */
/* Each handheld's flat drawing (src/device/td_model.h) as JSON, for the
 * 1.1.2 Reddit video's pixel handhelds (video/src/r112/flats.ts): the body,
 * the glass and the picture, the keys as td_flat_parts places them, the
 * sticks, the words and the colours, in millimetres from the body's middle,
 * up positive. Built and run by video/scripts/flats.sh. No SDL. */
#include "device/td_model.h"

#include <stdio.h>

extern const td_model td_model_brick, td_model_brickpro, td_model_g350, td_model_pixel2, td_model_r36h,
	td_model_r36s, td_model_r36splus, td_model_r46h, td_model_rg35xxsp, td_model_rgb20s;

static void str(const char *s)
{
	putchar('"');
	for (; s && *s; s++) {
		if (*s == '"' || *s == '\\') putchar('\\');
		putchar(*s);
	}
	putchar('"');
}

static void rect(const char *k, td_rect r) { printf("\"%s\":[%.2f,%.2f,%.2f,%.2f],", k, r.x, r.y, r.w, r.h); }

static void dump(const char *id, const td_model *m)
{
	const td_flat *f = m->flat;
	td_flat_part p[TD_KEYS];
	int n = td_flat_parts(m, p, TD_KEYS), i;

	printf("  \"%s\": {\"w\":%.2f,\"h\":%.2f,\"corner\":%.2f,", id, m->body_w, m->body_h, f->corner);
	rect("glass", f->glass);
	printf("\"glass_r\":%.2f,", f->glass_r);
	rect("screen", f->screen);
	rect("recess", f->recess);
	printf("\"recess_r\":%.2f,\"dpad_arm\":%.2f,", f->recess_r, f->dpad_arm);
	printf("\"word\":"); str(f->word); printf(",\"word_y\":%.2f,", f->word_y);
	printf("\"colors\":[\"#%06X\",\"#%06X\",\"#%06X\",\"#%06X\",\"#%06X\",\"#%06X\",\"#%06X\",\"#%06X\"],",
	       f->body_hi, f->body, f->body_lo, f->recess_c, f->cap, f->cap_down, f->marking, f->glass_c);
	printf("\"keys\":[");
	for (i = 0; i < n; i++) {
		printf("%s{\"kind\":%d,\"x\":%.2f,\"y\":%.2f,\"w\":%.2f,\"h\":%.2f,\"label\":", i ? "," : "", (int)p[i].kind,
		       p[i].x, p[i].y, p[i].w, p[i].h);
		str(p[i].look ? p[i].look->label : NULL);
		printf(",\"thick\":%.2f}", p[i].look ? p[i].look->thick : 0.0f);
	}
	printf("],\"sticks\":[");
	for (i = 0; i < f->n_sticks; i++)
		printf("%s[%.2f,%.2f,%.2f,%.2f]", i ? "," : "", f->sticks[i].x, f->sticks[i].y, f->sticks[i].well, f->sticks[i].cap);
	printf("]}");
}

int main(void)
{
	printf("{\n");
	dump("pixel2", &td_model_pixel2); printf(",\n");
	dump("r36s", &td_model_r36s); printf(",\n");
	dump("rgb20s", &td_model_rgb20s); printf(",\n");
	dump("g350", &td_model_g350); printf(",\n");
	dump("brick", &td_model_brick); printf(",\n");
	dump("brickpro", &td_model_brickpro); printf(",\n");
	dump("rg35xxsp", &td_model_rg35xxsp); printf(",\n");
	dump("r36splus", &td_model_r36splus); printf(",\n");
	dump("r36h", &td_model_r36h); printf(",\n");
	dump("r46h", &td_model_r46h); printf("\n}\n");
	return 0;
}
