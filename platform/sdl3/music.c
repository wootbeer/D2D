/*
 * D2D PC platform layer: music.
 *
 * Descent's songs are HMP files. engine/main/hmp.c converts them to standard
 * MIDI (hmp2mid, from the d1x project). On Windows the MIDI file is played by
 * the built-in Windows synthesizer through MCI, which is close to how the
 * game sounded on a General MIDI card. Elsewhere music is silent for now.
 */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL3/SDL.h>

#include "hmp.h"

extern const char *Document_path;
extern void hmp2mid(hmp_file *hmp, unsigned char **midbuf, unsigned int *midlen);

void hmp_init(void) {}

#ifdef _WIN32
/* Declared here rather than via <windows.h>, whose byte/WORD types clash
 * with Descent's own (types.h, pulled in by hmp.h). Link with winmm. */
__declspec(dllimport) unsigned int __stdcall mciSendStringA(const char *command,
	char *ret, unsigned int ret_len, void *callback_window);

static bool music_open = false, music_loop = false, music_muted = false;
static SDL_TimerID loop_timer = 0;

static Uint32 SDLCALL loop_check(void *userdata, SDL_TimerID id, Uint32 interval)
{
	char mode[32] = "";
	(void) userdata; (void) id;
	if (music_open && music_loop && !music_muted) {
		mciSendStringA("status d2dmusic mode", mode, sizeof(mode), NULL);
		if (!SDL_strcmp(mode, "stopped"))
			mciSendStringA("play d2dmusic from 0", NULL, 0, NULL);
	}
	return interval;
}

void hmp_stop(hmp_file *hmp)
{
	(void) hmp;
	if (music_open) {
		mciSendStringA("stop d2dmusic", NULL, 0, NULL);
		mciSendStringA("close d2dmusic", NULL, 0, NULL);
		music_open = false;
	}
}

/* Called on crashes and fatal errors so the music doesn't play on with no
 * game window (MCI plays from its own thread). */
void platform_music_kill(void)
{
	music_loop = false;
	mciSendStringA("close all", NULL, 0, NULL);
	music_open = false;
}

void hmp_setvolume(hmp_file *hmp, int volume)
{
	(void) hmp;
	/* The MCI sequencer has no volume control: treat 0 as pause. */
	music_muted = volume <= 0;
	if (music_open)
		mciSendStringA(music_muted ? "pause d2dmusic" : "resume d2dmusic", NULL, 0, NULL);
}

int hmp_play(hmp_file *hmp, bool loop)
{
	unsigned char *midbuf = NULL;
	unsigned int midlen = 0;
	char path[1024], cmd[1200];
	FILE *f;

	hmp_stop(hmp);
	hmp2mid(hmp, &midbuf, &midlen);
	if (!midbuf)
		return -1;
	snprintf(path, sizeof(path), "%s\\d2d-music.mid", Document_path ? Document_path : ".");
	f = fopen(path, "wb");
	if (!f) {
		free(midbuf);
		return -1;
	}
	fwrite(midbuf, 1, midlen, f);
	fclose(f);
	free(midbuf);

	snprintf(cmd, sizeof(cmd), "open \"%s\" type sequencer alias d2dmusic", path);
	if (mciSendStringA(cmd, NULL, 0, NULL) != 0)
		return -1;
	music_open = true;
	music_loop = loop;
	if (!music_muted)
		mciSendStringA("play d2dmusic from 0", NULL, 0, NULL);
	if (!loop_timer)
		loop_timer = SDL_AddTimer(1000, loop_check, NULL);
	return 0;
}

#else   /* no system MIDI synthesizer: silent for now */

void platform_music_kill(void) { }
void hmp_stop(hmp_file *hmp) { (void) hmp; }
void hmp_setvolume(hmp_file *hmp, int volume) { (void) hmp; (void) volume; }
int hmp_play(hmp_file *hmp, bool loop) { (void) hmp; (void) loop; return 0; }

#endif
