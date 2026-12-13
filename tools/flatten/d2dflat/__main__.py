"""python -m d2dflat DESCENT.HOG [-o OUTDIR] [--level level01.rdl ...]

Parses every level in a Descent 1 HOG, flattens it for a top-down camera
(and both side views for comparison), checks it can still be finished, and
writes an HTML report to OUTDIR/index.html. Exits non-zero if any level
fails a check.
"""
import argparse
import os
import sys

import numpy as np

from .flatten import check_layers, flatten
from .hog import level_names, read_hog
from .level import parse_level
from .reach import check_flattened, flood
from .render import index_page, level_page, svg_level


def main(argv=None):
    ap = argparse.ArgumentParser(prog="d2dflat", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("hog", help="path to DESCENT.HOG")
    ap.add_argument("-o", "--out", default="out", help="output folder (default: out)")
    ap.add_argument("--level", action="append", help="only these levels (e.g. level01.rdl)")
    args = ap.parse_args(argv)

    files = read_hog(args.hog)
    names = level_names(files)
    if args.level:
        want = {n.lower() for n in args.level}
        names = [n for n in names if n in want]
    os.makedirs(args.out, exist_ok=True)

    rows, failures = [], []
    links = " &middot; ".join(f'<a href="{n[:-4]}.html">{n[:-4]}</a>' for n in names)
    nav = f'<p><a href="index.html">&larr; all levels</a> &middot; {links}</p>'
    print(f"{'level':12} {'segs':>5} {'finish':>6} {'reach':>6} {'top L/T':>8} {'side L/T':>9}")
    for n in names:
        level = parse_level(n, files[n])
        reach = flood(level)
        views = {v: flatten(level, v, reach.start) for v in ("top", "side-x", "side-z")}
        for v, fl in views.items():
            for p in check_layers(level, fl):
                failures.append(f"{n} {v}: {p}")
            _, missing = check_flattened(level, fl)
            if missing:
                failures.append(f"{n} {v}: {len(missing)} connections have no 2D move")
        if not reach.finishable:
            failures.append(f"{n}: not finishable from the player start")

        top = views["top"]
        side = min((views[v] for v in ("side-x", "side-z")), key=lambda f: len(f.transitions))
        page = f"{n[:-4]}.html"
        with open(os.path.join(args.out, page), "w", encoding="utf-8") as f:
            f.write(level_page(level, views, reach, nav))
        r = dict(name=n[:-4], file=page, segs=len(level.segments), finishable=reach.finishable,
                 reach=len(reach.reached) / len(level.segments), top_layers=top.n_layers,
                 top_trans=len(top.transitions), lifts=len(top.lift_units),
                 side_layers=side.n_layers, side_trans=len(side.transitions),
                 thumb=svg_level(level, top, reach, 300))
        rows.append(r)
        print(f"{r['name']:12} {r['segs']:5d} {'yes' if r['finishable'] else 'NO':>6} "
              f"{r['reach']:6.0%} {r['top_layers']:3d}/{r['top_trans']:<4d} "
              f"{r['side_layers']:3d}/{r['side_trans']:<4d}")

    with open(os.path.join(args.out, "index.html"), "w", encoding="utf-8") as f:
        f.write(index_page(rows))
    t = np.array([[r["top_layers"], r["top_trans"], r["side_layers"], r["side_trans"]] for r in rows])
    print(f"\n{len(rows)} levels, {sum(r['finishable'] for r in rows)} finishable. "
          f"Median top-down: {np.median(t[:,0]):.0f} layers, {np.median(t[:,1]):.0f} transitions; "
          f"best side view: {np.median(t[:,2]):.0f} layers, {np.median(t[:,3]):.0f} transitions.")
    print(f"Report: {os.path.join(args.out, 'index.html')}")
    for fmsg in failures:
        print("FAIL", fmsg, file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
