/*
 * D2D top-down controls.
 *
 * Movement is relative to the screen: W/Up (or the left stick) moves toward
 * the top of the screen (world +Z), D/Right toward the right (world +X). The
 * ship always stays level and turns to face the mouse cursor or the right
 * stick, so the guns fire where the player points.
 *
 * Height: the ship hovers a fixed distance above the floor under it (rays
 * cast straight down and up find floor and ceiling), so ramps and steps are
 * followed. Over a drop-off or a shaft (a segment open downward) it holds
 * its height instead of falling in; E/Q (RB/LB) lift it up or down, and a
 * HUD hint says when that is possible.
 *
 * Controls that make no sense from above are dropped: pitch, turn, bank,
 * slide, accelerate/reverse, cruise and rear view. Fire, flare, bomb,
 * weapon select, automap and the menus are left alone.
 */
#include <stdlib.h>
#include <stdio.h>
#include <math.h>
#include <string.h>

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
#include "fvi.h"
#include "wall.h"
#include "gauges.h"
#include "weapon.h"
#include "gamefont.h"
#include "gr.h"
#include "topdown.h"

int Topdown_enabled = 1;
fix Topdown_height = i2f(80);
int Topdown_draw_viewer = 0;
int Topdown_aim_lock = 1;
int Topdown_headlight = 1;
int Topdown_glow = 1;
int Topdown_ship_sx = -1, Topdown_ship_sy = -1;

#define TOPDOWN_MIN_HEIGHT i2f(40)
#define TOPDOWN_MAX_HEIGHT i2f(200)

#define HOVER		i2f(10)		// height above the floor (corridors are ~20 tall)
#define RAY_LEN		i2f(400)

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

	// While dying, Viewer is the death camera circling the wreck; stay
	// top-down over the ship instead (topdown_render_frame centres on
	// ConsoleObject).
	return Topdown_enabled && ConsoleObject &&
		(Viewer == ConsoleObject || (Dead_player_camera && Viewer == Dead_player_camera)) &&
		Function_mode == FMODE_GAME && !Endlevel_sequence;
}

void topdown_filter_controls(void)
{
	int wheel, step;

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

	// Mouse wheel, keypad +/- and the gamepad D-pad zoom the camera.
	wheel = platform_take_wheel();
	Topdown_height -= wheel * i2f(10);
	if (keyd_pressed[KEY_PADPLUS])
		Topdown_height -= FrameTime * 60;
	if (keyd_pressed[KEY_PADMINUS])
		Topdown_height += FrameTime * 60;
	if (Topdown_height < TOPDOWN_MIN_HEIGHT) Topdown_height = TOPDOWN_MIN_HEIGHT;
	if (Topdown_height > TOPDOWN_MAX_HEIGHT) Topdown_height = TOPDOWN_MAX_HEIGHT;

	// Gamepad weapon cycling (Y / B), queued by the platform layer.
	while ((step = platform_take_weapon_cycle(0)) != 0)
		do_weapon_select_step(0, step);
	while ((step = platform_take_weapon_cycle(1)) != 0)
		do_weapon_select_step(1, step);
}

static fix clamp1(fix v)
{
	if (v > F1_0) return F1_0;
	if (v < -F1_0) return -F1_0;
	return v;
}

// Cast a ray straight up or down from the ship; returns 1 and the y of the
// wall it hits, 0 if it hits nothing within RAY_LEN.
static int ray_y(object *obj, fix dy, fix *hit_y)
{
	fvi_query fq;
	fvi_info hit;
	vms_vector p1 = obj->pos;

	p1.y += dy;
	fq.p0 = &obj->pos;
	fq.p1 = &p1;
	fq.startseg = obj->segnum;
	fq.rad = 0;
	fq.thisobjnum = obj - Objects;
	fq.ignore_obj_list = NULL;
	fq.flags = 0;
	if (find_vector_intersection(&fq, &hit) == HIT_WALL) {
		*hit_y = hit.hit_pnt.y;
		return 1;
	}
	return 0;
}

