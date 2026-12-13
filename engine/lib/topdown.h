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

// Screen position of the ship in game-screen pixels, from the last frame.
extern int Topdown_ship_sx, Topdown_ship_sy;

int topdown_active(void);
void topdown_render_frame(fix eye_offset);	// render.c
void topdown_filter_controls(void);		// end of controls_read_all()
void topdown_flying_controls(object *obj);	// replaces read_flying_controls()

// Supplied by the platform layer.
void platform_get_mouse(int *x, int *y);	// game-screen pixels
int platform_take_wheel(void);			// wheel clicks since last call

#endif
