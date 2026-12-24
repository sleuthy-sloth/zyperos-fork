/* SPDX-License-Identifier: GPL-3.0-only */
/* make check-n64-joined-draws: Glitch64's geometry.c against a GL that only
 * keeps state (tools/n64-joined-draws-check.sh builds and runs it).
 *
 * Built twice, with the pinned core's own geometry.c (-DORIG) and with the
 * one mk/patches/parallel-n64-glide64-joined-draws.patch makes. Both run the
 * same random script of the calls Glide64 makes (state set again and again,
 * fans and strips, uploads, clears, reads, deletes, frame ends). The mock GL
 * writes one line for each triangle that reaches it: the triangle's bytes
 * and the whole GL state it is drawn with; and one line for each call made
 * at once (clear, upload, read, delete). The two logs must be the same, line
 * for line: joining draws may change how many draw calls there are, never
 * what a triangle is drawn with, nor its place among the other triangles
 * and calls. */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include "glide.h"
#include "glitchmain.h"
#include "../Glide64/rdp.h"
#ifndef ORIG
#define GL_BATCH_NO_NAMES
#include "gl_batch.h"
#endif

#define NPROG 16
#define NLOC  24
#define NTEX  4096
static struct {
   GLuint prog; unsigned char uni[NPROG][NLOC][20];
   int unit; GLuint tex[2]; int tp[NTEX][4]; unsigned char texlive[NTEX];
   int cap[32]; GLenum blend[4], depthf, cull; int depthm; float poff[2]; int scis[4], vp[4], cmask[4];
   const unsigned char *pos; int stride;
} G;
static FILE *out; static unsigned long ndraws, ntris, nprog = 1;

