"""Can a level still be finished? A key/door/trigger flood fill.

Walks the segment graph from the player start, treating each connection as
passable or not from its walls, and repeats until nothing new
opens up:
  - keys lying in, or carried by robots in, reached segments are collected
  - fly-through triggers on reached, passable sides open their linked walls
  - reaching the reactor segment destroys it and opens the reactor links
The level is finishable if the reactor is destroyed and an exit trigger
side is then reachable.

Flattening only re-labels connections (same layer / layer transition / lift)
and never removes one, so this result holds for the 2D version as long as
every connection kind is crossable in 2D. check_flattened() verifies that.
"""
from dataclasses import dataclass, field

from .level import (KEY_BLUE, KEY_GOLD, KEY_RED, OBJ_CNTRLCEN, OBJ_PLAYER,
                    OBJ_POWERUP, OBJ_ROBOT, POW_KEY, TRIGGER_CONTROL_DOORS,
                    TRIGGER_EXIT, TRIGGER_SECRET_EXIT, WALL_BLASTABLE,
                    WALL_CLOSED, WALL_DOOR, WALL_DOOR_LOCKED)

KEY_NAMES = {KEY_BLUE: "blue", KEY_RED: "red", KEY_GOLD: "gold"}


@dataclass
class ReachResult:
    start: int
    reached: set
    keys: int
    reactor_seg: int
    reactor_killed: bool
    exit_sides: list            # [(seg, side)]
    exit_reached: bool
    secret_exit_reached: bool
    steps: list = field(default_factory=list)   # human-readable progress log

    @property
    def finishable(self):
        return self.reactor_killed and self.exit_reached


def player_start(level):
    for o in level.objects:
        if o.type == OBJ_PLAYER and o.id == 0:
            return o.segnum
    return next(o.segnum for o in level.objects if o.type == OBJ_PLAYER)


def _wall_open(level, w, keys, opened):
    if w == -1:
        return True
    wall = level.walls[w]
    if w in opened:
        return True
    if wall.type == WALL_CLOSED:
        return False
    if wall.type == WALL_DOOR:
        if wall.flags & WALL_DOOR_LOCKED:
            return False
        need = wall.keys & (KEY_BLUE | KEY_RED | KEY_GOLD)
        return (need & keys) == need
    return True     # normal, blastable (shoot it), illusion, open


def flood(level):
    start = player_start(level)
    reactor_seg = next((o.segnum for o in level.objects if o.type == OBJ_CNTRLCEN), -1)
    exit_sides, secret_sides = [], []
    for w in level.walls:
        if 0 <= w.trigger < len(level.triggers):
            t = level.triggers[w.trigger]
            if t.flags & TRIGGER_EXIT:
                exit_sides.append((w.segnum, w.sidenum))
            if t.flags & TRIGGER_SECRET_EXIT:
                secret_sides.append((w.segnum, w.sidenum))

    seg_items = {}
    for o in level.objects:
        k = 0
        if o.type == OBJ_POWERUP:
            k = POW_KEY.get(o.id, 0)
        elif o.type == OBJ_ROBOT and o.contains_type == OBJ_POWERUP and o.contains_count:
            k = POW_KEY.get(o.contains_id, 0)
        if k:
            seg_items[o.segnum] = seg_items.get(o.segnum, 0) | k

    wall_at = {(w.segnum, w.sidenum): i for i, w in enumerate(level.walls)}

    def toggle(links, opened):
        for seg, side in links:
            if not (0 <= seg < len(level.segments)):
                continue
            for s, sd in ((seg, side), _other_side(level, seg, side)):
                w = wall_at.get((s, sd))
                if w is not None and level.walls[w].type in (WALL_DOOR, WALL_BLASTABLE):
                    opened.add(w)

    keys, opened, fired = 0, set(), set()
    reactor_killed = False
    steps = []
    while True:
        reached, frontier = {start}, [start]
        crossed = []
        while frontier:
            s = frontier.pop()
            seg = level.segments[s]
            for side, c in enumerate(seg.children):
                if c < 0:
                    continue
                cs = level.segments[c].children.index(s)
                # Descent checks lock and keys on the side you approach from
                # (a door locked on one side only is a one-way door); the far
                # side only blocks if it is solid (e.g. a force field).
                far = level.segments[c].walls[cs]
                if not _wall_open(level, seg.walls[side], keys, opened):
                    continue
                if far != -1 and far not in opened and level.walls[far].type == WALL_CLOSED:
                    continue
                crossed.append((s, side))
                if c not in reached:
                    reached.add(c)
                    frontier.append(c)
        progress = False
        for s in reached:
            k = seg_items.get(s, 0)
            if k & ~keys:
                steps.append("pick up " + "+".join(KEY_NAMES[b] for b in KEY_NAMES if k & ~keys & b) + f" key (seg {s})")
                keys |= k
                progress = True
        for s, side in crossed:
            w = level.segments[s].walls[side]
            if w == -1 or w in fired:
                continue
            t = level.walls[w].trigger
            if 0 <= t < len(level.triggers) and level.triggers[t].flags & TRIGGER_CONTROL_DOORS:
                fired.add(w)
                toggle(level.triggers[t].links, opened)
                steps.append(f"fly through trigger {t} (seg {s}) -> opens {len(level.triggers[t].links)} wall(s)")
                progress = True
        if not reactor_killed and reactor_seg in reached:
            reactor_killed = True
            toggle(level.reactor_links, opened)
            steps.append(f"destroy reactor (seg {reactor_seg}) -> opens {len(level.reactor_links)} wall(s)")
            progress = True
        if not progress:
            break

    exit_ok = reactor_killed and any(s in reached for s, _ in exit_sides)
    if exit_ok:
        steps.append("reach exit")
    secret_ok = any(s in reached for s, _ in secret_sides)
    return ReachResult(start, reached, keys, reactor_seg, reactor_killed,
                       exit_sides, exit_ok, secret_ok, steps)


def _other_side(level, seg, side):
    c = level.segments[seg].children[side]
    if c < 0:
        return (seg, side)
    return (c, level.segments[c].children.index(seg))


def check_flattened(level, fl):
    """Every connection must map to a 2D move: walk, layer change or lift."""
    kinds = {}
    for c in fl.same_layer:
        kinds[(c[0], c[2])] = "walk"
    for c in fl.transitions:
        kinds[(c[0], c[2])] = "layer change"
    for c in fl.vertical:
        kinds[(c[0], c[2])] = "lift"
    missing = [(a, b) for a, _, b, _ in level.connections() if (a, b) not in kinds]
    return kinds, missing