// Height of the floor straight below the object (for the renderer's lower
// cut); returns 0 if there is none within RAY_LEN.
int topdown_floor_below(object *obj, fix *floor_y)
{
	return ray_y(obj, -RAY_LEN, floor_y);
}

// Flat play: hovering over a door in the floor for a moment opens it (the
// ship then sinks through by following the floor). Keys still apply.
static void floor_door_check(object *obj)
{
	static int door_seg = -1, door_side = -1, done = 0;
	static fix since = 0;
	fvi_query fq;
	fvi_info hit;
	vms_vector p1 = obj->pos;
	int w;

	p1.y -= HOVER + i2f(8);
	fq.p0 = &obj->pos;
	fq.p1 = &p1;
	fq.startseg = obj->segnum;
	fq.rad = 0;
	fq.thisobjnum = obj - Objects;
	fq.ignore_obj_list = NULL;
	fq.flags = 0;
	if (find_vector_intersection(&fq, &hit) != HIT_WALL || hit.hit_side_seg < 0) {
		door_seg = -1;
		return;
	}
	w = Segments[hit.hit_side_seg].sides[hit.hit_side].wall_num;
	if (w < 0 || Walls[w].type != WALL_DOOR || (Walls[w].flags & WALL_DOOR_LOCKED)) {
		door_seg = -1;
		return;
	}
	if (hit.hit_side_seg != door_seg || hit.hit_side != door_side) {
		door_seg = hit.hit_side_seg;
		door_side = hit.hit_side;
		since = GameTime;
		done = 0;
		return;
	}
	if (!done && GameTime - since > F1_0 * 4 / 10) {
		done = 1;
		wall_hit_process(&Segments[door_seg], door_side, 0, Player_num, obj);
	}
}

// Can the ship fly PROBE units horizontally along dir from dy above (below)
// where it is now? A closed door counts as open: bumping it opens it.
#define PROBE	i2f(18)
static int probe_open(object *obj, fix dy, vms_vector *dir)
{
	fvi_query fq;
	fvi_info hit;
	vms_vector p0 = obj->pos, p1;
	int seg = obj->segnum;

	fq.thisobjnum = obj - Objects;
	fq.ignore_obj_list = NULL;
	fq.flags = 0;
	if (dy) {
		p0.y += dy;
		fq.p0 = &obj->pos;
		fq.p1 = &p0;
		fq.startseg = seg;
		fq.rad = obj->size / 2;
		if (find_vector_intersection(&fq, &hit) != HIT_NONE)
			return 0;
		seg = hit.hit_seg;
		if (seg < 0)
			return 0;
	}
	vm_vec_scale_add(&p1, &p0, dir, PROBE);
	fq.p0 = &p0;
	fq.p1 = &p1;
	fq.startseg = seg;
	fq.rad = obj->size / 2;
	if (find_vector_intersection(&fq, &hit) == HIT_NONE)
		return 1;
	if (hit.hit_type == HIT_WALL && hit.hit_side_seg >= 0) {
		int w = Segments[hit.hit_side_seg].sides[hit.hit_side].wall_num;
		if (w >= 0 && Walls[w].type == WALL_DOOR)
			return 1;
	}
	return 0;
}

// The ship is flown at a fixed height over the floor, so an opening or door
// set higher or lower in a wall would stop it. When the way ahead is blocked
// at this height but open a little higher or lower, return that height.
static int step_height(object *obj, vms_vector *move, fix *target)
{
	vms_vector dir = *move;
	int i;

	dir.y = 0;
	if (vm_vec_mag_quick(&dir) < F1_0 / 1000)
		return 0;
	vm_vec_normalize_quick(&dir);
	if (probe_open(obj, 0, &dir))
		return 0;
	for (i = 3; i <= 60; i += 3) {
		if (probe_open(obj, i2f(i), &dir)) {
			*target = obj->pos.y + i2f(i);
			return 1;
		}
		if (probe_open(obj, -i2f(i), &dir)) {
			*target = obj->pos.y - i2f(i);
			return 1;
		}
	}
	return 0;
}

