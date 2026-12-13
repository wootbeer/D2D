/*
 * D2D PC platform layer: presenting frames.
 *
 * The engine draws straight into the GL back buffer and calls
 * showRenderBuffer() when a frame is done. Like the DOS game it assumes the
 * previous frame is still there afterwards (menus and fades draw only what
 * changed, and read the screen back). Desktop GL doesn't promise that after
 * a swap, so the finished frame is copied to a texture before the swap and
 * painted back right after, exactly as the Android port does on GPUs that
 * refuse EGL_BUFFER_PRESERVED.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL.h>

#include "gr.h"
#include "platform.h"

extern const char *Document_path;

extern int can_save_screen;
extern void ogles_draw_saved_screen(GLuint saved_screen_tex);
extern void ogles_copy_screen_to_tex(GLenum format, int w, int h);

static GLuint Last_frame_tex = 0;
static GLint Last_frame_w = 0, Last_frame_h = 0;

void diag_log(const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);
}

void getRenderBufferSize(GLint *width, GLint *height)
{
	int w = 0, h = 0;
	SDL_GetWindowSizeInPixels(platform_window, &w, &h);
	*width = w;
	*height = h;
}

static void save_frame(void)
{
	GLint w, h;
	getRenderBufferSize(&w, &h);
	if (w <= 0 || h <= 0)
		return;
	glEnable(GL_TEXTURE_2D);
	if (Last_frame_tex == 0 || w != Last_frame_w || h != Last_frame_h) {
		if (Last_frame_tex == 0)
			glGenTextures(1, &Last_frame_tex);
		glBindTexture(GL_TEXTURE_2D, Last_frame_tex);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
		ogles_copy_screen_to_tex(GL_RGB, w, h);	/* (power-of-two if it must be) */
		Last_frame_w = w;
		Last_frame_h = h;
	} else {
		glBindTexture(GL_TEXTURE_2D, Last_frame_tex);
		glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
	}
}

static void restore_frame(void)
{
	GLboolean depth, cull, blend;
	if (Last_frame_tex == 0)
		return;
	/* (not glIsEnabled: the Android emulator's GLES 1 library only handles
	 * client-array caps there and reads out of bounds for these) */
	glGetBooleanv(GL_DEPTH_TEST, &depth);
	glGetBooleanv(GL_CULL_FACE, &cull);
	glGetBooleanv(GL_BLEND, &blend);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glDisable(GL_BLEND);
	glMatrixMode(GL_PROJECTION);
	glPushMatrix();
	glLoadIdentity();
	glMatrixMode(GL_MODELVIEW);
	glPushMatrix();
	glLoadIdentity();
	ogles_draw_saved_screen(Last_frame_tex);
	glPopMatrix();
	glMatrixMode(GL_PROJECTION);
	glPopMatrix();
	glMatrixMode(GL_MODELVIEW);
	if (depth) glEnable(GL_DEPTH_TEST);
	if (cull) glEnable(GL_CULL_FACE);
	if (blend) glEnable(GL_BLEND);
}

static void write_frame_bmp(const char *name)
{
	GLint w, h;
	SDL_Surface *s;
	getRenderBufferSize(&w, &h);
	s = SDL_CreateSurface(w, h, SDL_PIXELFORMAT_ABGR8888);
	if (!s)
		return;
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s->pixels);
	SDL_FlipSurface(s, SDL_FLIP_VERTICAL);
	if (!SDL_SaveBMP(s, name))
		platform_log("screenshot %s failed: %s", name, SDL_GetError());
	SDL_DestroySurface(s);
}

/* Print Screen: pick the next free screenNN.bmp next to the exe. The frame is
 * read just before the next buffer swap, when the back buffer is complete. */
static char pending_shot[1100];
int platform_save_screenshot(char *name, int len)
{
	int i;
	for (i = 0; i < 1000; i++) {
		char path[1100];
		FILE *f;
		snprintf(path, sizeof(path), "%s/screen%03d.bmp", Document_path ? Document_path : ".", i);
		f = fopen(path, "rb");
		if (f) {
			fclose(f);
			continue;
		}
		snprintf(pending_shot, sizeof(pending_shot), "%s", path);
		snprintf(name, len, "screen%03d.bmp", i);
		return 1;
	}
	return 0;
}

/* Optional: -screenshot-every <n> writes frame n, 2n, ... as BMP (testing). */
static void maybe_screenshot(void)
{
	static int frame = 0, every = -1;
	if (every < 0) {
		const char *e = SDL_getenv("D2D_SCREENSHOT_EVERY");
		every = e ? atoi(e) : 0;
	}
	frame++;
	if (every > 0 && frame % every == 0) {
		char name[1100];
		snprintf(name, sizeof(name), "%s/shot%05d.bmp", Document_path ? Document_path : ".", frame);
		write_frame_bmp(name);
	}
	if (pending_shot[0]) {
		write_frame_bmp(pending_shot);
		platform_log("screenshot saved: %s", pending_shot);
		pending_shot[0] = 0;
	}
}

void showRenderBuffer(void)
{
	static unsigned long frames = 0;
	if (frames++ == 0)
		platform_log("first frame shown");
	else if (frames == 600)
		platform_log("600 frames shown");
	maybe_screenshot();
	save_frame();
	SDL_GL_SwapWindow(platform_window);
	restore_frame();
	can_save_screen = !can_save_screen;
	input_end_frame();
	platform_pump_events();
}
