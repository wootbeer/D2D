# D2D: Descent as a 2D top-down game: plan

## Goal

Play the original Descent 1 levels as a 2D top-down shooter on PC, with
every level still finishable. The player's ship is visible from above.

## Approach: keep the 3D level, make the camera and controls 2D

We do not redraw the levels. Descent's own 3D level, collision and robot AI
stay; what changes is the camera and the movement.

- **Camera:** fixed overhead camera following the ship. Ceilings and floors
  above the player are cut away; floors below show dimmed through gaps.
- **Movement:** the player steers in 2D. Height follows the centre of the
  segment they are in, so ramps just work.
- **Lifts:** vertical shafts and tall rooms are lift units. The player moves
  up and down in them with a lift control; exits at different heights lead to
  different layers.
- **Robots:** same height rule. Descent's AI already paths over the segment
  graph.
- **Ship visibility:** third-person ship model, minimum brightness so it
  never disappears in dark rooms.

## Why top-down, not side-scrolling

Measured over all 30 Descent 1 levels (see `tools/flatten`):

| | Top-down | Best side view |
|---|---|---|
| Median layers per level | 5 | 7 |
| Median layer transitions per level | 48 | 102 |

Descent corridors run in all horizontal directions. From the side, about
half of them point into the screen and become doors. From above, the levels
are mostly built floor by floor, so only vertical shafts need special
handling. The same flattener supports either axis, so a side-view mode can
be tried later on levels where it fits.

## Proof of concept (done)

`tools/flatten` parses every level, splits it into layers, checks every
connection maps to a 2D move, and plays each level as a key/door/trigger
puzzle. Result: **30 of 30 levels finishable**, 90–100% of segments
reachable (the rest are sealed areas such as robot spawner interiors).

## Milestones

1. ~~Proof of concept: maps + reachability for all levels.~~
2. ~~Engine on PC:~~ original Descent 1 boots and plays on PC (SDL3 +
   OpenGL): menus, briefings, keyboard, mouse, sound effects. The Windows
   .exe is tested under Wine (menus, pilot file, top-down play); a 64-bit
   Windows crash in font loading (`long` is 32-bit there) is fixed.
3. Top-down view and controls. **Done so far:** overhead camera with a cut
   plane just above the ship, the ship drawn from above, twin-stick
   controls (screen-relative WASD, ship faces the mouse, mouse buttons
   fire), automatic height (middle of the current segment), E/Q lift
   through shafts, wheel zoom; first-person-only controls dropped (see
   `engine/main/topdown.c`). Since then: floor-following height with lift hints, steep walls drawn
   black (no smearing), and a floor clip plane, plus gamepads (SDL3). **Next:** layer-aware
   cutaway (use the flatten tool's layers instead of a flat cut height),
   aim at robots above or below the ship, death camera from above.
4. Robots and weapons constrained to 2D; level 1 playable start to exit.
5. All 30 levels pass the route check and a playtest.

## Open questions

- Engine base: decided, original source via the Descent-Android port.
- Long-term renderer: OpenGL now (fixed-function, what the engine already
  draws with). SDL3's GPU API (D3D12/Vulkan/Metal) is the upgrade path if
  needed; the engine's draw calls are few (~30 GL functions, in
  `engine/*/ogles`), so swapping later is contained.
- Descent 1 only, or Descent 2 later.
- Controls: decided, twin-stick (ship faces the mouse).
- Licence: the original source is non-commercial only and game data cannot
  be redistributed. Players supply their own `DESCENT.HOG` / `DESCENT.PIG`.
