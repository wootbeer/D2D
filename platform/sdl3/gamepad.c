/*
 * D2D PC platform layer: gamepads (any controller SDL3 knows: Xbox,
 * PlayStation, Switch Pro, most generic pads). Hot-plugging works.
 *
 * Buttons become the keyboard keys the game already understands, so menus,
 * the automap and the pause screen need nothing new. The sticks are read
 * directly by the top-down flight code (platform_gamepad_stick()).
 *
 *            in flight                    in menus
 *   L stick  move                         up / down / left / right
 *   R stick  aim                          -
 *   RT / LT  fire primary / secondary     -
 *   RB / LB  lift up / down (E / Q)       -
 *   A        flare                        select (Enter)
 *   X        drop bomb                    -
 *   Y / B    next primary / secondary     - / back (Esc)
 *   D-pad    up/down zoom, left/right     up / down / left / right
 *            previous / next primary
 *   Back     automap (Tab)                Tab
 *   Start    game menu (Esc)              select (Enter)
 */
#include <SDL3/SDL.h>
#include <stdbool.h>
#include <math.h>

#include "platform.h"

extern void key_handler(unsigned char scancode, bool down);

#define MAX_PADS 4
#define DEAD_ZONE 0.25f
#define TRIGGER_ON 0.35f

static SDL_Gamepad *pads[MAX_PADS];
static unsigned char held_key[SDL_GAMEPAD_BUTTON_COUNT];	/* key each button pressed */
static unsigned char trigger_key[2];
static unsigned char stick_key[4];	/* left stick as arrows in menus: up, down, left, right */
static int weapon_steps[2];
static int wheel_from_pad;
static Uint64 last_pad_use, last_mouse_use;

enum { K_ESC = 0x01, K_ENTER = 0x1C, K_TAB = 0x0F, K_CTRL = 0x1D, K_SPACE = 0x39,
	   K_E = 0x12, K_Q = 0x10, K_F = 0x21, K_B = 0x30,
	   K_UP = 0xC8, K_DOWN = 0xD0, K_LEFT = 0xCB, K_RIGHT = 0xCD };

static SDL_Gamepad *active_pad(void)
{
	int i;
	for (i = 0; i < MAX_PADS; i++)
		if (pads[i])
			return pads[i];
	return NULL;
}

static void press(unsigned char *slot, unsigned char key)
{
	if (*slot == key)
		return;
	if (*slot)
		key_handler(*slot, false);
	*slot = key;
	if (key)
		key_handler(key, true);
}

/* Release every key a gamepad is holding (mode change, unplug). */
static void release_all(void)
{
	int i;
	for (i = 0; i < SDL_GAMEPAD_BUTTON_COUNT; i++)
		press(&held_key[i], 0);
	press(&trigger_key[0], 0);
	press(&trigger_key[1], 0);
	for (i = 0; i < 4; i++)
		press(&stick_key[i], 0);
}

static void button(int b, bool down)
{
	bool flight = platform_in_flight();
	unsigned char key = 0;

	last_pad_use = SDL_GetTicks();
	if (!down) {
		press(&held_key[b], 0);
		return;
	}
	if (flight) {
		switch (b) {
		case SDL_GAMEPAD_BUTTON_SOUTH:          key = K_F; break;
		case SDL_GAMEPAD_BUTTON_WEST:           key = K_B; break;
		case SDL_GAMEPAD_BUTTON_NORTH:          weapon_steps[0]++; break;
		case SDL_GAMEPAD_BUTTON_EAST:           weapon_steps[1]++; break;
		case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: key = K_E; break;
		case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER:  key = K_Q; break;
		case SDL_GAMEPAD_BUTTON_DPAD_UP:        wheel_from_pad++; break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:      wheel_from_pad--; break;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:      weapon_steps[0]--; break;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT:     weapon_steps[0]++; break;
		case SDL_GAMEPAD_BUTTON_BACK:           key = K_TAB; break;
		case SDL_GAMEPAD_BUTTON_START:          key = K_ESC; break;
		default: break;
		}
	} else {
		switch (b) {
		case SDL_GAMEPAD_BUTTON_SOUTH:      key = K_ENTER; break;
		case SDL_GAMEPAD_BUTTON_EAST:       key = K_ESC; break;
		case SDL_GAMEPAD_BUTTON_START:      key = K_ENTER; break;
		case SDL_GAMEPAD_BUTTON_BACK:       key = K_TAB; break;
		case SDL_GAMEPAD_BUTTON_DPAD_UP:    key = K_UP; break;
		case SDL_GAMEPAD_BUTTON_DPAD_DOWN:  key = K_DOWN; break;
		case SDL_GAMEPAD_BUTTON_DPAD_LEFT:  key = K_LEFT; break;
		case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: key = K_RIGHT; break;
		default: break;
		}
	}
	press(&held_key[b], key);
}

void gamepad_handle_event(const SDL_Event *ev)
{
	int i;

	switch (ev->type) {
	case SDL_EVENT_GAMEPAD_ADDED:
		for (i = 0; i < MAX_PADS; i++) {
			if (!pads[i]) {
				pads[i] = SDL_OpenGamepad(ev->gdevice.which);
				if (pads[i])
					platform_log("gamepad connected: %s", SDL_GetGamepadName(pads[i]));
				break;
			}
		}
		break;
	case SDL_EVENT_GAMEPAD_REMOVED:
		for (i = 0; i < MAX_PADS; i++) {
			if (pads[i] && SDL_GetGamepadID(pads[i]) == ev->gdevice.which) {
				platform_log("gamepad disconnected");
				SDL_CloseGamepad(pads[i]);
				pads[i] = NULL;
				release_all();
			}
		}
		break;
	case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
	case SDL_EVENT_GAMEPAD_BUTTON_UP:
		if (ev->gbutton.button < SDL_GAMEPAD_BUTTON_COUNT)
			button(ev->gbutton.button, ev->type == SDL_EVENT_GAMEPAD_BUTTON_DOWN);
		break;
	default:
		break;
	}
}

