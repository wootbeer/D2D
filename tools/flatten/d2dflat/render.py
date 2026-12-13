"""SVG / HTML report: what each flattened level looks like, layer by layer."""
import html

import numpy as np

from .flatten import convex_hull
from .level import (KEY_BLUE, KEY_GOLD, KEY_RED, OBJ_CNTRLCEN, OBJ_POWERUP,
                    POW_KEY, WALL_BLASTABLE, WALL_CLOSED, WALL_DOOR,
                    WALL_DOOR_LOCKED, WALL_ILLUSION)

LAYER_COLORS = ["#4e79a7", "#f28e2b", "#59a14f", "#e15759", "#b07aa1",
                "#76b7b2", "#edc948", "#ff9da7", "#9c755f", "#bab0ac",
                "#2f6690", "#c0392b", "#16a085", "#8e44ad", "#d35400"]
KEY_COLORS = {KEY_BLUE: "#3b82f6", KEY_RED: "#ef4444", KEY_GOLD: "#eab308"}
BG = "#14161a"


def _color(i):
    return LAYER_COLORS[i % len(LAYER_COLORS)]


class _Frame:
    """Maps world plane coords to SVG pixels (screen y grows downward)."""

    def __init__(self, fl, width):
        pts = np.vstack([f for f in fl.footprints if len(f)])
        self.lo, hi = pts.min(0), pts.max(0)
        span = np.maximum(hi - self.lo, 1)
        self.pad = 12
        self.s = (width - 2 * self.pad) / span[0]
        self.w = width
        self.h = span[1] * self.s + 2 * self.pad
        self.hi = hi

    def xy(self, p):
        return (self.pad + (p[0] - self.lo[0]) * self.s,
                self.pad + (self.hi[1] - p[1]) * self.s)

    def poly(self, pts):
        return " ".join("%.1f,%.1f" % self.xy(p) for p in pts)


def _side_line(level, fl, fr, seg, side):
    p = level.side_points(seg, side)[:, fl.plane]
    # longest projected extent of the side: draw as a line between extremes
    d = ((p[:, None] - p[None]) ** 2).sum(-1)
    i, j = np.unravel_index(d.argmax(), d.shape)
    (x1, y1), (x2, y2) = fr.xy(p[i]), fr.xy(p[j])
    return x1, y1, x2, y2


def _wall_style(level, w):
    wall = level.walls[w]
    if wall.type == WALL_DOOR:
        need = wall.keys & (KEY_BLUE | KEY_RED | KEY_GOLD)
        color = next((c for k, c in KEY_COLORS.items() if need & k), "#d1d5db")
        dash = "3,2" if wall.flags & WALL_DOOR_LOCKED else ""
        return color, 2.5, dash
    if wall.type == WALL_BLASTABLE:
        return "#a3e635", 2, "1,2"
    if wall.type == WALL_CLOSED:
        return "#22d3ee", 2, "4,2"
    if wall.type == WALL_ILLUSION:
        return "#e879f9", 1.5, "1,3"
    return None


