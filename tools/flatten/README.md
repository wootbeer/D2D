# d2dflat: level flattening proof of concept

Reads the levels out of a Descent 1 `DESCENT.HOG`, splits each one into 2D
layers for a fixed top-down camera, checks that it can still be finished,
and writes an HTML report with maps of every level.

## Run it

Needs Python 3.9+ and numpy. From this folder (`tools/flatten`):

```bash
pip install -r requirements.txt
```

```bash
python -m d2dflat C:\path\to\DESCENT.HOG -o out
```

Then open `out/index.html`. One level only: add `--level level01.rdl`.
The command exits non-zero if any level fails a check.

Game data is not included in this repo and must not be committed
(`.gitignore` blocks `*.HOG`, `*.PIG`, etc.).

## What it does

| Module | Job |
|---|---|
| `hog.py` | Read files out of a HOG archive |
| `level.py` | Parse compiled `.RDL` levels: vertices, segments, walls, triggers, objects, reactor links. Mirrors `GAMEMINE.C` / `GAMESAVE.C` from the original source |
| `flatten.py` | Split a level into layers for a camera axis (top-down, or side views for comparison) |
| `reach.py` | Key/door/trigger flood fill: start → keys → reactor → exit |
| `render.py` | SVG maps and the HTML report |

### Flattening

The level is not rebuilt. Every segment keeps its 3D shape; the flattener only
decides which layer each segment is drawn on.

1. **Lifts.** Segments joined through a side facing the camera (a floor or
   ceiling opening) are merged into one lift unit: a column of open air the
   player moves up and down in.
2. **Overlap.** Two units conflict if their footprints on screen overlap by
   more than 20% of the smaller segment.
3. **Layers.** Starting at the player start, units are grown into a layer,
   cheapest height change first, refusing anything that overlaps the layer.
   Refused units start new layers; small layers are then merged into any
   layer they don't overlap.

Every original connection survives as one of three 2D moves: a plain move
within a layer, a layer transition, or a lift. The report checks this for
every connection, and the route check confirms each level is finishable.

### Route check rules

- Doors check lock and keys on the side you approach from (a door locked on
  one side only is one-way). Force fields (`WALL_CLOSED`) block both ways.
- Blastable walls count as passable (shoot them).
- Keys lying in reached segments, or carried by reached robots, are picked up.
- Fly-through triggers with `TRIGGER_CONTROL_DOORS` open their linked walls.
- Reaching the reactor destroys it and opens the reactor-linked walls.
- Finishable = reactor destroyed and an exit trigger side reachable.