static uint64_t fnv(uint64_t h, const void *p, size_t n) { const unsigned char *b = p; while (n--) { h ^= *b++; h *= 1099511628211ull; } return h; }
/* the state a triangle is drawn with, as text: each part on its own, so a difference names its part */
static const char *state(void)
{
   static char b[256]; int u; uint64_t h; char *p = b;
#define PART(name, ptr, n) do { h = fnv(1469598103934665603ull, ptr, n); p += sprintf(p, " %s=%04x", name, (unsigned)(h & 0xffff)); } while (0)
   p += sprintf(p, "prog=%u", G.prog);
   if (G.prog < NPROG) PART("uni", G.uni[G.prog], sizeof G.uni[0]);
   for (u = 0; u < 2; u++) { p += sprintf(p, " tex%d=%u", u, G.tex[u]); if (G.tex[u] < NTEX) p += sprintf(p, ":%x.%x.%x.%x", G.tp[G.tex[u]][0], G.tp[G.tex[u]][1], G.tp[G.tex[u]][2], G.tp[G.tex[u]][3]); }
   p += sprintf(p, " cap="); for (u = 0; u < 12; u++) *p++ = '0' + G.cap[u];
   PART("blend", G.blend, sizeof G.blend); p += sprintf(p, " depth=%x/%d cull=%x", G.depthf, G.depthm, G.cull);
   PART("poff", G.poff, sizeof G.poff); PART("scis", G.scis, sizeof G.scis); PART("vp", G.vp, sizeof G.vp); PART("cmask", G.cmask, sizeof G.cmask);
   return b;
}
static void uni(GLint l, int type, const void *v, size_t n) { if (l < 0 || l >= NLOC || G.prog >= NPROG) return; memset(G.uni[G.prog][l], 0, 20); G.uni[G.prog][l][0] = type; memcpy(G.uni[G.prog][l] + 4, v, n); }
void rglUseProgram(GLuint p) { G.prog = p; }
void rglUniform1i(GLint l, GLint a) { uni(l, 1, &a, 4); }
void rglUniform1f(GLint l, GLfloat a) { uni(l, 2, &a, 4); }
void rglUniform3f(GLint l, GLfloat a, GLfloat b, GLfloat c) { GLfloat v[3] = { a, b, c }; uni(l, 3, v, 12); }
void rglUniform4f(GLint l, GLfloat a, GLfloat b, GLfloat c, GLfloat d) { GLfloat v[4] = { a, b, c, d }; uni(l, 4, v, 16); }
void rglActiveTexture(GLenum t) { G.unit = (int)(t - GL_TEXTURE0); }
void rglBindTexture(GLenum t, GLuint x) { if (G.unit >= 0 && G.unit < 2) G.tex[G.unit] = x; }
void glTexParameteri(GLenum t, GLenum p, GLint v)
{
   int k = p == GL_TEXTURE_MIN_FILTER ? 0 : p == GL_TEXTURE_MAG_FILTER ? 1 : p == GL_TEXTURE_WRAP_S ? 2 : 3;
   if (G.unit >= 0 && G.unit < 2 && G.tex[G.unit] < NTEX) G.tp[G.tex[G.unit]][k] = v;
}
void rglEnable(GLenum c) { if (c < 32) G.cap[c] = 1; }
void rglDisable(GLenum c) { if (c < 32) G.cap[c] = 0; }
void rglBlendFuncSeparate(GLenum a, GLenum b, GLenum c, GLenum d) { G.blend[0] = a; G.blend[1] = b; G.blend[2] = c; G.blend[3] = d; }
void rglDepthFunc(GLenum f) { G.depthf = f; }
void rglDepthMask(GLboolean m) { G.depthm = m; }
void rglCullFace(GLenum m) { G.cull = m; }
void rglPolygonOffset(GLfloat a, GLfloat b) { G.poff[0] = a; G.poff[1] = b; }
void rglScissor(GLint x, GLint y, GLsizei w, GLsizei h) { G.scis[0] = x; G.scis[1] = y; G.scis[2] = w; G.scis[3] = h; }
void rglViewport(GLint x, GLint y, GLsizei w, GLsizei h) { G.vp[0] = x; G.vp[1] = y; G.vp[2] = w; G.vp[3] = h; }
void rglColorMask(GLboolean r, GLboolean g, GLboolean b, GLboolean a) { G.cmask[0] = r; G.cmask[1] = g; G.cmask[2] = b; G.cmask[3] = a; }
void rglGenTextures(GLsizei n, GLuint *t) { GLsizei i; GLuint k; for (i = 0; i < n; i++) { for (k = 1; k < NTEX && G.texlive[k]; k++) ; G.texlive[k] = 1; memset(G.tp[k], 0, sizeof G.tp[k]); t[i] = k; } }
void rglDeleteTextures(GLsizei n, const GLuint *t)
{
   GLsizei i; int u;
   for (i = 0; i < n; i++) { fprintf(out, "D %u\n", t[i]); if (t[i] < NTEX) G.texlive[t[i]] = 0; for (u = 0; u < 2; u++) if (G.tex[u] == t[i]) G.tex[u] = 0; }
}
GLuint rglCreateProgram(void) { GLuint p = nprog++; if (p < NPROG) memset(G.uni[p], 0, sizeof G.uni[p]); return p; }
void rglDeleteProgram(GLuint p) { }
void rglVertexAttribPointer(GLuint i, GLint s, GLenum t, GLboolean n, GLsizei st, const GLvoid *p) { if (i == POSITION_ATTR) { G.pos = p; G.stride = st; } }
void rglEnableVertexAttribArray(GLuint i) { }
void rglDisableVertexAttribArray(GLuint i) { }
void rglBindBuffer(GLenum t, GLuint b) { }
void rglBufferData(GLenum t, GLsizeiptr s, const GLvoid *d, GLenum u) { }
void rglBufferSubData(GLenum t, GLintptr o, GLsizeiptr s, const GLvoid *d) { }
void rglGenBuffers(GLsizei n, GLuint *b) { *b = 0; }
void rglDeleteBuffers(GLsizei n, const GLuint *b) { }
void rglClear(GLbitfield m) { fprintf(out, "C %s\n", state()); }
void rglDrawArrays(GLenum mode, GLint first, GLsizei count)
{
   GLsizei i, n = mode == GL_TRIANGLES ? count / 3 : count - 2; const char *s = state();
   ndraws++;
   for (i = 0; i < n; i++)
   {
      int a, b, c; uint64_t h = 1469598103934665603ull;
      if (mode == GL_TRIANGLE_FAN) { a = 0; b = i + 1; c = i + 2; }
      else if (mode == GL_TRIANGLE_STRIP) { if (i & 1) { a = i + 1; b = i; c = i + 2; } else { a = i; b = i + 1; c = i + 2; } }
      else { a = i * 3; b = a + 1; c = a + 2; }
      h = fnv(h, G.pos + (first + a) * G.stride, G.stride); h = fnv(h, G.pos + (first + b) * G.stride, G.stride); h = fnv(h, G.pos + (first + c) * G.stride, G.stride);
      fprintf(out, "T %016llx %s\n", (unsigned long long)h, s); ntris++;
   }
}

/* what geometry.c takes from the rest of the plugin */
retro_environment_t environ_cb; retro_log_printf_t log_cb; int need_to_compile; float polygonOffsetFactor = 3.0f, polygonOffsetUnits = 3.0f;
SETTINGS settings;
static bool no_env(unsigned cmd, void *data) { return false; }
void compile_shader(void) { }

/* the plugin's own names for the calls, as each build has them */
#ifdef ORIG
#define P(name) rgl##name
#define CAP(c, on) do { if (on) rglEnable(c); else rglDisable(c); } while (0)
#define TEXPAR(p, v) glTexParameteri(GL_TEXTURE_2D, p, v)
#define SYNC() do { } while (0)
#define GENTEX rglGenTextures
#define DELTEX rglDeleteTextures
#define NEWPROG rglCreateProgram
#else
#define P(name) bgl_##name
#define CAP(c, on) bgl_Cap(c, on)
#define TEXPAR(p, v) bgl_TexParameteri(GL_TEXTURE_2D, p, v)
#define SYNC() bgl_sync()
#define GENTEX bgl_GenTextures
#define DELTEX bgl_DeleteTextures
#define NEWPROG bgl_CreateProgram
#endif

