"""Parser for Descent 1 compiled levels (.RDL / .SDL).

Follows load_level / load_mine_data_compiled_new / load_game_data / read_object
in the original source (MAIN/GAMESAVE.C, MAIN/GAMEMINE.C). Only the data the
flattener needs is kept: geometry, connections, walls, triggers, objects.
"""
import struct
from dataclasses import dataclass, field

import numpy as np

# Side_to_verts from MAIN/MGLOBAL.C (left, top, right, bottom, back, front)
SIDE_VERTS = ((7, 6, 2, 3), (0, 4, 7, 3), (0, 1, 5, 4),
              (2, 6, 5, 1), (4, 5, 6, 7), (3, 2, 1, 0))
SIDE_NAMES = ("left", "top", "right", "bottom", "back", "front")

# Wall types (WALL.H)
WALL_NORMAL, WALL_BLASTABLE, WALL_DOOR, WALL_ILLUSION, WALL_OPEN, WALL_CLOSED = range(6)
WALL_DOOR_LOCKED = 8
KEY_BLUE, KEY_RED, KEY_GOLD = 2, 4, 8

# Trigger flags (SWITCH.H)
TRIGGER_CONTROL_DOORS = 1
TRIGGER_EXIT = 8
TRIGGER_MATCEN = 64
TRIGGER_ILLUSION_OFF = 128
TRIGGER_SECRET_EXIT = 256
MAX_WALLS_PER_LINK = 10

# Object types / ids (OBJECT.H, POWERUP.H)
OBJ_ROBOT, OBJ_HOSTAGE, OBJ_PLAYER, OBJ_POWERUP, OBJ_CNTRLCEN = 2, 3, 4, 7, 9
POW_KEY = {4: KEY_BLUE, 5: KEY_RED, 6: KEY_GOLD}

# Segment specials (FUELCEN.H)
SEG_FUELCEN, SEG_REPAIRCEN, SEG_CONTROLCEN, SEG_ROBOTMAKER = 1, 2, 3, 4


@dataclass
class Segment:
    children: list          # 6 ints, -1 = solid
    verts: tuple            # 8 vertex indices
    special: int
    walls: list             # 6 ints, -1 = none


@dataclass
class Wall:
    segnum: int
    sidenum: int
    linked: int
    type: int
    flags: int
    trigger: int
    keys: int


@dataclass
class Trigger:
    type: int
    flags: int
    links: list             # [(seg, side)]


@dataclass
class Obj:
    type: int
    id: int
    segnum: int
    pos: tuple
    contains_type: int
    contains_id: int
    contains_count: int


@dataclass
class Level:
    name: str
    vertices: np.ndarray            # (N,3) float, Descent units
    segments: list
    walls: list = field(default_factory=list)
    triggers: list = field(default_factory=list)
    objects: list = field(default_factory=list)
    reactor_links: list = field(default_factory=list)   # [(seg, side)] opened by reactor

    def seg_center(self, s):
        return self.vertices[list(self.segments[s].verts)].mean(0)

    def side_points(self, s, side):
        seg = self.segments[s]
        return self.vertices[[seg.verts[i] for i in SIDE_VERTS[side]]]

    def side_normal(self, s, side):
        """Unit normal of a side pointing out of segment s."""
        p = self.side_points(s, side)
        n = np.cross(p[2] - p[0], p[3] - p[1])
        n /= np.linalg.norm(n) or 1.0
        c = p.mean(0) - self.seg_center(s)
        return n if np.dot(n, c) >= 0 else -n

    def connections(self):
        """Yield (a, side_a, b, side_b) once per open connection (a < b)."""
        for a, seg in enumerate(self.segments):
            for sa, b in enumerate(seg.children):
                if b > a:
                    sb = self.segments[b].children.index(a)
                    yield a, sa, b, sb


class _R:
    def __init__(self, b, o=0):
        self.b, self.o = b, o

    def u(self, fmt):
        v = struct.unpack_from("<" + fmt, self.b, self.o)
        self.o += struct.calcsize("<" + fmt)
        return v if len(v) > 1 else v[0]

    def skip(self, n):
        self.o += n


