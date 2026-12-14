/*
 * D2D top-down mode.
 *
 * The level stays 3D. The camera hangs above the player's ship looking
 * straight down (world -Y), anything above a cut plane just over the
 * ship is clipped away, and the ship is flown in the horizontal plane:
 * keys move it relative to the screen, the mouse aims it.
 */
#ifndef _TOPDOWN_H
#define _TOPDOWN_H

#include "fix.h"
#include "object.h"

extern int Topdown_enabled;	// 0 = original first-person game (-firstperson)
extern fix Topdown_height;	// camera height above the ship
extern int Topdown_draw_viewer;	// render_object() draws the Viewer too
// Options (Options menu, saved in descent.cfg)
extern int Topdown_aim_lock;	// fire held: keep the right stick's last aim
extern int Topdown_headlight;	// a beam of light ahead of the ship
extern int Topdown_glow;	// glow around shots, explosions and lit floors

// Screen position of the ship in game-screen pixels, from the last frame.
extern int Topdown_ship_sx, Topdown_ship_sy;

int topdown_active(void);
void topdown_aim(object *obj, vms_vector *pos, int segnum, vms_vector *dir);
int topdown_side_vertical(int segnum, int side, vms_vector *centre);
int topdown_floor_below(object *obj, fix *floor_y);
int topdown_marker_dir(int segnum, int side, vms_vector *centre, int *target);	// 0, 1 up, 2 down
typedef struct { short x, y; short dir, target; fix dist; } Topdown_marker;	// dir 1 up
#define TOPDOWN_MAX_MARKERS 16
extern Topdown_marker Topdown_markers[TOPDOWN_MAX_MARKERS];
extern int Topdown_num_markers;
void topdown_draw_markers(void);		// from draw_hud()
void topdown_render_frame(fix eye_offset);	// render.c
void topdown_filter_controls(void);		// end of controls_read_all()
void topdown_flying_controls(object *obj);	// replaces read_flying_controls()

// Supplied by the platform layer.
void platform_get_mouse(int *x, int *y);	// game-screen pixels
int platform_take_wheel(void);			// wheel clicks since last call
int platform_take_weapon_cycle(int secondary);	// queued gamepad weapon steps: +1, -1 or 0
// Gamepad stick 0 = left (move), 1 = right (aim): returns 1 when pushed past
// the dead zone, with x right / y down in -1..1.
int platform_gamepad_stick(int stick, float *x, float *y);
int platform_gamepad_in_use(void);		// gamepad used more recently than the mouse

#endif
