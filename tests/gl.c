/* An ordinary Mesa client: GBM surface on /dev/dri/card0, EGL, OpenGL ES 2 with shaders and a depth buffer, page
 * flips through libdrm. Checks pixels with glReadPixels and leaves a known picture on the screen.
 * Usage: gl [frames [seconds to hold the last one]] */
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <errno.h>
#include <fcntl.h>
#include <gbm.h>
#include <math.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <drm_fourcc.h>
#include <xf86drm.h>
#include <xf86drmMode.h>

static int fd, W, H, flips;
static uint32_t crtc, conn;
static struct gbm_surface *gs;
static struct gbm_bo *shown;

static void die(const char *s) { printf("gl: %s failed: errno %d, EGL %x\n", s, errno, eglGetError()); exit(1); }
#define CK(c) do { if (!(c)) die(#c); } while (0)

static void drop(struct gbm_bo *bo, void *id) { drmModeRmFB(fd, (uint32_t)(uintptr_t)id); }
static uint32_t fb_of(struct gbm_bo *bo) {
	uint32_t id = (uint32_t)(uintptr_t)gbm_bo_get_user_data(bo), h[4] = {gbm_bo_get_handle(bo).u32}, p[4] = {gbm_bo_get_stride(bo)}, o[4] = {0};
	if (!id) { CK(!drmModeAddFB2(fd, W, H, DRM_FORMAT_XRGB8888, h, p, o, &id, 0)); gbm_bo_set_user_data(bo, (void *)(uintptr_t)id, drop); }
	return id;
}
static void flipped(int f, unsigned seq, unsigned s, unsigned us, void *data) { *(int *)data = 0; flips++; }

static GLuint shader(GLenum t, const char *s) {
	GLint ok; char log[512] = "";
	GLuint h = glCreateShader(t); glShaderSource(h, 1, &s, 0); glCompileShader(h); glGetShaderiv(h, GL_COMPILE_STATUS, &ok);
	if (!ok) { glGetShaderInfoLog(h, sizeof log, 0, log); printf("gl: shader: %s\n", log); exit(1); }
	return h;
}

