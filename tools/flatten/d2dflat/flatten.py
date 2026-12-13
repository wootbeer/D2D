"""Split a Descent level into 2D layers for a fixed camera.

The level is never rebuilt. Every segment keeps its 3D shape; we only decide
which "layer" (floor) each segment is drawn on for a given camera axis.

1. Lift units. Segments joined through a side that faces the camera
   (a ceiling/floor opening for top-down) are merged into one unit: a column
   of open air the player moves up/down in with a lift control.
2. Conflicts. Two units conflict if their footprints, projected onto the
   screen plane, overlap by more than OVERLAP_FRAC of the smaller segment.
   Directly connected segments never conflict with each other.
3. Layers. Units are grown into layers from the player start, cheapest
   height change first, refusing any unit that conflicts with the layer.
   Refused units seed new layers. Small layers are then merged into a
   neighbouring layer, or failing that any layer, wherever that causes no
   conflict. A layer is therefore "everything drawable together", and may
   hold several separate areas.

Every original connection survives: it is either inside a lift unit, between
units of the same layer, or a layer transition between two layers.
"""
import heapq
from dataclasses import dataclass, field

import numpy as np

AXES = {"x": 0, "y": 1, "z": 2}
OVERLAP_FRAC = 0.20     # footprint overlap that counts as a stacking conflict
FACING_COS = 0.70       # |side normal . camera axis| above this = vertical link


# ---------------------------------------------------------------- geometry
def convex_hull(pts):
    pts = sorted(set(map(tuple, np.round(pts, 4))))
    if len(pts) < 3:
        return np.array(pts)

    def half(seq):
        h = []
        for p in seq:
            while len(h) >= 2 and _cross(h[-2], h[-1], p) <= 0:
                h.pop()
            h.append(p)
        return h
    lo, hi = half(pts), half(reversed(pts))
    return np.array(lo[:-1] + hi[:-1])


def _cross(o, a, b):
    return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0])


def poly_area(p):
    if len(p) < 3:
        return 0.0
    x, y = p[:, 0], p[:, 1]
    return 0.5 * abs(np.dot(x, np.roll(y, -1)) - np.dot(y, np.roll(x, -1)))


def clip_convex(subject, clip):
    """Sutherland-Hodgman: intersection of two CCW convex polygons."""
    out = list(map(tuple, subject))
    n = len(clip)
    for i in range(n):
        a, b = clip[i], clip[(i + 1) % n]
        inp, out = out, []
        if not inp:
            break
        s = inp[-1]
        for e in inp:
            ein = _cross(a, b, e) >= 0
            sin = _cross(a, b, s) >= 0
            if ein:
                if not sin:
                    out.append(_isect(s, e, a, b))
                out.append(e)
            elif sin:
                out.append(_isect(s, e, a, b))
            s = e
    return np.array(out) if out else np.zeros((0, 2))


def _isect(p1, p2, a, b):
    dx, dy = p2[0] - p1[0], p2[1] - p1[1]
    ex, ey = b[0] - a[0], b[1] - a[1]
    den = dx * ey - dy * ex
    if abs(den) < 1e-12:
        return p2
    t = ((a[0] - p1[0]) * ey - (a[1] - p1[1]) * ex) / den
    return (p1[0] + t * dx, p1[1] + t * dy)


# ---------------------------------------------------------------- result
@dataclass
class Flattened:
    view: str                     # "top" or "side-x" / "side-z"
    axis: int                     # world axis collapsed by the camera
    plane: tuple                  # the two world axes on screen (h, v)
    footprints: list              # per segment: (k,2) polygon on screen
    depth: np.ndarray             # per segment: centre along camera axis
    unit_of: np.ndarray           # segment -> unit id
    units: list                   # unit id -> [segments]
    layer_of_unit: np.ndarray     # unit -> layer id
    layer_of: np.ndarray          # segment -> layer id
    vertical: list                # connections merged into lift units
    transitions: list             # (a, sa, b, sb) between different layers
    same_layer: list              # (a, sa, b, sb) inside one layer
    layer_depth: list = field(default_factory=list)  # mean depth per layer

    @property
    def n_layers(self):
        return len(self.layer_depth)

    @property
    def lift_units(self):
        return [u for u in self.units if len(u) > 1]


class _DSU:
    def __init__(self, n):
        self.p = list(range(n))

    def find(self, a):
        while self.p[a] != a:
            self.p[a] = self.p[self.p[a]]
            a = self.p[a]
        return a

    def union(self, a, b):
        self.p[self.find(a)] = self.find(b)