static float axis(SDL_Gamepad *p, SDL_GamepadAxis a)
{
	return SDL_GetGamepadAxis(p, a) / 32767.0f;
}

/* D2D_TEST_GAMEPAD=1: attach an SDL virtual gamepad that holds the left
 * stick right and pulls the right trigger while flying (automated tests). */
static SDL_JoystickID test_pad = 0;
static void test_gamepad(bool flight)
{
	static int tried = 0;
	SDL_Joystick *j;

	if (!tried) {
		SDL_VirtualJoystickDesc desc;
		tried = 1;
		if (!SDL_getenv("D2D_TEST_GAMEPAD"))
			return;
		SDL_INIT_INTERFACE(&desc);
		desc.type = SDL_JOYSTICK_TYPE_GAMEPAD;
		desc.naxes = SDL_GAMEPAD_AXIS_COUNT;
		desc.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
		desc.name = "D2D test gamepad";
		test_pad = SDL_AttachVirtualJoystick(&desc);
	}
	if (!test_pad || !(j = SDL_GetJoystickFromID(test_pad)))
		return;
	SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_LEFTX, flight ? 32767 : 0);
	SDL_SetJoystickVirtualAxis(j, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, flight ? 32767 : -32768);
	/* D2D_TEST_GAMEPAD=buttons: also tap each flight button in turn */
	if (flight && !SDL_strcmp(SDL_getenv("D2D_TEST_GAMEPAD"), "buttons")) {
		static const int seq[] = { SDL_GAMEPAD_BUTTON_NORTH, SDL_GAMEPAD_BUTTON_EAST,
			SDL_GAMEPAD_BUTTON_DPAD_LEFT, SDL_GAMEPAD_BUTTON_DPAD_RIGHT, SDL_GAMEPAD_BUTTON_SOUTH,
			SDL_GAMEPAD_BUTTON_WEST, SDL_GAMEPAD_BUTTON_DPAD_UP, SDL_GAMEPAD_BUTTON_DPAD_DOWN,
			SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, SDL_GAMEPAD_BUTTON_BACK };
		static Uint64 next = 0;
		static int i = 0, down = 0;
		Uint64 now = SDL_GetTicks();
		if (!next) next = now + 3000;
		if (now >= next) {
			int b = seq[i % (int) SDL_arraysize(seq)];
			if (!down) platform_log("test pad: button %d", b);
			SDL_SetJoystickVirtualButton(j, b, !down);
			if (down) i++;
			down = !down;
			next = now + (down ? 300 : 1200);
		}
	}
}

/* Called after each event pump: triggers, and the left stick in menus. */
void gamepad_update(void)
{
	static bool was_flight = false;
	SDL_Gamepad *p;
	bool flight = platform_in_flight();

	test_gamepad(flight);
	p = active_pad();

	if (flight != was_flight) {	/* don't carry held keys across modes */
		release_all();
		was_flight = flight;
	}
	if (!p)
		return;

	if (flight) {
		float rt = axis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER), lt = axis(p, SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
		press(&trigger_key[0], rt > TRIGGER_ON ? K_CTRL : 0);
		press(&trigger_key[1], lt > TRIGGER_ON ? K_SPACE : 0);
		if (rt > TRIGGER_ON || lt > TRIGGER_ON)
			last_pad_use = SDL_GetTicks();
	} else {
		float x = axis(p, SDL_GAMEPAD_AXIS_LEFTX), y = axis(p, SDL_GAMEPAD_AXIS_LEFTY);
		press(&stick_key[0], y < -0.6f ? K_UP : 0);
		press(&stick_key[1], y > 0.6f ? K_DOWN : 0);
		press(&stick_key[2], x < -0.6f ? K_LEFT : 0);
		press(&stick_key[3], x > 0.6f ? K_RIGHT : 0);
	}
}

int platform_gamepad_stick(int stick, float *x, float *y)
{
	SDL_Gamepad *p = active_pad();
	float ax, ay, m;

	if (!p)
		return 0;
	ax = axis(p, stick ? SDL_GAMEPAD_AXIS_RIGHTX : SDL_GAMEPAD_AXIS_LEFTX);
	ay = axis(p, stick ? SDL_GAMEPAD_AXIS_RIGHTY : SDL_GAMEPAD_AXIS_LEFTY);
	m = sqrtf(ax * ax + ay * ay);
	if (m < DEAD_ZONE)
		return 0;
	/* radial dead zone, rescaled so just past it is ~0 and full tilt is 1 */
	{
		float s = (m > 1.0f ? 1.0f : (m - DEAD_ZONE) / (1.0f - DEAD_ZONE)) / m;
		*x = ax * s;
		*y = ay * s;
	}
	last_pad_use = SDL_GetTicks();
	return 1;
}

void gamepad_mouse_used(void)
{
	last_mouse_use = SDL_GetTicks();
}

int platform_gamepad_in_use(void)
{
	return active_pad() && last_pad_use > last_mouse_use;
}

int platform_take_weapon_cycle(int secondary)
{
	int *s = &weapon_steps[secondary ? 1 : 0];
	if (*s > 0) { (*s)--; return 1; }
	if (*s < 0) { (*s)++; return -1; }
	return 0;
}

int gamepad_take_zoom(void)
{
	int z = wheel_from_pad;
	wheel_from_pad = 0;
	return z;
}
