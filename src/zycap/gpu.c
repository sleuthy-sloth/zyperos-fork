/* SPDX-License-Identifier: GPL-3.0-only */
/* See gpu.h. */
#include "gpu.h"

#define EGL_EGLEXT_PROTOTYPES
#define GL_GLEXT_PROTOTYPES
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>
#include <errno.h>
#include <fcntl.h>
#include <gbm.h>
#include <linux/dma-buf.h>
#include <linux/udmabuf.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

#define FMT_R8   0x20203852u          /* 'R8  ' */
#define FMT_GR88 0x38385247u

static struct {
	int                node;
	struct gbm_device *gbm;
	EGLDisplay         d;
	EGLContext         c;
	PFNEGLCREATEIMAGEKHRPROC            image;
	PFNEGLDESTROYIMAGEKHRPROC           gone;
	PFNGLEGLIMAGETARGETTEXTURE2DOESPROC target;

	/* The panel's buffers as textures, beside panel.c's */
	struct { unsigned made; EGLImageKHR im; GLuint tex; } from[PANEL_KEEP];

	/* The picture: pages of this program's, which the GPU draws into */
	uint32_t       w, h, pitch;
	bool           turn;
	size_t         len;
	int            mem, buf;
	const uint8_t *map;
	uint8_t       *tight;         /* the rows with nothing between them, where there is */
	EGLImageKHR    im[2];
	GLuint         tex[2], fbo[2], prog[2];
} G = { .node = -1, .mem = -1, .buf = -1, .d = EGL_NO_DISPLAY, .c = EGL_NO_CONTEXT };

static double now_ms(void)
{
	struct timespec t;

	clock_gettime(CLOCK_MONOTONIC, &t);
	return (double)t.tv_sec * 1e3 + (double)t.tv_nsec / 1e6;
}

static bool no(const char *what)
{
	fprintf(stderr, "zycap: the GPU: %s (%s, egl %x, gl %x)\n", what, strerror(errno), eglGetError(),
	        G.c != EGL_NO_CONTEXT ? glGetError() : 0);
	return false;
}

bool gpu_open(void)
{
	const EGLint low[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_CONTEXT_PRIORITY_LEVEL_IMG, EGL_CONTEXT_PRIORITY_LOW_IMG, EGL_NONE };
	static const float corners[] = { 0, 0, 1, 0, 0, 1, 1, 1 };

	if (G.c != EGL_NO_CONTEXT) return true;
	for (int i = 128; i < 132 && G.node < 0; i++) {
		char name[32];

		snprintf(name, sizeof name, "/dev/dri/renderD%d", i);
		G.node = open(name, O_RDWR | O_CLOEXEC);
	}
	if (G.node < 0) return no("no render node");
	if (!(G.gbm = gbm_create_device(G.node))) return no("no GBM device");
	if ((G.d = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, G.gbm, NULL)) == EGL_NO_DISPLAY ||
	    !eglInitialize(G.d, NULL, NULL) || !eglBindAPI(EGL_OPENGL_ES_API))
		return no("no display");
	if ((G.c = eglCreateContext(G.d, EGL_NO_CONFIG_KHR, EGL_NO_CONTEXT, low)) == EGL_NO_CONTEXT ||
	    !eglMakeCurrent(G.d, EGL_NO_SURFACE, EGL_NO_SURFACE, G.c))
		return no("no context");
	G.image = (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
	G.gone = (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
	G.target = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)eglGetProcAddress("glEGLImageTargetTexture2DOES");
	if (!G.image || !G.gone || !G.target) return no("no EGL images");
	glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, corners);
	glEnableVertexAttribArray(0);
	return true;
}

static EGLImageKHR image(int buf, uint32_t w, uint32_t h, uint32_t fmt, uint32_t off, uint32_t pitch, uint64_t mod)
{
	const EGLint a[] = { EGL_WIDTH, (EGLint)w, EGL_HEIGHT, (EGLint)h, EGL_LINUX_DRM_FOURCC_EXT, (EGLint)fmt,
	                     EGL_DMA_BUF_PLANE0_FD_EXT, buf, EGL_DMA_BUF_PLANE0_OFFSET_EXT, (EGLint)off,
	                     EGL_DMA_BUF_PLANE0_PITCH_EXT, (EGLint)pitch,
	                     mod ? EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT : EGL_NONE, (EGLint)(mod & 0xffffffff),
	                     EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, (EGLint)(mod >> 32), EGL_NONE };

	return G.image(G.d, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, a);
}