// Does this side lead up (1) or down (2) somewhere the ship can go (an
// open side or an unlocked door)? 0 if not.
int topdown_side_vertical(int segnum, int side, vms_vector *centre)
{
	segment *seg = &Segments[segnum];
	vms_vector c, d;

	if (seg->children[side] < 0)
		return 0;
	if (!(WALL_IS_DOORWAY(seg, side) & WID_FLY_FLAG)) {
		int w = seg->sides[side].wall_num;
		if (w < 0 || Walls[w].type != WALL_DOOR || (Walls[w].flags & WALL_DOOR_LOCKED))
			return 0;
	}
	compute_segment_center(&c, seg);
	compute_center_point_on_side(centre, seg, side);
	vm_vec_sub(&d, centre, &c);
	vm_vec_normalize_quick(&d);
	return d.y > F1_0 * 6 / 10 ? 1 : d.y < -F1_0 * 6 / 10 ? 2 : 0;
}

// --- Which ways up and down are worth a marker.
// "This level" is what the ship can reach from its segment moving sideways
// (ramps and steps included, shafts not). Its footprint on the map is the
// union of those segments' x/z boxes. A way up or down is marked if it
// leads, within two segments, somewhere outside that footprint -- a
// tunnel or another area -- and not just to the upper half of a tall room.
// Doors in floors and ceilings are always marked.
static int level_seg = -1;
static unsigned char on_level[MAX_SEGMENTS];
static short level_list[MAX_SEGMENTS];
static int n_level;
static fix fp_box[MAX_SEGMENTS][4];		// minx, maxx, minz, maxz per level seg
static signed char mark_cache[MAX_SEGMENTS][MAX_SIDES_PER_SEGMENT];	// -1 unknown

static int side_passable(segment *seg, int side)
{
	int w;
	if (seg->children[side] < 0)
		return 0;
	if (WALL_IS_DOORWAY(seg, side) & WID_FLY_FLAG)
		return 1;
	w = seg->sides[side].wall_num;
	return w >= 0 && Walls[w].type == WALL_DOOR && !(Walls[w].flags & WALL_DOOR_LOCKED);
}

static int side_dir_y(int segnum, int side)		// 1 up, 2 down, 0 sideways
{
	vms_vector c, sc, d;
	compute_segment_center(&c, &Segments[segnum]);
	compute_center_point_on_side(&sc, &Segments[segnum], side);
	vm_vec_sub(&d, &sc, &c);
	vm_vec_normalize_quick(&d);
	return d.y > F1_0 * 6 / 10 ? 1 : d.y < -F1_0 * 6 / 10 ? 2 : 0;
}

static void update_level(int start)
{
	int head = 0, i, v, side;
	if (start == level_seg)
		return;
	level_seg = start;
	memset(on_level, 0, sizeof(on_level));
	memset(mark_cache, -1, sizeof(mark_cache));
	n_level = 0;
	on_level[start] = 1;
	level_list[n_level++] = start;
	while (head < n_level) {
		int sn = level_list[head++];
		segment *seg = &Segments[sn];
		for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++) {
			int ch = seg->children[side];
			if (ch < 0 || on_level[ch] || !side_passable(seg, side) || side_dir_y(sn, side))
				continue;
			on_level[ch] = 1;
			level_list[n_level++] = ch;
		}
	}
	for (i = 0; i < n_level; i++) {
		segment *seg = &Segments[level_list[i]];
		fix *b = fp_box[i];
		b[0] = b[2] = F1_0 * 0x7fff;
		b[1] = b[3] = -F1_0 * 0x7fff;
		for (v = 0; v < MAX_VERTICES_PER_SEGMENT; v++) {
			vms_vector *p = &Vertices[seg->verts[v]];
			if (p->x < b[0]) b[0] = p->x;
			if (p->x > b[1]) b[1] = p->x;
			if (p->z < b[2]) b[2] = p->z;
			if (p->z > b[3]) b[3] = p->z;
		}
	}
}