static uint32_t rs = 1;
static uint32_t rnd(void) { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static unsigned pick(unsigned n) { return rnd() % n; }

int main(int argc, char **argv)
{
   static VERTEX v[8]; GLuint progs[6], tex[24]; long step, steps = argc > 3 ? atol(argv[3]) : 300000; int i, late_open = argc > 4;
   static const GLenum pn[4] = { GL_TEXTURE_MIN_FILTER, GL_TEXTURE_MAG_FILTER, GL_TEXTURE_WRAP_S, GL_TEXTURE_WRAP_T };
   static const GLint pv[4] = { GL_NEAREST, GL_LINEAR, GL_REPEAT, GL_CLAMP_TO_EDGE };
   static const GLenum bf[4] = { GL_ONE, GL_ZERO, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA };
   static const unsigned caps[5] = { SGL_DEPTH_TEST, SGL_BLEND, SGL_SCISSOR_TEST, SGL_CULL_FACE, SGL_DITHER };

   if (argc < 3) return 2;
   out = fopen(argv[1], "w"); rs = (uint32_t)atol(argv[2]) | 1; environ_cb = no_env; settings.depth_bias = 20;
   /* as grSstWinOpen: the viewport once, then the geometry's start */
   (void)late_open;
   P(Viewport)(0, 0, 320, 240);
   init_geometry();
   /* The original joins its very first 3-vertex polygons to the fan that
    * follows them (its buffer starts as a triangle list and draws all of it
    * as that fan). One fan first puts it past that, in both builds. */
   memset(v, 0, sizeof(v));
   grDrawVertexArrayContiguous(GR_TRIANGLE_FAN, 5, v);
   for (i = 0; i < 6; i++) progs[i] = NEWPROG();
   GENTEX(24, tex);
   for (step = 0; step < steps; step++)
   {
      unsigned r = pick(1000);
      if (r < 350)
      {
         int n = 3 + pick(4), strip = pick(5) == 0, k;
         if (strip) n = 4;
         for (k = 0; k < n; k++) { uint32_t *w = (uint32_t*)&v[k]; size_t z; for (z = 0; z < sizeof(VERTEX) / 4; z++) w[z] = rnd(); }
         grDrawVertexArrayContiguous(strip ? GR_TRIANGLE_STRIP : GR_TRIANGLE_FAN, n, v);
      }
      else if (r < 560) { GLint l = pick(10); float a = pick(3) * 0.5f; unsigned w = pick(4), b = pick(2); switch (w) { case 0: P(Uniform1i)(l, b); break; case 1: P(Uniform1f)(l, a); break; case 2: P(Uniform3f)(l, a, 1, 2); break; default: P(Uniform4f)(l, a, a, 0, 1); } }
      else if (r < 640) { unsigned few = pick(4), k = pick(few ? 3 : 24); P(BindTexture)(GL_TEXTURE_2D, tex[k]); }
      else if (r < 720) { int k = pick(4), w = pick(2); TEXPAR(pn[k], pv[(k < 2 ? 0 : 2) + w]); }
      else if (r < 750) { unsigned u = pick(2); P(ActiveTexture)(GL_TEXTURE0 + u); }
      else if (r < 810) { unsigned c = pick(5), on = pick(2); CAP(caps[c], on); }
      else if (r < 860) { unsigned few = pick(3), k = pick(few ? 2 : 6); P(UseProgram)(progs[k]); }
      else if (r < 890) { unsigned a = pick(4), b = pick(4); P(BlendFuncSeparate)(bf[a], bf[b], GL_ONE, GL_ZERO); }
      else if (r < 910) { unsigned a = pick(2); grDepthBufferFunction(a ? GL_LEQUAL : GL_ALWAYS); }
      else if (r < 930) { unsigned a = pick(2); grDepthMask(a); }
      else if (r < 950) { unsigned a = pick(3), b = pick(2); grCullMode(a == 0 ? GR_CULL_DISABLE : b ? GR_CULL_NEGATIVE : GR_CULL_POSITIVE); }
      else if (r < 960) { unsigned a = pick(3); grDepthBiasLevel(a); }
      else if (r < 968) { unsigned a = pick(2); P(Scissor)(a * 8, 0, 320, 240); }
      else if (r < 974) { unsigned a = pick(2), b = pick(2); P(ColorMask)(a, b, 1, 1); }
      else if (r < 976) { unsigned a = pick(2); P(Viewport)(0, 0, 320, 240 - a * 8); }
      else if (r < 981) { SYNC(); rglClear(0); }
      else if (r < 989) { SYNC(); fprintf(out, "U %u\n", G.unit >= 0 && G.unit < 2 ? G.tex[G.unit] : 0); }   /* glTexImage2D */
      else if (r < 991) { SYNC(); fprintf(out, "R %s\n", state()); }                /* glReadPixels */
      else if (r < 994) { int k = pick(24); DELTEX(1, &tex[k]); GENTEX(1, &tex[k]); }
      else vbo_disable();   /* the frame's end */
   }
   vbo_disable();
   fclose(out);
   printf("%s: %lu triangles in %lu draw calls\n", argv[1], ntris, ndraws);
   return 0;
}
