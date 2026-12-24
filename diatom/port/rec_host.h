/* A recording's pill (port/recpill.h, ZyperOS's src/recpill.h), the part the
 * ports share: what the host said (diatom_port_rec), and the pill painted
 * into pixels as its time, its dot or its words move, for the port to put on
 * the screen (gles_draw.h's draw_rec, or the Brick's CPU path). The clock is
 * the painting thread's own, so the dot blinks and the time goes on with no
 * word from the host. Included where g_mx is known; the including port says
 * THEME_FILE. */
#include "recpill.h"

static bool           g_rec_on;          /* read bare: the one cost of no recording */
static uint64_t       g_rec_t0;          /* the rest under g_mx */
static const uint8_t *g_rec_words;
static int            g_rec_ww, g_rec_wh;
static uint32_t       g_rec_again;       /* its second words, ms into it, 0 for none */
static bool           g_rec_beside;      /* on a layer of the display's, never in the frame */
static unsigned       g_rec_gen;         /* moves when the words or the colors do */
static ds_theme       g_rec_colors;
/* Where On-Screen Stats end while they are in the pill's corner, in pixels;
 * 0 when they are not. The painting thread's own */
static int            g_rec_under;

/* What a painting thread has of it: the Brick's two paths have one each */
#define REC_PX_W 832
#define REC_PX_H 64
typedef struct {
	uint32_t     px[REC_PX_W * REC_PX_H];
	uint8_t      words[RECPILL_WORDS_W * RECPILL_WORDS_H * 4];
	int          ww, wh, w, h;
	recpill_look look;
	ds_theme     colors;
	unsigned     gen;
	bool         any;
} rec_drawn;

void diatom_port_rec(bool on, const uint8_t *bgra, int w, int h)
{
	ds_theme colors;

	if (on) themefile_read_bar(THEME_FILE, &colors);
	pthread_mutex_lock(&g_mx);
	if (on && !g_rec_on) g_rec_t0 = diatom_port_now_us();
	if (!on) g_rec_again = 0;
	if (on) g_rec_colors = colors;
	if (w > RECPILL_WORDS_W || h > RECPILL_WORDS_H) bgra = NULL;
	g_rec_words = on ? bgra : NULL;
	g_rec_ww = g_rec_words ? w : 0;
	g_rec_wh = g_rec_words ? h : 0;
	if (!on) g_rec_beside = false;
	g_rec_gen++;
	__atomic_store_n(&g_rec_on, on, __ATOMIC_RELAXED);
	pthread_mutex_unlock(&g_mx);
}

void diatom_port_rec_again(void)
{
	pthread_mutex_lock(&g_mx);
	if (g_rec_on) {
		g_rec_again = (uint32_t)((diatom_port_now_us() - g_rec_t0) / 1000);
		if (!g_rec_again) g_rec_again = 1;
	}
	pthread_mutex_unlock(&g_mx);
}

void diatom_port_rec_beside(uint32_t ms)
{
	ds_theme colors;

	themefile_read_bar(THEME_FILE, &colors);
	pthread_mutex_lock(&g_mx);
	g_rec_t0 = diatom_port_now_us() - (uint64_t)ms * 1000;
	g_rec_colors = colors;
	g_rec_beside = true;
	g_rec_gen++;
	__atomic_store_n(&g_rec_on, true, __ATOMIC_RELAXED);
	pthread_mutex_unlock(&g_mx);
}

/* The pill now, in d->px at d->w x d->h, d->w a row: false for none, and
 * for one that goes the other way than `beside` the frame or in it. *moved
 * when it is painted again. */
static bool rec_paint(rec_drawn *d, bool beside, float scale, bool *moved)
{
	recpill_look l;
	bool on, words = false;

	*moved = false;
	if (!__atomic_load_n(&g_rec_on, __ATOMIC_RELAXED)) return false;
	memset(&l, 0, sizeof l);
	pthread_mutex_lock(&g_mx);
	on = g_rec_on && g_rec_beside == beside;
	if (on) {
		const uint32_t ms = (uint32_t)((diatom_port_now_us() - g_rec_t0) / 1000);

		recpill_at(ms, &l);
		recpill_again(ms, g_rec_again, &l);
	}
	if (on && (!d->any || d->gen != g_rec_gen)) {
		d->ww = g_rec_ww;
		d->wh = g_rec_wh;
		if (g_rec_words) memcpy(d->words, g_rec_words, (size_t)d->ww * (size_t)d->wh * 4);
		d->colors = g_rec_colors;
		d->gen = g_rec_gen;
		words = true;
	}
	pthread_mutex_unlock(&g_mx);
	if (!on) return false;
	if (d->any && !words && !memcmp(&l, &d->look, sizeof l)) return true;
	recpill_size(scale, &l, d->ww, &d->w, &d->h);
	if (d->w > REC_PX_W || d->h > REC_PX_H) return d->any = false;
	recpill_render(d->px, d->w, d->h, d->w, scale, &l, d->ww ? d->words : NULL, d->ww, d->wh, &d->colors);
	d->look = l;
	d->any = true;
	*moved = true;
	return true;
}