static int over_level(vms_vector *p)
{
	int i;
	for (i = 0; i < n_level; i++) {
		fix *b = fp_box[i];
		if (p->x >= b[0] - i2f(4) && p->x <= b[1] + i2f(4) && p->z >= b[2] - i2f(4) && p->z <= b[3] + i2f(4))
			return 1;
	}
	return 0;
}

// Does a segment have a floor -- a solid side facing down -- so the ship
// could hover there? The upper part of a tall room has none (it is open to
// the room below); a tunnel, a ledge or a floor above has.
static int has_floor(int segnum)
{
	segment *seg = &Segments[segnum];
	int side;
	for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++)
		if (side_dir_y(segnum, side) == 2 && !side_passable(seg, side))
			return 1;
	return 0;
}

// Does going through this side lead somewhere else: off this level's
// footprint, or to another floor (a tunnel crossing above, a balcony, the
// top of a shaft)? The search runs up through the open part of a tall room
// and up shafts, so the ways out of the ceiling are found from the bottom
// floor too. Returns the first such segment found, or -1.
#define LEADS_DEPTH	10
#define LEADS_QUEUE	512
static int leads_elsewhere(int child)
{
	static short q[LEADS_QUEUE], depth[LEADS_QUEUE];
	static unsigned char seen[MAX_SEGMENTS];
	int head = 0, tail = 0, found = -1, side;

	memset(seen, 0, sizeof(seen));
	q[tail] = child; depth[tail++] = 0; seen[child] = 1;
	while (head < tail && found < 0) {
		int sn = q[head], d = depth[head++];
		segment *seg = &Segments[sn];
		vms_vector c;
		compute_segment_center(&c, seg);
		if ((d <= 2 && !over_level(&c)) || has_floor(sn)) {
			found = sn;
			break;
		}
		if (d >= LEADS_DEPTH)
			continue;
		for (side = 0; side < MAX_SIDES_PER_SEGMENT && tail < LEADS_QUEUE; side++) {
			int ch = seg->children[side];
			if (ch < 0 || seen[ch] || on_level[ch] || !side_passable(seg, side))
				continue;
			if (side_dir_y(sn, side) == 2)	// not back down into the room
				continue;
			seen[ch] = 1;
			q[tail] = ch; depth[tail++] = d + 1;
		}
	}
	return found;
}

// Markers on the map for the ways up and down near the ship (filled in by
// topdown_render_frame(), drawn with the HUD).
Topdown_marker Topdown_markers[TOPDOWN_MAX_MARKERS];
int Topdown_num_markers = 0;

void topdown_draw_markers(void)
{
	int i;
	if (!topdown_active())
		return;
	gr_set_curfont(GAME_FONT);
	for (i = 0; i < Topdown_num_markers; i++) {
		Topdown_marker *m = &Topdown_markers[i];
		const char *txt = "E: UP";
		int w, h, aw;
		// Blink slowly so it reads as a marker, not part of the level.
		if ((GameTime >> 15) & 1)
			gr_set_fontcolor(m->dir == 1 ? gr_getcolor(0, 31, 31) : gr_getcolor(31, 31, 0), -1);
		else
			gr_set_fontcolor(m->dir == 1 ? gr_getcolor(0, 20, 20) : gr_getcolor(20, 20, 0), -1);
		gr_get_string_size((char *)txt, &w, &h, &aw);
		w = f2i(fixmul(Scale_factor, i2f(w)));
		h = f2i(fixmul(Scale_factor, i2f(h)));
		gr_scale_printf(m->x - w / 2, m->y - h / 2, Scale_factor, Scale_factor, "%s", txt);
	}
}

static int seg_mark_dir(int segnum, int want);