static GLuint program(const char *vs, const char *fs)
{
	const char *src[2] = { vs, fs };
	const GLuint p = glCreateProgram();
	GLint ok = 0;

	for (int i = 0; i < 2; i++) {
		const GLuint s = glCreateShader(i ? GL_FRAGMENT_SHADER : GL_VERTEX_SHADER);

		glShaderSource(s, 1, &src[i], NULL);
		glCompileShader(s);
		glAttachShader(p, s);
		glDeleteShader(s);
	}
	glBindAttribLocation(p, 0, "p");
	glLinkProgram(p);
	glGetProgramiv(p, GL_LINK_STATUS, &ok);
	if (ok) return p;
	glDeleteProgram(p);
	return 0;
}

static void size_gone(void)
{
	for (int i = 0; i < 2; i++) {
		if (G.fbo[i]) glDeleteFramebuffers(1, &G.fbo[i]);
		if (G.tex[i]) glDeleteTextures(1, &G.tex[i]);
		if (G.prog[i]) glDeleteProgram(G.prog[i]);
		if (G.im[i]) G.gone(G.d, G.im[i]);
		G.fbo[i] = G.tex[i] = G.prog[i] = 0;
		G.im[i] = EGL_NO_IMAGE_KHR;
	}
	if (G.map) munmap((void *)(uintptr_t)G.map, G.len);
	if (G.buf >= 0) close(G.buf);
	if (G.mem >= 0) close(G.mem);
	free(G.tight);
	G.map = NULL;
	G.tight = NULL;
	G.buf = G.mem = -1;
	G.w = G.h = 0;
}

/* Memory of w by h NV12 that both the GPU and this program have */
static bool pages(void)
{
	struct udmabuf_create u = { .flags = UDMABUF_FLAGS_CLOEXEC };
	void *m;
	int dev;

	G.pitch = (G.w + 63) & ~63u;          /* a row the GPU can draw */
	G.len = ((size_t)G.pitch * G.h * 3 / 2 + 4095) & ~(size_t)4095;
	if ((G.mem = memfd_create("zycap-gpu", MFD_ALLOW_SEALING | MFD_CLOEXEC)) < 0 || ftruncate(G.mem, (off_t)G.len) != 0 ||
	    fcntl(G.mem, F_ADD_SEALS, F_SEAL_SHRINK) != 0)
		return no("no memory of its own");
	if ((dev = open("/dev/udmabuf", O_RDWR | O_CLOEXEC)) < 0) return no("no udmabuf");
	u.memfd = (uint32_t)G.mem;
	u.size = G.len;
	G.buf = ioctl(dev, UDMABUF_CREATE, &u);
	close(dev);
	if (G.buf < 0) return no("no udmabuf");
	m = mmap(NULL, G.len, PROT_READ, MAP_SHARED, G.mem, 0);
	if (m == MAP_FAILED) return no("no map");
	G.map = m;
	return G.pitch == G.w || (G.tight = malloc((size_t)G.w * G.h * 3 / 2)) || no("no memory");
}

static bool size(uint32_t w, uint32_t h, bool turn)
{
	/* BT.601 at studio range, as src/zyrec/picture.c makes it */
	static const char *const px[2] = {
		"gl_FragColor = vec4(dot(c, vec3(0.2568, 0.5041, 0.0979)) + 0.0627, 0.0, 0.0, 1.0);",
		"gl_FragColor = vec4(dot(c, vec3(-0.1482, -0.2910, 0.4392)) + 0.502, dot(c, vec3(0.4392, -0.3678, -0.0714)) + 0.502, 0.0, 1.0);" };

	if (G.map && G.w == w && G.h == h && G.turn == turn) return true;
	size_gone();
	G.w = w;
	G.h = h;
	G.turn = turn;
	if (!pages()) return false;
	glGenTextures(2, G.tex);
	glGenFramebuffers(2, G.fbo);
	for (int i = 0; i < 2; i++) {
		char f[640];

		G.im[i] = image(G.buf, i ? w / 2 : w, i ? h / 2 : h, i ? FMT_GR88 : FMT_R8, i ? G.pitch * h : 0, G.pitch, 0);
		if (G.im[i] == EGL_NO_IMAGE_KHR) return no("cannot draw into it");
		glBindTexture(GL_TEXTURE_2D, G.tex[i]);
		G.target(GL_TEXTURE_2D, G.im[i]);
		glBindFramebuffer(GL_FRAMEBUFFER, G.fbo[i]);
		glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, G.tex[i], 0);
		if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return no("cannot draw into it");
		snprintf(f, sizeof f, "#extension GL_OES_EGL_image_external : require\n"
		         "precision mediump float; varying highp vec2 t; uniform samplerExternalOES s;"
		         "void main() { vec3 c = texture2D(s, t).rgb; %s }", px[i]);
		G.prog[i] = program(turn
			? "attribute vec2 p; varying highp vec2 t; void main() { gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); t = vec2(p.y, 1.0 - p.x); }"
			: "attribute vec2 p; varying highp vec2 t; void main() { gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0); t = p; }", f);
		if (!G.prog[i]) return no("no shader");
	}
	return true;
}