def svg_level(level, fl, reach, width=720, focus=None, title=""):
    """Render a flattened level.

    focus=None draws every layer, bottom to top, each in its own colour.
    focus=k draws what the camera shows on layer k: that layer in colour,
    layers below it dimmed, layers above it hidden.
    """
    fr = _Frame(fl, width)
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{fr.h:.0f}" '
           f'viewBox="0 0 {width} {fr.h:.0f}" style="background:{BG}">']
    if title:
        out.append(f'<title>{html.escape(title)}</title>')

    order = sorted(range(len(fl.footprints)), key=lambda s: (fl.layer_of[s], fl.depth[s]))
    for s in order:
        lay = fl.layer_of[s]
        if focus is None:
            fill, op, stroke = _color(lay), 0.55, "#0b0c0e"
        elif lay == focus:
            fill, op, stroke = _color(lay), 0.85, "#0b0c0e"
        elif lay < focus:
            fill, op, stroke = "#3a3f47", 0.55, "#2a2e34"
        else:
            continue
        cls = "" if s in reach.reached else ' stroke-dasharray="2,2"'
        out.append(f'<polygon points="{fr.poly(fl.footprints[s])}" fill="{fill}" '
                   f'fill-opacity="{op}" stroke="{stroke}" stroke-width="0.6"{cls}/>')

    def visible(seg):
        return focus is None or fl.layer_of[seg] == focus

    # lift units: outline each multi-segment column
    for unit in fl.lift_units:
        if not any(visible(s) for s in unit):
            continue
        pts = np.vstack([fl.footprints[s] for s in unit])
        hull = convex_hull(pts)
        out.append(f'<polygon points="{fr.poly(hull)}" fill="none" stroke="#ffffff" '
                   f'stroke-width="1.2" stroke-dasharray="4,3" opacity="0.8"/>')

    # walls (doors etc.)
    for w, wall in enumerate(level.walls):
        if not (0 <= wall.segnum < len(level.segments)) or not visible(wall.segnum):
            continue
        st = _wall_style(level, w)
        if not st:
            continue
        x1, y1, x2, y2 = _side_line(level, fl, fr, wall.segnum, wall.sidenum)
        c, sw, dash = st
        da = f' stroke-dasharray="{dash}"' if dash else ""
        out.append(f'<line x1="{x1:.1f}" y1="{y1:.1f}" x2="{x2:.1f}" y2="{y2:.1f}" '
                   f'stroke="{c}" stroke-width="{sw}"{da}/>')

    # layer transitions
    for a, sa, b, sb in fl.transitions:
        if not (visible(a) or visible(b)):
            continue
        p = level.side_points(a, sa).mean(0)[list(fl.plane)]
        x, y = fr.xy(p)
        out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="2.2" fill="#ff8c00" stroke="#000" stroke-width="0.5"/>')

    # markers
    def marker(seg, pos, label, color, shape="circle"):
        if not visible(seg):
            return
        x, y = fr.xy(np.asarray(pos)[list(fl.plane)])
        if shape == "diamond":
            out.append(f'<polygon points="{x},{y-7} {x+7},{y} {x},{y+7} {x-7},{y}" fill="{color}" stroke="#000"/>')
        else:
            out.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="7" fill="{color}" stroke="#000"/>')
        out.append(f'<text x="{x:.1f}" y="{y+3.5:.1f}" font-size="9" font-family="sans-serif" '
                   f'font-weight="bold" text-anchor="middle" fill="#000">{label}</text>')

    start = reach.start
    marker(start, level.seg_center(start), "S", "#4ade80")
    for o in level.objects:
        if o.type == OBJ_CNTRLCEN:
            marker(o.segnum, o.pos, "R", "#f87171")
        elif o.type == OBJ_POWERUP and o.id in POW_KEY:
            marker(o.segnum, o.pos, "K", KEY_COLORS[POW_KEY[o.id]], "diamond")
    for seg, side in reach.exit_sides:
        marker(seg, level.side_points(seg, side).mean(0), "E", "#ffffff")
    out.append("</svg>")
    return "\n".join(out)


LEGEND = """
<div class="legend">
<span><i style="background:#4e79a7"></i>layer colour</span>
<span><i style="border:1.5px dashed #fff;background:none"></i>lift (vertical shaft / tall room)</span>
<span><b style="background:#ff8c00;border-radius:50%"></b>layer transition</span>
<span><u style="border-color:#d1d5db"></u>door</span>
<span><u style="border-color:#3b82f6"></u>blue door</span>
<span><u style="border-color:#ef4444"></u>red door</span>
<span><u style="border-color:#eab308"></u>gold door</span>
<span><u style="border-color:#d1d5db;border-top-style:dashed"></u>locked (opened by trigger / reactor)</span>
<span><u style="border-color:#22d3ee;border-top-style:dashed"></u>force field</span>
<span><u style="border-color:#a3e635;border-top-style:dotted"></u>blastable</span>
<span>S start &nbsp; R reactor &nbsp; K key &nbsp; E exit</span>
</div>"""

CSS = """
body{background:#0d0f12;color:#e5e7eb;font:14px/1.45 system-ui,sans-serif;margin:24px;max-width:1500px}
a{color:#93c5fd} h1,h2,h3{font-weight:600} h2{margin-top:32px}
table{border-collapse:collapse;margin:12px 0} td,th{padding:4px 10px;border-bottom:1px solid #262a31;text-align:right}
th{color:#9ca3af;font-weight:500} td:first-child,th:first-child{text-align:left}
.ok{color:#4ade80}.bad{color:#f87171}
.grid{display:flex;flex-wrap:wrap;gap:14px}.grid figure{margin:0}
figcaption{color:#9ca3af;font-size:12px;margin:4px 0}
.legend{display:flex;flex-wrap:wrap;gap:6px 16px;font-size:12px;color:#cbd5e1;margin:10px 0}
.legend i,.legend b{display:inline-block;width:12px;height:12px;margin-right:5px;vertical-align:-2px}
.legend u{display:inline-block;width:18px;border-top:3px solid;margin-right:5px;vertical-align:3px}
.note{color:#9ca3af;max-width:900px}
ol{color:#cbd5e1}
"""