// Openings in neighbouring segments of the level (a long slot in a ceiling,
// say) are one way up: group them under the lowest segment number of the
// run, so only one marker is shown for the lot.
static int mark_group(int segnum, int dir)
{
	static short q[MAX_SEGMENTS];
	static unsigned char seen[MAX_SEGMENTS];
	int head = 0, tail = 0, best = segnum, side;
	memset(seen, 0, sizeof(seen));
	q[tail++] = segnum;
	seen[segnum] = 1;
	while (head < tail) {
		int sn = q[head++];
		segment *seg = &Segments[sn];
		if (sn < best)
			best = sn;
		for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++) {
			int ch = seg->children[side];
			if (ch < 0 || seen[ch] || !on_level[ch] || side_dir_y(sn, side) || !side_passable(seg, side))
				continue;
			seen[ch] = 1;
			if (seg_mark_dir(ch, dir))
				q[tail++] = ch;
		}
	}
	return best;
}

// For a side of a segment on the ship's level: 1 = mark "up", 2 = mark
// "down", 0 = no marker.
int topdown_marker_dir(int segnum, int side, vms_vector *centre, int *target)
{
	int dir, w;
	if (ConsoleObject)
		update_level(ConsoleObject->segnum);
	if (!on_level[segnum])
		return 0;
	dir = topdown_side_vertical(segnum, side, centre);
	if (!dir)
		return 0;
	if (mark_cache[segnum][side] < 0) {
		int to = Segments[segnum].children[side];
		w = Segments[segnum].sides[side].wall_num;
		if (!(w >= 0 && Walls[w].type == WALL_DOOR)) {
			to = leads_elsewhere(to);
			if (to < 0)
				dir = 0;
		}
		mark_cache[segnum][side] = (signed char) dir;
	}
	if (target)
		*target = mark_cache[segnum][side] ? mark_group(segnum, mark_cache[segnum][side]) : -1;
	return mark_cache[segnum][side];
}


static void lift_hint(int segnum)
{
	static int last_seg = -1, last_ways = 0;
	static fix last_time = 0;
	int ways;

	if (segnum == last_seg)
		return;
	last_seg = segnum;
	// Only ways up that lead somewhere new need the player: drops and floor
	// doors are taken automatically.
	ways = 0;
	{
		int side;
		vms_vector c;
		for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++)
			if (topdown_marker_dir(segnum, side, &c, NULL) == 1)
				ways = 1;
	}
	if (ways && ways != last_ways && GameTime - last_time > i2f(3)) {
		last_time = GameTime;
		HUD_init_message("Way up: hold E / RB");
	}
	last_ways = ways;
}