static void from_gone(int i)
{
	if (!G.from[i].made) return;
	glDeleteTextures(1, &G.from[i].tex);
	G.gone(G.d, G.from[i].im);
	memset(&G.from[i], 0, sizeof G.from[i]);
}

/* `f`'s texture, made as it is first seen; those panel.c let go of are gone too */
static GLuint texture(const panel_fb *f)
{
	int at = -1;

	for (int i = 0; i < PANEL_KEEP; i++) {
		if (G.from[i].made && G.from[i].made != panel_kept(i)->made) from_gone(i);
		if (panel_kept(i) == f) at = i;
	}
	if (at < 0) return 0;
	if (G.from[at].made) return G.from[at].tex;
	G.from[at].im = image(f->buf, f->w, f->h, f->fmt, f->off, f->pitch, f->mod);
	if (G.from[at].im == EGL_NO_IMAGE_KHR) {
		no("the panel's buffer is not for it");
		return 0;
	}
	G.from[at].made = f->made;
	glGenTextures(1, &G.from[at].tex);
	glBindTexture(GL_TEXTURE_EXTERNAL_OES, G.from[at].tex);
	G.target(GL_TEXTURE_EXTERNAL_OES, G.from[at].im);
	glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	return G.from[at].tex;
}

static void sync_read(bool end)
{
	struct dma_buf_sync s = { DMA_BUF_SYNC_READ | (end ? DMA_BUF_SYNC_END : DMA_BUF_SYNC_START) };

	ioctl(G.buf, DMA_BUF_IOCTL_SYNC, &s);
}

const uint8_t *gpu_make(const panel_fb *f, uint32_t w, uint32_t h, bool turn, double *ms)
{
	double t;
	GLuint tex;

	if (!size(w, h, turn) || !(tex = texture(f))) return NULL;
	t = now_ms();
	glBindTexture(GL_TEXTURE_EXTERNAL_OES, tex);
	for (int i = 0; i < 2; i++) {
		glBindFramebuffer(GL_FRAMEBUFFER, G.fbo[i]);
		glViewport(0, 0, (GLsizei)(i ? w / 2 : w), (GLsizei)(i ? h / 2 : h));
		glUseProgram(G.prog[i]);
		/* Nothing of the last one is wanted: a tiled GPU need not load it */
		glClear(GL_COLOR_BUFFER_BIT);
		glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
	}
	glFinish();
	*ms = now_ms() - t;
	if (glGetError() != GL_NO_ERROR) return NULL;
	sync_read(false);
	if (!G.tight) return G.map;
	for (uint32_t y = 0; y < h * 3 / 2; y++) memcpy(G.tight + (size_t)y * w, G.map + (size_t)y * G.pitch, w);
	return G.tight;
}

void gpu_done(void) { sync_read(true); }

void gpu_close(void)
{
	if (G.c != EGL_NO_CONTEXT) {
		for (int i = 0; i < PANEL_KEEP; i++) from_gone(i);
		size_gone();
		eglMakeCurrent(G.d, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
		eglDestroyContext(G.d, G.c);
	}
	if (G.d != EGL_NO_DISPLAY) eglTerminate(G.d);
	if (G.gbm) gbm_device_destroy(G.gbm);
	if (G.node >= 0) close(G.node);
	G.c = EGL_NO_CONTEXT;
	G.d = EGL_NO_DISPLAY;
	G.gbm = NULL;
	G.node = -1;
}