def _read_mine(r):
    version = r.u("B")
    nv, ns = r.u("HH")
    verts = np.frombuffer(r.b, dtype="<i4", count=nv * 3, offset=r.o).reshape(-1, 3) / 65536.0
    r.skip(12 * nv)
    segs = []
    for _ in range(ns):
        mask = r.u("B")
        ch = [r.u("h") if mask & (1 << i) else -1 for i in range(6)]
        vs = r.u("8h")
        special = 0
        if mask & 64:
            special = r.u("B")
            r.skip(3)                       # matcen_num, value
        r.skip(2)                           # static_light
        wmask = r.u("B")
        walls = []
        for i in range(6):
            w = r.u("B") if wmask & (1 << i) else 255
            walls.append(-1 if w == 255 else w)
        for i in range(6):
            if ch[i] == -1 or walls[i] != -1:
                t = r.u("H")
                if t & 0x8000:
                    r.skip(2)
                r.skip(24)                  # 4 uvls
        segs.append(Segment(ch, vs, special, walls))
    return verts, segs


def _read_object(r, version):
    typ, oid, ctrl, move, rend, _flags = r.u("6B")
    segnum = r.u("h")
    pos = tuple(v / 65536.0 for v in r.u("3i"))
    r.skip(36 + 4 + 4 + 12)                 # orient, size, shields, last_pos
    ct, cid, cc = r.u("3B")
    if move == 1:                           # MT_PHYSICS
        r.skip(12 + 12 + 4 + 4 + 4 + 12 + 12 + 2 + 2)
    elif move == 3:                         # MT_SPINNING
        r.skip(12)
    if ctrl == 1:                           # CT_AI
        r.skip(1 + 11 + 2 * 6)
    elif ctrl == 2:                         # CT_EXPLOSION
        r.skip(4 + 4 + 2)
    elif ctrl == 9:                         # CT_WEAPON
        r.skip(2 + 2 + 4)
    elif ctrl == 14:                        # CT_LIGHT
        r.skip(4)
    elif ctrl == 13 and version >= 25:      # CT_POWERUP
        r.skip(4)
    if rend in (1, 6):                      # RT_POLYOBJ / RT_MORPH
        r.skip(4 + 10 * 6 + 4 + 4)
    elif rend in (2, 4, 5, 7):              # vclip types
        r.skip(4 + 4 + 1)
    return Obj(typ, oid, segnum, pos, ct, cid, cc)


def _read_game(b, start, segs):
    r = _R(b, start)
    sig, version, _size = r.u("HHi")
    r.skip(15)                              # mine_filename
    fi = r.u("i" * 25)
    (_lvl, _po, _ps, obj_off, obj_n, _os, wall_off, wall_n, wall_sz,
     _do, _dn, _ds, trig_off, trig_n, _ts, _lo, _ln, _ls,
     ctl_off, ctl_n, _cs, _mo, _mn, _ms, *_rest) = fi + (0,)

    objects, walls, triggers, reactor = [], [], [], []
    if obj_off > -1:
        r.o = obj_off
        objects = [_read_object(r, version) for _ in range(obj_n)]
    if wall_off > -1 and version >= 20:
        for i in range(wall_n):
            r.o = wall_off + i * wall_sz
            seg, side, _hps, linked = r.u("iiii")
            typ, flags, _state, trig, _clip, keys = r.u("BBBbbB")
            walls.append(Wall(seg, side, linked, typ, flags, trig, keys))
    if trig_off > -1:
        r.o = trig_off
        for _ in range(trig_n):
            typ, flags = r.u("Bh")
            r.skip(4 + 4 + 1)               # value, time, link_num
            n = r.u("h")
            sg = r.u("10h")
            sd = r.u("10h")
            triggers.append(Trigger(typ, flags, list(zip(sg, sd))[:max(n, 0)]))
    if ctl_off > -1 and ctl_n > 0:
        r.o = ctl_off
        n = r.u("h")
        sg = r.u("10h")
        sd = r.u("10h")
        reactor = list(zip(sg, sd))[:max(n, 0)]
    return objects, walls, triggers, reactor


def parse_level(name, b):
    sig, _ver, mine_off, game_off = struct.unpack_from("<4sIII", b, 0)
    if sig != b"LVLP":
        raise ValueError(f"{name}: not a Descent level (sig {sig!r})")
    verts, segs = _read_mine(_R(b, mine_off))
    objects, walls, triggers, reactor = _read_game(b, game_off, segs)
    return Level(name, verts, segs, walls, triggers, objects, reactor)