void topdown_flying_controls(object *obj)
{
	static fix hold_y, step_y, step_until = 0;
	static int hold_valid = 0, last_seg = -1;
	vms_vector move, up = {0, F1_0, 0}, fvec;
	fix mx, mz, vy, target;
	int lift, x, y, dx, dy;
	float sx, sy;
	int have_aim = 0;

	if (Player_is_dead) {
		vm_vec_zero(&obj->mtype.phys_info.rotthrust);
		vm_vec_zero(&obj->mtype.phys_info.thrust);
		hold_valid = 0;
		return;
	}
	if ((obj->type != OBJ_PLAYER) || (obj->id != Player_num))
		return;

	if (getenv("D2D_TD_MARKSTATS")) {	// Testing: count marked ways up from every segment
		static int done = 0;
		if (!done) {
			int sn, side, segs = 0, sides = 0, keep = obj->segnum;
			vms_vector c;
			done = 1;
			for (sn = 0; sn <= Highest_segment_index; sn++) {
				int any = 0;
				obj->segnum = sn;
				for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++)
					if (topdown_marker_dir(sn, side, &c, NULL) == 1) {
						sides++;
						any = 1;
					}
				segs += any;
				for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++)
					if (Segments[sn].children[side] == -2)
						fprintf(stderr, "exit seg %d side %d\n", sn, side);
				if (Segments[sn].special)
					fprintf(stderr, "special seg %d: %d\n", sn, Segments[sn].special);
			}
			obj->segnum = keep;
			fprintf(stderr, "markstats: %d segments of %d have a way up, %d sides\n", segs, Highest_segment_index + 1, sides);
		}
	}

	{	// Testing: D2D_TD_WARP=<segment> starts the ship in that segment.
		static int warped = 0;
		const char *w = getenv("D2D_TD_WARP");
		if (w && !warped) {
			int s = atoi(w);
			warped = 1;
			if (s >= 0 && s <= Highest_segment_index) {
				compute_segment_center(&obj->pos, &Segments[s]);
				obj_relink(obj - Objects, s);
			}
		}
	}

	// --- Aim: right stick if it's pushed, else the mouse (if it was the
	// last thing used), else the direction of movement on a gamepad.
	// Aim lock: let go of the right stick while firing and the ship keeps
	// the last aim until fire is let go (or the stick is used again).
	{
	static int stick_aimed = 0;
	int firing = Controls.fire_primary_state || Controls.fire_secondary_state;
	if (platform_gamepad_stick(1, &sx, &sy)) {
		fvec.x = fl2f(sx);
		fvec.y = 0;
		fvec.z = fl2f(-sy);
		have_aim = 1;
		stick_aimed = 1;
	} else if (Topdown_aim_lock && stick_aimed && firing && platform_gamepad_in_use()) {
		fvec = obj->orient.fvec;
		fvec.y = 0;
		have_aim = 1;
	} else if ((stick_aimed = 0), !platform_gamepad_in_use()) {
		platform_get_mouse(&x, &y);
		dx = x - Topdown_ship_sx;
		dy = Topdown_ship_sy - y;
		if (Topdown_ship_sx >= 0 && dx * dx + dy * dy > 9) {
			fvec.x = i2f(dx);
			fvec.y = 0;
			fvec.z = i2f(dy);
			have_aim = 1;
		}
	} else if (platform_gamepad_stick(0, &sx, &sy)) {
		fvec.x = fl2f(sx);
		fvec.y = 0;
		fvec.z = fl2f(-sy);
		have_aim = 1;
	}
	}
	if (!have_aim) {
		fvec = obj->orient.fvec;
		fvec.y = 0;
	}
	if (vm_vec_mag_quick(&fvec) > F1_0 / 64)
		vm_vector_2_matrix(&obj->orient, &fvec, &up, NULL);

	vm_vec_zero(&obj->mtype.phys_info.rotthrust);
	vm_vec_zero(&obj->mtype.phys_info.rotvel);

	// --- Move relative to the screen: keys plus the left stick.
	// Keys move relative to the ship: W/up flies the way it faces (towards
	// the mouse), S backs off, A/D strafe. (-screenmove: relative to the
	// screen instead.) The left stick always moves relative to the screen,
	// as in twin-stick games.
	{
		fix kx = i2f((keyd_pressed[KEY_D] || keyd_pressed[KEY_RIGHT]) - (keyd_pressed[KEY_A] || keyd_pressed[KEY_LEFT]));
		fix kz = i2f((keyd_pressed[KEY_W] || keyd_pressed[KEY_UP]) - (keyd_pressed[KEY_S] || keyd_pressed[KEY_DOWN]));
		static int screen_move = -1;
		if (screen_move < 0)
			screen_move = FindArg("-screenmove") ? 1 : 0;
		if (screen_move) {
			mx = kx;
			mz = kz;
		} else {
			// fvec/rvec of the ship, flattened (orient was just set above).
			vms_vector f = obj->orient.fvec, r = obj->orient.rvec;
			f.y = 0;
			r.y = 0;
			vm_vec_normalize_quick(&f);
			vm_vec_normalize_quick(&r);
			mx = fixmul(kz, f.x) + fixmul(kx, r.x);
			mz = fixmul(kz, f.z) + fixmul(kx, r.z);
		}
	}
	if (platform_gamepad_stick(0, &sx, &sy)) {
		mx += fl2f(sx);
		mz -= fl2f(sy);
	}
	move.x = mx;
	move.y = 0;
	move.z = mz;
	if (vm_vec_mag_quick(&move) > F1_0)
		vm_vec_normalize(&move);
	vm_vec_scale(&move, FrameTime);

	// --- Height.
	if (obj->segnum != last_seg) {
		last_seg = obj->segnum;
		lift_hint(obj->segnum);
	}
	lift = keyd_pressed[KEY_E] - keyd_pressed[KEY_Q];
	if (lift) {
		vy = i2f(lift);
		hold_y = obj->pos.y;
		hold_valid = 1;
	} else {
		fix floor_y = 0, ceil_y = 0;
		int has_floor = ray_y(obj, -RAY_LEN, &floor_y);
		int has_ceil = ray_y(obj, RAY_LEN, &ceil_y);

		floor_door_check(obj);
		fix st;

		if (step_height(obj, &move, &st)) {
			step_y = st;
			step_until = GameTime + F1_0;
		}
		if (step_until > GameTime && (move.x || move.z)) {
			// Lining up with an opening ahead: keep that height for a
			// moment after it's clear, so the ship gets through.
			target = step_y;
		} else if (has_floor) {
			// Flat play: the ship follows the floor wherever it goes, so it
			// drops through an opening below by itself.
			fix hover = HOVER;
			if (has_ceil && (ceil_y - floor_y) / 2 < hover)
				hover = (ceil_y - floor_y) / 2;
			target = floor_y + hover;
		} else {
			vms_vector c;
			compute_segment_center(&c, &Segments[obj->segnum]);
			target = c.y;
		}
		if (has_ceil && target > ceil_y - i2f(3))
			target = ceil_y - i2f(3);
		hold_y = target;
		hold_valid = 1;
		vy = fixdiv(target - obj->pos.y, i2f(4)) - obj->mtype.phys_info.velocity.y / 8;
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
		if (GameTime - last > F1_0 / 2 || getenv("D2D_DEBUG_EVERYFRAME")) {
			last = GameTime;
			fprintf(stderr, "td: seg=%d pos=%d,%d,%d vel=%d,%d,%d target_y=%d\n", obj->segnum,
				obj->pos.x >> 16, obj->pos.y >> 16, obj->pos.z >> 16,
				obj->mtype.phys_info.velocity.x >> 16, obj->mtype.phys_info.velocity.y >> 16,
				obj->mtype.phys_info.velocity.z >> 16, hold_y >> 16);
		}
	}
}

