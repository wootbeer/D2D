/* D2D PC platform layer: shared state between the SDL3 platform files. */
#ifndef D2D_PLATFORM_H
#define D2D_PLATFORM_H
#include <SDL3/SDL.h>

extern SDL_Window *platform_window;
extern int platform_game_w, platform_game_h;   /* the engine's screen size */
extern int platform_mouse_flight;              /* mouse steers the ship in flight */
extern volatile int platform_quit_requested;

void platform_pump_events(void);
void input_init(void);
void input_end_frame(void);
/* Append a line to d2d.log (next to the exe). */
void platform_log(const char *fmt, ...);
void platform_music_poll(void);		/* keep looping songs going */
void platform_music_kill(void);		/* stop music at once (crash/fatal) */

/* Gamepads (gamepad.c). */
#include <stdbool.h>
union SDL_Event;
bool platform_in_flight(void);			/* playing, not in a menu */
void gamepad_handle_event(const union SDL_Event *ev);
void gamepad_update(void);
void gamepad_mouse_used(void);
void gamepad_raw_key(int raw, bool down);
void platform_gl_defaults(void);
int gamepad_take_zoom(void);

#endif
