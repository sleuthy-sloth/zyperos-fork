/* SPDX-License-Identifier: GPL-3.0-only */
/* See jumppop.h. The slab and its words are drawn once a text into a
 * texture (ui_panel's frame and ground, the title face in **text**), and
 * copied each frame at the alpha its time gives, its panel's lift under it
 * at the same strength: in over quick as a panel opens (from 96% of its
 * size), held for letter-hold, out in fade-out. A letter that comes while
 * one is up takes its place where it stands, as strong as it is: a held
 * jump is one slab whose letter changes, never a slab coming in again. */
#include "jumppop.h"

#include "design.h"
#include "platform.h"
#include "theme.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static struct {
	char text[32];
	bool name, on;
	uint32_t t0;
	float k0;            /* how strong it was as this text came: 0 from nothing */
	SDL_Texture *tex;
	SDL_Renderer *r;
	char made[32];
	bool made_name;
	int theme, w, h;
} g;

/* How strong it is at `now`, 0 to 1 */
static float strength(uint32_t now)
{
	uint32_t t = now - g.t0;

	if (!g.on || t >= DS_MS_LETTER_HOLD + DS_MS_FADE_OUT) return 0;
	if (t >= DS_MS_LETTER_HOLD) return 1.0f - (float)(t - DS_MS_LETTER_HOLD) / DS_MS_FADE_OUT;
	if (t >= DS_MS_QUICK) return 1.0f;
	return g.k0 + (1.0f - g.k0) * ds_out((float)t / DS_MS_QUICK);
}

void jumppop_show(const char *text, bool name, uint32_t now)
{
	g.k0 = strength(now);
	snprintf(g.text, sizeof g.text, "%s", text ? text : "");
	g.name = name;
	g.on = g.text[0] != '\0';
	g.t0 = now;
}

void jumppop_again(uint32_t now)
{
	if (g.on) { g.t0 = now; g.k0 = 0; }
}

void jumppop_hide(void)
{
	g.on = false;
}

bool jumppop_on(uint32_t now)
{
	return g.on && now - g.t0 < DS_MS_LETTER_HOLD + DS_MS_FADE_OUT;
}

/* The slab with its words, `w` x `h`, into a texture of its own */
static SDL_Texture *made(SDL_Renderer *r)
{
	TTF_Font *f = ui_face_at(g.name ? JP_NAME_PT : JP_LETTER_PT, true);
	SDL_Texture *t, *was;
	SDL_Rect view, clip, q;
	SDL_bool clipped;
	SDL_BlendMode mode;
	Uint8 cr, cg, cb, ca;
	float sx, sy;
	int w, h;

	if (g.tex && g.r == r && g.theme == theme_index() && g.made_name == g.name && !strcmp(g.made, g.text))
		return g.tex;
	if (g.tex) SDL_DestroyTexture(g.tex);
	g.tex = NULL;
	if (!f) return NULL;
	h = g.name ? JP_NAME_H : JP_SIDE;
	if (TTF_SizeUTF8(f, g.text, &w, NULL) != 0) return NULL;
	w = g.name ? w + JP_NAME_PAD * 2 : JP_SIDE;
	if (w < h) w = h;
	if (!(t = SDL_CreateTexture(r, PLAT_TARGET_FORMAT, SDL_TEXTUREACCESS_TARGET, w, h))) return NULL;
	was = SDL_GetRenderTarget(r);
	SDL_RenderGetViewport(r, &view);
	clipped = SDL_RenderIsClipEnabled(r);
	SDL_RenderGetClipRect(r, &clip);
	SDL_RenderGetScale(r, &sx, &sy);
	SDL_GetRenderDrawBlendMode(r, &mode);
	SDL_GetRenderDrawColor(r, &cr, &cg, &cb, &ca);
	if (SDL_SetRenderTarget(r, t) != 0) {
		SDL_DestroyTexture(t);
		return NULL;
	}
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_NONE);
	SDL_SetRenderDrawColor(r, 0, 0, 0, 0);
	SDL_RenderClear(r);
	SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
	q = (SDL_Rect){ 0, 0, w, h };
	ui_panel(r, &q, g.name ? DS_RADIUS_CARD : DS_RADIUS_PANEL);
	/* The words straight from the face, not through ui_text: this is a
	 * texture of its own, and the host's fit checks keep the screen's
	 * places (a letter or a system's name is no string to translate) */
	{
		ds_rgb tc = theme()->text;
		SDL_Surface *words = TTF_RenderUTF8_Blended(f, g.text, (SDL_Color){ tc.r, tc.g, tc.b, 255 });
		SDL_Texture *wt = words ? SDL_CreateTextureFromSurface(r, words) : NULL;

		if (wt) {
			SDL_SetTextureBlendMode(wt, SDL_BLENDMODE_BLEND);
			SDL_RenderCopy(r, wt, NULL, &(SDL_Rect){ (w - words->w) / 2, ui_cap_y(f, h / 2), words->w, words->h });
			SDL_DestroyTexture(wt);
		}
		if (words) SDL_FreeSurface(words);
	}
	SDL_SetRenderTarget(r, was);
	SDL_RenderSetScale(r, sx, sy);
	SDL_RenderSetViewport(r, &view);
	SDL_RenderSetClipRect(r, clipped ? &clip : NULL);
	SDL_SetRenderDrawBlendMode(r, mode);
	SDL_SetRenderDrawColor(r, cr, cg, cb, ca);
	SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
	g.tex = t;
	g.r = r;
	g.theme = theme_index();
	g.made_name = g.name;
	g.w = w;
	g.h = h;
	snprintf(g.made, sizeof g.made, "%s", g.text);
	return t;
}

uint32_t jumppop_draw(SDL_Renderer *r, int cx, int cy, uint32_t now)
{
	uint32_t t = now - g.t0;
	float k, size;
	SDL_Texture *tex;
	SDL_Rect q;
	int w, h;

	if (!jumppop_on(now)) { g.on = false; return UINT32_MAX; }
	if (!(tex = made(r))) return UINT32_MAX;
	k = strength(now);
	/* A panel's opening (DESIGN.md 8.2): from JP_FROM of its size as it
	 * comes; its full size once it is in, and as it goes */
	size = t < DS_MS_LETTER_HOLD ? JP_FROM + (1.0f - JP_FROM) * k : 1.0f;
	w = (int)(g.w * size + 0.5f);
	h = (int)(g.h * size + 0.5f);
	q = (SDL_Rect){ cx - w / 2, cy - h / 2, w, h };
	ui_lift_k(r, &q, 0, UI_LIFT_PANEL, k);
	SDL_SetTextureAlphaMod(tex, (Uint8)(k * 255 + 0.5f));
	SDL_RenderCopy(r, tex, NULL, &q);
	SDL_SetTextureAlphaMod(tex, 255);
	/* In motion every frame while it comes and goes; still between */
	if (t < DS_MS_QUICK || t >= DS_MS_LETTER_HOLD) return 16;
	return DS_MS_LETTER_HOLD - t;
}
