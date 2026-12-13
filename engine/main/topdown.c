/*
 * D2D top-down controls.
 *
 * Movement is relative to the screen: W/Up moves toward the top of the
 * screen (world +Z), D/Right toward the right (world +X). The ship always
 * stays level and turns to face the mouse cursor, so the guns fire where
 * the player points. Height is held automatically at the middle of the
 * segment the ship is in; E and Q lift the ship up or down through shafts.
 *
 * Controls that make no sense from above are dropped: pitch, turn, bank,
 * slide, accelerate/reverse, cruise and rear view. Fire, flare, bomb,
 * weapon select, automap and the menus are left alone.
 */
#include <stdlib.h>
#include <stdio.h>

#include "inferno.h"
#include "game.h"
#include "object.h"
#include "player.h"
#include "controls.h"
#include "key.h"
#include "kconfig.h"
#include "args.h"
#include "gameseg.h"
#include "endlevel.h"
#include "vecmat.h"
#include "topdown.h"

int Topdown_enabled = 1;
fix Topdown_height = i2f(80);
int Topdown_draw_viewer = 0;
int Topdown_ship_sx = -1, Topdown_ship_sy = -1;

#define TOPDOWN_MIN_HEIGHT i2f(40)
#define TOPDOWN_MAX_HEIGHT i2f(200)

extern fix Cruise_speed;
extern int Player_num;

int topdown_active(void)
{
	static int checked_args = 0;

	if (!checked_args) {
		checked_args = 1;
		if (FindArg("-firstperson"))
			Topdown_enabled = 0;
	}

	return Topdown_enabled && ConsoleObject && Viewer == ConsoleObject &&
		Function_mode == FMODE_GAME && !Endlevel_sequence;
}

void topdown_filter_controls(void)
{
	int wheel;

	if (!topdown_active())
		return;

	Controls.pitch_time = 0;
	Controls.heading_time = 0;
	Controls.bank_time = 0;
	Controls.sideways_thrust_time = 0;
	Controls.vertical_thrust_time = 0;
	Controls.forward_thrust_time = 0;
	Controls.rear_view_down_count = 0;
	Controls.rear_view_down_state = 0;
	Cruise_speed = 0;

	// Mouse wheel and +/- on the keypad zoom the camera.
	wheel = platform_take_wheel();
	Topdown_height -= wheel * i2f(10);
	if (keyd_pressed[KEY_PADPLUS])
		Topdown_height -= FrameTime * 60;
	if (keyd_pressed[KEY_PADMINUS])
		Topdown_height += FrameTime * 60;
	if (Topdown_height < TOPDOWN_MIN_HEIGHT) Topdown_height = TOPDOWN_MIN_HEIGHT;
	if (Topdown_height > TOPDOWN_MAX_HEIGHT) Topdown_height = TOPDOWN_MAX_HEIGHT;
}

static fix clamp1(fix v)
{
	if (v > F1_0) return F1_0;
	if (v < -F1_0) return -F1_0;
	return v;
}

void topdown_flying_controls(object *obj)
{
	vms_vector move, up = {0, F1_0, 0}, fvec;
	int mx, mz, lift;
	int x, y, dx, dy;
	fix vy;

	if (Player_is_dead) {
		vm_vec_zero(&obj->mtype.phys_info.rotthrust);
		vm_vec_zero(&obj->mtype.phys_info.thrust);
		return;
	}
	if ((obj->type != OBJ_PLAYER) || (obj->id != Player_num))
		return;

	// --- Aim: face the mouse cursor, stay level.
	platform_get_mouse(&x, &y);
	dx = x - Topdown_ship_sx;
	dy = Topdown_ship_sy - y;
	if (Topdown_ship_sx >= 0 && dx * dx + dy * dy > 9) {
		fvec.x = i2f(dx);
		fvec.y = 0;
		fvec.z = i2f(dy);
	} else {
		fvec = obj->orient.fvec;
		fvec.y = 0;
	}
	if (vm_vec_mag_quick(&fvec) > F1_0 / 64)
		vm_vector_2_matrix(&obj->orient, &fvec, &up, NULL);

	vm_vec_zero(&obj->mtype.phys_info.rotthrust);
	vm_vec_zero(&obj->mtype.phys_info.rotvel);

	// --- Move relative to the screen.
	mx = (keyd_pressed[KEY_D] || keyd_pressed[KEY_RIGHT]) - (keyd_pressed[KEY_A] || keyd_pressed[KEY_LEFT]);
	mz = (keyd_pressed[KEY_W] || keyd_pressed[KEY_UP]) - (keyd_pressed[KEY_S] || keyd_pressed[KEY_DOWN]);
	move.x = i2f(mx);
	move.y = 0;
	move.z = i2f(mz);
	if (mx || mz)
		vm_vec_normalize(&move);
	vm_vec_scale(&move, FrameTime);

	// --- Height: lift keys in shafts, otherwise hold the segment's middle.
	lift = keyd_pressed[KEY_E] - keyd_pressed[KEY_Q];
	if (lift) {
		vy = i2f(lift);
	} else {
		vms_vector c;
		compute_segment_center(&c, &Segments[obj->segnum]);
		vy = fixdiv(c.y - obj->pos.y, i2f(4)) - obj->mtype.phys_info.velocity.y / 8;
		vy = clamp1(vy);
	}
	move.y = fixmul(vy, FrameTime);

	obj->mtype.phys_info.thrust = move;

	// Same frame-rate scaling as read_flying_controls().
	{
		fix ft = FrameTime;

		if ((ft < F1_0 / 2) && (ft << 15 <= Player_ship->max_thrust))
			ft = (Player_ship->max_thrust >> 15) + 1;

		vm_vec_scale(&obj->mtype.phys_info.thrust, fixdiv(Player_ship->max_thrust, ft));
	}

	if (getenv("D2D_DEBUG_TOPDOWN")) {
		static fix last = 0;
		if (GameTime - last > F1_0 / 2) {
			last = GameTime;
			fprintf(stderr, "td: ft=%d keys=%d,%d pos=%d,%d,%d thrust=%d,%d,%d vel=%d,%d,%d\n", FrameTime, mx, mz,
				obj->pos.x >> 16, obj->pos.y >> 16, obj->pos.z >> 16,
				obj->mtype.phys_info.thrust.x, obj->mtype.phys_info.thrust.y, obj->mtype.phys_info.thrust.z,
				obj->mtype.phys_info.velocity.x, obj->mtype.phys_info.velocity.y, obj->mtype.phys_info.velocity.z);
		}
	}
}