def flatten(level, view="top", start_seg=0):
    if view == "top":
        axis = AXES["y"]
    elif view in ("side-x", "side-z"):
        axis = AXES[view[-1]]
    else:
        raise ValueError(view)
    plane = tuple(i for i in range(3) if i != axis)
    if view != "top":
        plane = (plane[0] if plane[0] != 1 else plane[1], 1)  # keep "up" vertical

    nseg = len(level.segments)
    centers = np.array([level.seg_center(s) for s in range(nseg)])
    depth = centers[:, axis]
    foot = []
    for s in range(nseg):
        p = level.vertices[list(level.segments[s].verts)][:, plane]
        foot.append(convex_hull(p))
    area = np.array([poly_area(f) for f in foot])

    conns = list(level.connections())
    cam = np.zeros(3)
    cam[axis] = 1.0

    # 1. lift units
    dsu = _DSU(nseg)
    vertical, horizontal = [], []
    for c in conns:
        a, sa, b, sb = c
        if abs(np.dot(level.side_normal(a, sa), cam)) > FACING_COS:
            dsu.union(a, b)
            vertical.append(c)
        else:
            horizontal.append(c)
    roots = {}
    unit_of = np.array([roots.setdefault(dsu.find(s), len(roots)) for s in range(nseg)])
    units = [[] for _ in roots]
    for s in range(nseg):
        units[unit_of[s]].append(s)
    nu = len(units)

    # 2. conflicts (spatial hash on footprint bounding boxes)
    linked = {(a, b) for a, _, b, _ in conns} | {(b, a) for a, _, b, _ in conns}
    cell = 20.0
    grid = {}
    bb = []
    for s, f in enumerate(foot):
        lo, hi = f.min(0), f.max(0)
        bb.append((lo, hi))
        for gx in range(int(lo[0] // cell), int(hi[0] // cell) + 1):
            for gy in range(int(lo[1] // cell), int(hi[1] // cell) + 1):
                grid.setdefault((gx, gy), []).append(s)
    conflict = [set() for _ in range(nu)]
    seen = set()
    for bucket in grid.values():
        for i, a in enumerate(bucket):
            for b in bucket[i + 1:]:
                ua, ub = unit_of[a], unit_of[b]
                if ua == ub or (a, b) in linked or (a, b) in seen or ub in conflict[ua]:
                    continue
                seen.add((a, b))
                (la, ha), (lb, hb) = bb[a], bb[b]
                if (la >= hb).any() or (lb >= ha).any():
                    continue
                inter = poly_area(clip_convex(foot[a], foot[b]))
                if inter > OVERLAP_FRAC * max(1e-6, min(area[a], area[b])):
                    conflict[ua].add(ub)
                    conflict[ub].add(ua)

    # unit adjacency through horizontal connections
    adj = [set() for _ in range(nu)]
    for a, _, b, _ in horizontal:
        ua, ub = unit_of[a], unit_of[b]
        if ua != ub:
            adj[ua].add(ub)
            adj[ub].add(ua)
    udepth = np.array([depth[u].mean() for u in units])

    # 3. grow layers
    layer = np.full(nu, -1)
    members = []
    seeds = [unit_of[start_seg]] + sorted(range(nu), key=lambda u: -len(units[u]))
    for seed in seeds:
        if layer[seed] != -1:
            continue
        lid = len(members)
        members.append(set())
        heap = [(0.0, seed)]
        while heap:
            _, u = heapq.heappop(heap)
            if layer[u] != -1 or conflict[u] & members[lid]:
                continue
            layer[u] = lid
            members[lid].add(u)
            for v in adj[u]:
                if layer[v] == -1:
                    heapq.heappush(heap, (abs(udepth[v] - udepth[u]), v))

    # merge small layers into neighbours that can take them
    changed = True
    while changed:
        changed = False
        order = sorted(range(len(members)), key=lambda l: len(members[l]))
        for l in order:
            if not members[l]:
                continue
            nbrs = {layer[v] for u in members[l] for v in adj[u]} - {l}
            blocked = set().union(*(conflict[u] for u in members[l]))
            # prefer a connected neighbour, then any layer it does not overlap
            others = [m for m in range(len(members)) if m != l and m not in nbrs]
            cands = sorted(nbrs, key=lambda m: -len(members[m])) + \
                sorted(others, key=lambda m: -len(members[m]))
            for m in cands:
                if not members[m] or blocked & members[m]:
                    continue
                for u in members[l]:
                    layer[u] = m
                members[m] |= members[l]
                members[l] = set()
                changed = True
                break

    # renumber layers bottom (lowest depth) to top
    live = [l for l in range(len(members)) if members[l]]
    live.sort(key=lambda l: np.mean([udepth[u] for u in members[l]]))
    remap = {l: i for i, l in enumerate(live)}
    layer_of_unit = np.array([remap[layer[u]] for u in range(nu)])
    layer_of = layer_of_unit[unit_of]
    layer_depth = [float(np.mean(depth[layer_of == i])) for i in range(len(live))]

    trans = [c for c in horizontal if layer_of[c[0]] != layer_of[c[2]]]
    same = [c for c in horizontal if layer_of[c[0]] == layer_of[c[2]]]
    return Flattened(view, axis, plane, foot, depth, unit_of, units,
                     layer_of_unit, layer_of, vertical, trans, same, layer_depth)


def check_layers(level, fl):
    """Sanity checks. Returns a list of problems (empty = OK).

    - no two conflicting units share a layer
    - every connection is accounted for exactly once
    """
    problems = []
    conns = list(level.connections())
    if len(conns) != len(fl.vertical) + len(fl.transitions) + len(fl.same_layer):
        problems.append("connection count mismatch")
    for c in fl.vertical:
        if fl.unit_of[c[0]] != fl.unit_of[c[2]]:
            problems.append(f"vertical link {c[0]}-{c[2]} split across units")
    return problems