/* Vertical auto-aim. The view is flat, so the player can only aim left and
 * right; a robot hovering above or below the ship's height would never be
 * hit. When a robot (or the reactor) lies close to the aim line, tilt the
 * shot up or down so it reaches the robot's height. The left/right
 * direction is left exactly as aimed. */
#define AIM_CONE_COS	0x0e803	/* cos(25 deg): wide, like Doom's auto-aim */
#define AIM_RANGE		i2f(400)
#define AIM_HEIGHT		i2f(160)
#define AIM_SAME_COS	0x0ffa4	/* cos(3 deg): a shot along the ship's facing */
#define AIM_SAFE		i2f(40)	/* a tilted shot must fly this far clear */

void topdown_aim(object *obj, vms_vector *pos, int segnum, vms_vector *dir)
{
	vms_vector flat = *dir, face = obj->orient.fvec;
	fix best = AIM_CONE_COS, flat_len;
	int i, best_obj = -1;
	vms_vector best_to;

	if (!topdown_active() || obj != ConsoleObject)
		return;
	flat.y = 0;
	flat_len = vm_vec_normalize_quick(&flat);
	if (flat_len < F1_0 / 4)
		return;
	/* The target is picked along the ship's facing, so all the shots of a
	 * volley (spreadfire, quad lasers) go for the same robot. */
	face.y = 0;
	if (vm_vec_normalize_quick(&face) < F1_0 / 4)
		face = flat;

	for (i = 0; i <= Highest_object_index; i++) {
		object *t = &Objects[i];
		vms_vector to;
		fix d, dot;
		if (t->type != OBJ_ROBOT && t->type != OBJ_CNTRLCEN)
			continue;
		if (t->flags & (OF_SHOULD_BE_DEAD | OF_EXPLODING))
			continue;
		vm_vec_sub(&to, &t->pos, pos);
		if (labs(to.y) > AIM_HEIGHT)
			continue;
		to.y = 0;
		d = vm_vec_mag_quick(&to);
		if (d < F1_0 || d > AIM_RANGE)
			continue;
		dot = fixdiv(vm_vec_dot(&to, &face), d);
		if (dot <= best)
			continue;
		{	/* must be able to see it */
			fvi_query fq;
			fvi_info hit;
			fq.p0 = pos;
			fq.startseg = segnum;
			fq.p1 = &t->pos;
			fq.rad = 0;
			fq.thisobjnum = obj - Objects;
			fq.ignore_obj_list = NULL;
			fq.flags = FQ_TRANSWALL;
			if (find_vector_intersection(&fq, &hit) != HIT_NONE)
				continue;
		}
		best = dot;
		best_obj = i;
		vm_vec_sub(&best_to, &t->pos, pos);
	}
	if (best_obj < 0)
		return;

	{
		vms_vector h = best_to, aimed = *dir;
		fix hd, side;
		h.y = 0;
		hd = vm_vec_dot(&h, &flat);	/* distance along the aim line */
		if (hd < F1_0)
			return;
		/* How far to the side of the aim line it is. If the aim is on (or
		 * nearly on) the robot, shoot straight at it: the two wing guns
		 * fire parallel and could pass either side of a small robot. */
		side = labs(fixmul(h.x, flat.z) - fixmul(h.z, flat.x));
		/* (not a spread shot: that keeps its own heading, only tilted) */
		if (side < Objects[best_obj].size + i2f(6) && vm_vec_dot(&flat, &face) > AIM_SAME_COS) {
			*dir = best_to;
			vm_vec_normalize_quick(dir);
		} else {
			/* Same left/right direction, climbing or sinking to it. */
			dir->x = flat.x;
			dir->z = flat.z;
			dir->y = fixdiv(best_to.y, hd);
			vm_vec_normalize_quick(dir);
		}
		/* Never steeper than 45 degrees, and never into the floor or a wall
		 * just ahead: a missile would blow up next to the ship. Then the shot
		 * goes out level, as aimed. */
		if (labs(dir->y) > F1_0 * 7 / 10) {
			dir->y = dir->y > 0 ? F1_0 : -F1_0;
			dir->x = flat.x;
			dir->z = flat.z;
			vm_vec_normalize_quick(dir);
		}
		{
			vms_vector end;
			fvi_query fq;
			fvi_info hit;
			vm_vec_scale_add(&end, pos, dir, AIM_SAFE);
			fq.p0 = pos;
			fq.startseg = segnum;
			fq.p1 = &end;
			fq.rad = 0;
			fq.thisobjnum = obj - Objects;
			fq.ignore_obj_list = NULL;
			fq.flags = 0;
			if (find_vector_intersection(&fq, &hit) == HIT_WALL &&
				vm_vec_dist_quick(&hit.hit_pnt, pos) < vm_vec_mag_quick(&best_to)) {
				*dir = aimed;
				return;
			}
		}
		if (getenv("D2D_DEBUG_TOPDOWN"))
			fprintf(stderr, "td: aim at object %d, %d up, %d ahead\n", best_obj, best_to.y >> 16, hd >> 16);
	}
}

// Does this level segment have a marked opening going 'want' (1 up, 2 down)?
static int seg_mark_dir(int segnum, int want)
{
	int side;
	vms_vector c;
	for (side = 0; side < MAX_SIDES_PER_SEGMENT; side++)
		if (topdown_marker_dir(segnum, side, &c, NULL) == want)
			return 1;
	return 0;
}