def level_page(level, views, reach, nav):
    """views: {view_name: Flattened}; first is the primary (top-down)."""
    top = views["top"]
    side_name = min((v for v in views if v != "top"), key=lambda v: len(views[v].transitions))
    side = views[side_name]
    n = len(level.segments)

    h = [f"<!doctype html><meta charset=utf-8><title>{level.name}</title><style>{CSS}</style>",
         nav, f"<h1>{level.name}</h1>"]
    status = '<span class="ok">finishable</span>' if reach.finishable else '<span class="bad">NOT finishable</span>'
    h.append(f"<p>{n} segments &middot; {status} &middot; reachable {len(reach.reached)}/{n} segments</p>")
    h.append("<table><tr><th>view</th><th>layers</th><th>layer transitions</th><th>lifts</th>"
             "<th>largest layer</th></tr>")
    for name, fl in views.items():
        big = np.bincount(fl.layer_of).max() / n
        h.append(f"<tr><td>{name}</td><td>{fl.n_layers}</td><td>{len(fl.transitions)}</td>"
                 f"<td>{len(fl.lift_units)}</td><td>{big:.0%}</td></tr>")
    h.append("</table>")
    h.append(LEGEND)

    h.append("<h2>Top-down: all layers</h2>")
    h.append(svg_level(level, top, reach, 900, None, level.name))
    h.append("<h2>Top-down: what the camera shows on each layer</h2>"
             "<p class=note>The current layer in colour, layers below it dimmed, "
             "layers above it cut away.</p><div class=grid>")
    for k in range(top.n_layers):
        cnt = int((top.layer_of == k).sum())
        h.append(f"<figure><figcaption>layer {k} &middot; {cnt} segments</figcaption>"
                 f"{svg_level(level, top, reach, 440, k)}</figure>")
    h.append("</div>")

    h.append(f"<h2>Side view for comparison ({side_name})</h2>")
    h.append(svg_level(level, side, reach, 900, None))

    h.append("<h2>Route check</h2><ol>")
    h += [f"<li>{html.escape(s)}</li>" for s in reach.steps]
    h.append("</ol>")
    return "\n".join(h)


def index_page(rows):
    h = [f"<!doctype html><meta charset=utf-8><title>D2D flattening report</title><style>{CSS}</style>",
         "<h1>D2D: Descent 1 levels flattened to 2D</h1>",
         "<p class=note>Each level is split into layers that can be drawn by a fixed camera without "
         "overlapping. Every original connection is kept: it is a plain move within a layer, a "
         "layer transition, or a lift (vertical shaft). The route check plays each level as a "
         "key/door/trigger puzzle from the player start to the reactor and the exit.</p>",
         "<table><tr><th>level</th><th>segments</th><th>finishable</th><th>reachable</th>"
         "<th>top layers</th><th>top transitions</th><th>lifts</th>"
         "<th>side layers</th><th>side transitions</th></tr>"]
    for r in rows:
        ok = '<span class="ok">yes</span>' if r["finishable"] else '<span class="bad">NO</span>'
        h.append(f'<tr><td><a href="{r["file"]}">{r["name"]}</a></td><td>{r["segs"]}</td><td>{ok}</td>'
                 f'<td>{r["reach"]:.0%}</td><td>{r["top_layers"]}</td><td>{r["top_trans"]}</td>'
                 f'<td>{r["lifts"]}</td><td>{r["side_layers"]}</td><td>{r["side_trans"]}</td></tr>')
    h.append("</table><h2>Thumbnails (top-down, all layers)</h2><div class=grid>")
    for r in rows:
        h.append(f'<figure><figcaption><a href="{r["file"]}">{r["name"]}</a></figcaption>{r["thumb"]}</figure>')
    h.append("</div>")
    return "\n".join(h)
