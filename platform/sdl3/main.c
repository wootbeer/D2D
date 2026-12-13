/*
 * D2D PC platform layer: entry point.
 *
 * Finds the game data, opens an SDL3 window with an OpenGL context (the
 * engine's renderer is OpenGL ES 1 style fixed-function GL, which desktop
 * OpenGL runs as-is), then hands over to the original descent_main().
 *
 * Options (besides Descent's own command line switches):
 *   -data <dir>      folder holding DESCENT.HOG and DESCENT.PIG
 *   -width <w> -height <h>   game resolution (default 1280x960)
 *   -fullscreen      borderless fullscreen at the desktop resolution
 *   -novsync         don't wait for vertical sync
 *   -nomouseflight   mouse doesn't steer the ship
 */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "platform.h"

extern int descent_main(int argc, char **argv);
extern const char *Resource_path;
extern const char *Document_path;

SDL_Window *platform_window;
int platform_game_w = 1280, platform_game_h = 960;
int platform_mouse_flight = 1;
volatile int platform_quit_requested = 0;

static int has_file(const char *dir, const char *name)
{
	char path[1024];
	SDL_PathInfo info;
	snprintf(path, sizeof(path), "%s/%s", dir, name);
	if (SDL_GetPathInfo(path, &info))
		return 1;
	/* Linux file names are case sensitive; the GOG/CD files are upper case
	 * but people often have them lower case. cfile_get_filehandle() copes. */
	{
		char lower[64];
		size_t i;
		for (i = 0; name[i] && i < sizeof(lower) - 1; i++)
			lower[i] = (char) tolower((unsigned char) name[i]);
		lower[i] = 0;
		snprintf(path, sizeof(path), "%s/%s", dir, lower);
		return SDL_GetPathInfo(path, &info);
	}
}

static char *strip_slash(char *s)
{
	size_t n = strlen(s);
	while (n > 1 && (s[n - 1] == '/' || s[n - 1] == '\\'))
		s[--n] = 0;
	return s;
}

static const char *find_data_dir(const char *arg)
{
	static char buf[1024];
	const char *base = SDL_GetBasePath();
	const char *candidates[4];
	int n = 0, i;

	if (arg)
		candidates[n++] = arg;
	candidates[n++] = ".";
	if (base) {
		candidates[n++] = base;
		snprintf(buf, sizeof(buf), "%sdata", base);
		candidates[n++] = buf;
	}
	for (i = 0; i < n; i++) {
		if (has_file(candidates[i], "DESCENT.HOG") && has_file(candidates[i], "DESCENT.PIG"))
			return strip_slash(SDL_strdup(candidates[i]));
	}
	return NULL;
}

int main(int argc, char **argv)
{
	const char *data_arg = NULL;
	int fullscreen = 0, vsync = 1, i, n = 0;
	char ws[16], hs[16];
	char **args;
	SDL_GLContext gl;

	for (i = 1; i < argc; i++) {
		if (!SDL_strcasecmp(argv[i], "-data") && i + 1 < argc) data_arg = argv[++i];
		else if (!SDL_strcasecmp(argv[i], "-width") && i + 1 < argc) platform_game_w = atoi(argv[++i]);
		else if (!SDL_strcasecmp(argv[i], "-height") && i + 1 < argc) platform_game_h = atoi(argv[++i]);
		else if (!SDL_strcasecmp(argv[i], "-fullscreen")) fullscreen = 1;
		else if (!SDL_strcasecmp(argv[i], "-novsync")) vsync = 0;
		else if (!SDL_strcasecmp(argv[i], "-nomouseflight")) platform_mouse_flight = 0;
	}

	if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
		fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
		return 1;
	}

	Resource_path = find_data_dir(data_arg);
	if (!Resource_path) {
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "D2D",
			"Can't find DESCENT.HOG and DESCENT.PIG.\n\n"
			"Put them next to the game, in a 'data' folder beside it,\n"
			"or start the game with:  d2d -data <folder>", NULL);
		return 1;
	}
	/* Saves, pilots and descent.cfg go beside the data, as in DOS Descent. */
	Document_path = Resource_path;

	if (fullscreen) {
		const SDL_DisplayMode *dm = SDL_GetDesktopDisplayMode(SDL_GetPrimaryDisplay());
		if (dm) {
			platform_game_w = dm->w;
			platform_game_h = dm->h;
		}
	}

	SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	platform_window = SDL_CreateWindow("D2D", platform_game_w, platform_game_h,
		SDL_WINDOW_OPENGL | (fullscreen ? SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS : 0));
	if (!platform_window) {
		fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
		return 1;
	}
	gl = SDL_GL_CreateContext(platform_window);
	if (!gl) {
		fprintf(stderr, "OpenGL context failed: %s\n", SDL_GetError());
		return 1;
	}
	SDL_GL_SetSwapInterval(vsync ? 1 : 0);
	/* GL state the engine expects to find already set: on Android it is set
	 * by DescentView.initEgl() in Java, not by the C code. Without blending,
	 * transparent pixels (around font glyphs, etc.) draw as solid white. */
	{
		int pw, ph;
		SDL_GetWindowSizeInPixels(platform_window, &pw, &ph);
		glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
		glEnable(GL_CULL_FACE);
		glCullFace(GL_BACK);
		glViewport(0, 0, pw, ph);
		glEnable(GL_BLEND);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	}
	/* The engine's coordinates are game pixels: if the OS gave a different
	 * drawable size (HiDPI), render at the game size and let GL scale. */
	{
		int pw, ph;
		SDL_GetWindowSizeInPixels(platform_window, &pw, &ph);
		if (pw > 0 && ph > 0 && !fullscreen) {
			platform_game_w = pw;
			platform_game_h = ph;
		}
	}
	input_init();

	/* Pass the original command line through, plus the screen size. */
	args = (char **) SDL_calloc(argc + 5, sizeof(char *));
	args[n++] = argv[0];
	for (i = 1; i < argc; i++) {
		if ((!SDL_strcasecmp(argv[i], "-data") || !SDL_strcasecmp(argv[i], "-width") ||
			 !SDL_strcasecmp(argv[i], "-height")) && i + 1 < argc) { i++; continue; }
		args[n++] = argv[i];
	}
	snprintf(ws, sizeof(ws), "%d", platform_game_w);
	snprintf(hs, sizeof(hs), "%d", platform_game_h);
	args[n++] = "-width";  args[n++] = ws;
	args[n++] = "-height"; args[n++] = hs;

	return descent_main(n, args);
}