int main(int argc, char **argv) {
	int frames = argc > 1 ? atoi(argv[1]) : 3, hold = argc > 2 ? atoi(argv[2]) : 0, bad = 0;
	CK((fd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC)) >= 0);
	drmModeRes *res = drmModeGetResources(fd); CK(res && res->count_connectors && res->count_crtcs);
	conn = res->connectors[0]; crtc = res->crtcs[0];
	drmModeConnector *c = drmModeGetConnector(fd, conn); CK(c && c->connection == DRM_MODE_CONNECTED && c->count_modes);
	drmModeModeInfo mode = c->modes[0]; W = mode.hdisplay; H = mode.vdisplay;
	printf("gl: mode %s, %d modes\n", mode.name, c->count_modes);

	struct gbm_device *gbm = gbm_create_device(fd); CK(gbm);
	CK(gs = gbm_surface_create(gbm, W, H, GBM_FORMAT_XRGB8888, GBM_BO_USE_SCANOUT | GBM_BO_USE_RENDERING));
	EGLDisplay d = eglGetPlatformDisplay(EGL_PLATFORM_GBM_KHR, gbm, 0); CK(d);
	EGLint maj, min, cnt; CK(eglInitialize(d, &maj, &min)); CK(eglBindAPI(EGL_OPENGL_ES_API));
	EGLint ca[] = {EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_RED_SIZE, 8, EGL_DEPTH_SIZE, 16, EGL_NONE};
	EGLConfig cfg[64], use = 0; CK(eglChooseConfig(d, ca, cfg, 64, &cnt));
	for (int i = 0; i < cnt; i++) { EGLint v; eglGetConfigAttrib(d, cfg[i], EGL_NATIVE_VISUAL_ID, &v); if (v == GBM_FORMAT_XRGB8888) { use = cfg[i]; break; } }
	CK(use);
	EGLContext cx = eglCreateContext(d, use, EGL_NO_CONTEXT, (EGLint[]){EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE}); CK(cx);
	EGLSurface s = eglCreatePlatformWindowSurface(d, use, gs, 0); CK(s); CK(eglMakeCurrent(d, s, s, cx));
	printf("gl: EGL %d.%d %s\ngl: renderer %s\ngl: version %s\n", maj, min, eglQueryString(d, EGL_VENDOR), glGetString(GL_RENDERER), glGetString(GL_VERSION));

	GLuint p = glCreateProgram();
	glAttachShader(p, shader(GL_VERTEX_SHADER, "attribute vec3 a; attribute vec3 c; uniform float t; varying vec3 v;"
		"void main() { float s = sin(t), k = cos(t); v = c; gl_Position = vec4(a.x * k - a.y * s, a.x * s + a.y * k, a.z, 1.0); }"));
	glAttachShader(p, shader(GL_FRAGMENT_SHADER, "precision mediump float; varying vec3 v; void main() { gl_FragColor = vec4(v, 1.0); }"));
	glBindAttribLocation(p, 0, "a"); glBindAttribLocation(p, 1, "c"); glLinkProgram(p);
	GLint ok; glGetProgramiv(p, GL_LINK_STATUS, &ok); CK(ok); glUseProgram(p);
	/* a triangle with a colour in each corner, and behind it a larger grey one */
	static const float v[] = {0, .8, 0, 1, 0, 0, -.8, -.8, 0, 0, 1, 0, .8, -.8, 0, 0, 0, 1,
		-.95, .95, .5, .3, .3, .3, -.95, -.95, .5, .3, .3, .3, .95, .95, .5, .3, .3, .3};
	GLuint vb; glGenBuffers(1, &vb); glBindBuffer(GL_ARRAY_BUFFER, vb); glBufferData(GL_ARRAY_BUFFER, sizeof v, v, GL_STATIC_DRAW);
	glVertexAttribPointer(0, 3, GL_FLOAT, 0, 24, 0); glVertexAttribPointer(1, 3, GL_FLOAT, 0, 24, (void *)12);
	glEnableVertexAttribArray(0); glEnableVertexAttribArray(1); glEnable(GL_DEPTH_TEST); glViewport(0, 0, W, H);

	struct timespec t0, t1; clock_gettime(CLOCK_MONOTONIC, &t0);
	for (int f = 0; f < frames; f++) {
		glClearColor(.1, .1, .2, 1); glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glUniform1f(glGetUniformLocation(p, "t"), (frames - 1 - f) * .2f); /* ends upright */
		glDrawArrays(GL_TRIANGLES, 0, 6);
		if (f == frames - 1) { /* background, grey, and the middle of the coloured one */
			static const struct { float x, y; int c[3]; } want[] = {{.98, .02, {25, 25, 51}}, {.08, .85, {76, 76, 76}}, {.5, .5, {-1, -1, -1}}};
			for (int i = 0; i < 3; i++) {
				unsigned char px[4]; glReadPixels(W * want[i].x, H * want[i].y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
				int good = 1, sum = px[0] + px[1] + px[2];
				for (int j = 0; j < 3; j++) good &= want[i].c[j] < 0 ? px[j] > 40 && sum > 245 && sum < 265 : abs(px[j] - want[i].c[j]) < 3;
				printf("gl: pixel %d: %d %d %d %s\n", i, px[0], px[1], px[2], good ? "good" : "WRONG"); bad += !good;
			}
		}
		CK(glGetError() == 0); CK(eglSwapBuffers(d, s));
		struct gbm_bo *bo = gbm_surface_lock_front_buffer(gs); CK(bo);
		uint32_t id = fb_of(bo);
		if (!shown) CK(!drmModeSetCrtc(fd, crtc, id, 0, 0, &conn, 1, &mode));
		else {
			int wait = 1; CK(!drmModePageFlip(fd, crtc, id, DRM_MODE_PAGE_FLIP_EVENT, &wait));
			while (wait) {
				struct pollfd pf = {fd, POLLIN, 0}; CK(poll(&pf, 1, 2000) == 1);
				drmEventContext ev = {.version = 2, .page_flip_handler = flipped}; CK(!drmHandleEvent(fd, &ev));
			}
			gbm_surface_release_buffer(gs, shown);
		}
		shown = bo;
	}
	clock_gettime(CLOCK_MONOTONIC, &t1);
	printf("gl: %d frames, %d flips, %ld ms\n", frames, flips, (t1.tv_sec - t0.tv_sec) * 1000 + (t1.tv_nsec - t0.tv_nsec) / 1000000);
	printf("gl: %s\n", bad ? "FAILED" : "picture on screen"); fflush(stdout);
	sleep(hold);
	eglMakeCurrent(d, 0, 0, 0); eglDestroySurface(d, s); eglDestroyContext(d, cx); eglTerminate(d);
	gbm_surface_release_buffer(gs, shown); gbm_surface_destroy(gs); gbm_device_destroy(gbm); close(fd);
	return bad;
}
