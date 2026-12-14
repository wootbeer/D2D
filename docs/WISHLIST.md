# D2D wishlist

Ideas from playtesting that are scoped but not built yet. Sizes are rough:
S is an evening, M a few days, L a week or more.

## Camera

### Spin the level (tester item 15) — M

Turn the whole view around the ship, like a dial, instead of always having
world +Z at the top of the screen.

- `topdown_render_frame()` (engine/main/render.c) builds the view matrix
  with fixed axes; give it a heading angle (`Topdown_view_heading`) and
  rotate `m.rvec`/`m.uvec` about world Y.
- Movement must follow the screen: the left stick and `-screenmove` keys in
  `topdown_flying_controls()` (engine/main/topdown.c) map screen up/right to
  world +Z/+X. Rotate that mapping by the same angle. Mouse aiming already
  works from screen positions, so it needs nothing.
- Controls: two bindable actions (spin left / right) on keys and gamepad;
  maybe "auto" mode that slowly turns the view to the ship's heading.
- Risks: the E: UP markers, the HUD hint arrows and the automap's starting
  orientation all assume +Z is up; check each one.

### POV tilt slider, the "see-saw" (item 16) — M

The view is a narrow-angle perspective camera straight above the ship, so
walls near the top of the screen lean one way and near the bottom the
other. A slider would pitch the camera forwards or backwards.

- Add `Topdown_tilt` (-30..+30 degrees) and pitch the view matrix about the
  screen's X axis, moving the eye back along the tilt so the ship stays at
  the same place on screen.
- The cut plane (`GL_CLIP_PLANE0`) is horizontal in world space and stays
  that way, but which segments get drawn (`reach`, `TOPDOWN_DEPTH`) needs to
  grow on the side the camera looks towards.
- Screen-to-world for the mouse (`Topdown_ship_sx/sy`) still works, as it
  uses the projected ship position; aim direction needs the tilt removed.
- Slider in Video Options, saved in descent.cfg.

### Angled walls so their textures show (items 8 / S3) — L

From straight above, walls are edges: only floors show. The idea is to lean
wall faces away from the player a little so some of their texture is seen.

- Cheapest version: draw the walls of segments near the ship with their
  top edge pushed away from the ship (in a vertex program-like step in
  `render_segment()` for `Topdown_rendering`), by a few units scaled by the
  wall's height. GLES 1 has no shaders, so this means building the moved
  vertices on the CPU per frame for the visible walls.
- Floors must not move, and neighbouring segments share vertices, so the
  offset has to be per face, not per vertex: seams and gaps need care.
- A combined alternative is the tilt slider above: any tilt shows the walls
  on one side.
- Colour settings to go with it: wall brightness / saturation sliders
  (multiply the lighting colour in `g3_draw_tmap_ogles`).

## Map

### Descent 2-style markers (item 12) — M

Drop a numbered marker (up to 8) where the ship is, with a short message;
markers show on the automap and in the level.

- Data: `{ segnum, pos, text[40] }` x 8, cleared on new level, saved with
  the game (save file version bump, or a sidecar file).
- Input: a "drop marker" action (key and gamepad), then the in-game message
  prompt (multiplayer's message input can be reused) for the text.
- Draw: in the top-down view as a small glowing sprite plus number
  (td_glow_disk in render.c), and on the automap as a coloured cross with
  the number next to it (automap.c's edge list plus a text pass).
- Nice to have: the mine exit and the reactor as fixed markers.
