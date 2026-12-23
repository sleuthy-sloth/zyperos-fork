/* SPDX-License-Identifier: GPL-3.0-only */
/* libx264 as a recording takes it (h264.h) */
#include "h264.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include <x264.h>

/* What x264 may try for a smaller file: next to nothing. Beside a Super Nintendo
 * game on the Pixel 2 (its CPU at 1008 MHz, 2026-12-23) a frame of 256x224
 * takes 2.4 ms, 99 of 100 under 5.6; at `superfast` 3.6 and 14.8, for a picture
 * no better and a file a tenth smaller. */
#define PRESET "ultrafast"

struct h264 {
	x264_t  *x;
	uint8_t *head;
	int      head_n;
};

/* The stream's head: the picture's own (SPS) and the coding's (PPS), each
 * after its length, behind what they say of the profile */
static bool make_head(h264 *h)
{
	const uint8_t *sps = NULL, *pps = NULL;
	int sn = 0, pn = 0, count = 0;
	x264_nal_t *nal;
	uint8_t *d;

	if (x264_encoder_headers(h->x, &nal, &count) < 0) return false;
	for (int i = 0; i < count; i++) {
		/* Each has its length before it, 4 bytes (b_annexb 0) */
		if (nal[i].i_type == NAL_SPS) { sps = nal[i].p_payload + 4; sn = nal[i].i_payload - 4; }
		if (nal[i].i_type == NAL_PPS) { pps = nal[i].p_payload + 4; pn = nal[i].i_payload - 4; }
	}
	if (sn < 4 || pn < 1 || sn > 0xffff || pn > 0xffff) return false;
	h->head_n = 6 + 2 + sn + 1 + 2 + pn;
	if (!(d = h->head = malloc((size_t)h->head_n))) return false;
	*d++ = 1;
	*d++ = sps[1];                 /* the profile, what it keeps to, the level */
	*d++ = sps[2];
	*d++ = sps[3];
	*d++ = 0xfc | 3;               /* lengths of 4 bytes */
	*d++ = 0xe0 | 1;               /* one SPS */
	*d++ = (uint8_t)(sn >> 8);
	*d++ = (uint8_t)sn;
	memcpy(d, sps, (size_t)sn);
	d += sn;
	*d++ = 1;                      /* one PPS */
	*d++ = (uint8_t)(pn >> 8);
	*d++ = (uint8_t)pn;
	memcpy(d, pps, (size_t)pn);
	return true;
}

h264 *h264_open(const h264_ask *a, const char **err)
{
	h264 *h = calloc(1, sizeof *h);
	x264_param_t p;
	int mid;

	*err = "no memory";
	if (!h) return NULL;
	*err = "H.264 does not open";
	if (x264_param_default_preset(&p, PRESET, NULL) < 0) { h264_close(h); return NULL; }
	p.i_log_level = X264_LOG_ERROR;
	p.i_width = a->w;
	p.i_height = a->h;
	p.i_csp = X264_CSP_I420;
	p.vui.i_sar_width = a->sar_n;
	p.vui.i_sar_height = a->sar_d;
	p.vui.b_fullrange = 0;
	p.vui.i_colmatrix = 6;         /* BT.601, what picture.c makes */
	p.i_fps_num = (uint32_t)(a->fps * 1000 + 0.5);
	p.i_fps_den = 1000;
	/* A game's frame can come late, or not at all, and `pts` says when; but
	 * told that, x264 waits for the next frame to know how long this one stays,
	 * which only its own rate control asks */
	p.b_vfr_input = 0;
	p.i_keyint_max = (int)(a->fps * a->key_s + 0.5);
	/* A picture in is a packet out, in its order */
	p.i_threads = 1;
	p.i_bframe = 0;
	p.i_sync_lookahead = 0;
	p.rc.i_lookahead = 0;
	p.rc.b_mb_tree = 0;
	/* And nothing that measures the picture once more at half its size: a cut
	 * is blocks of their own in the frame it is in, at the same quantizer */
	p.i_scenecut_threshold = 0;
	p.analyse.i_weighted_pred = X264_WEIGHTP_NONE;
	/* Each picture's quantizer is the caller's (i_qpplus1). x264 keeps it
	 * between the ones it has for an I, a P and a B picture of its own, so the
	 * I is the fine end, the B (there is none) the coarse one, and the P is in
	 * the middle: it takes no more than 10 times, 20 steps, from one to the
	 * next. 6 steps are a doubling. */
	mid = (a->qp_min + a->qp_max) / 2;
	p.rc.i_rc_method = X264_RC_CQP;
	p.rc.i_qp_constant = mid;
	p.rc.f_ip_factor = (float)exp2((mid - a->qp_min) / 6.0);
	p.rc.f_pb_factor = (float)exp2((a->qp_max - mid) / 6.0);
	/* As an MP4 has it: the head once, at the file's, and lengths, not marks */
	p.b_repeat_headers = 0;
	p.b_annexb = 0;
	if (x264_param_apply_profile(&p, "main") < 0 || !(h->x = x264_encoder_open(&p)) || !make_head(h)) {
		h264_close(h);
		return NULL;
	}
	*err = NULL;
	return h;
}

const uint8_t *h264_head(const h264 *h, int *n)
{
	*n = h->head_n;
	return h->head;
}

bool h264_put(h264 *h, uint8_t *const plane[3], const int stride[3], int64_t pts, int qp,
              const uint8_t **out, int *n, bool *key)
{
	x264_picture_t in, got;
	x264_nal_t *nal = NULL;
	int count = 0, bytes;

	x264_picture_init(&in);
	in.img.i_csp = X264_CSP_I420;
	in.img.i_plane = 3;
	for (int i = 0; i < 3; i++) {
		in.img.plane[i] = plane[i];
		in.img.i_stride[i] = stride[i];
	}
	in.i_pts = pts;
	in.i_qpplus1 = qp + 1;
	bytes = x264_encoder_encode(h->x, &nal, &count, &in, &got);
	/* None is held back (h264_open), so no packet is a failure too */
	if (bytes <= 0 || !count || got.i_pts != pts) return false;
	*out = nal[0].p_payload;       /* the picture's parts are one after the other */
	*n = bytes;
	*key = got.b_keyframe;
	return true;
}

void h264_close(h264 *h)
{
	if (!h) return;
	if (h->x) x264_encoder_close(h->x);
	free(h->head);
	free(h);
}
