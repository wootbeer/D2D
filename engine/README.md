# engine/

The original Descent 1 source (v1.5, Parallax Software, 1994–1996), as made
portable by the Descent-Android port (`wootbeer/Descent-Android`, itself
forked from Devin Tuchsen's Descent Mobile).

## Why not the raw 1995 source

The 1995 release builds only with Watcom C for DOS: the texture mappers and
fixed-point maths are x86 assembly, and video, sound, timer, keyboard and
network talk to DOS and the hardware directly. The Android port already did
that groundwork while keeping the game code itself as Parallax wrote it:

- assembly replaced with C (`fix/`, `texmap/`, `2d/`), 64-bit safe
- DOS hardware layers (`io/`) reduced to plain C state the platform feeds
- an OpenGL ES 1 renderer (`2d/ogles`, `3d/ogles`, `texmap/ogles`)
- HMP music → MIDI conversion (`main/hmp.c`, from d1x)
- add-on mission packs, a bigger HOG table, many bug fixes

So `engine/` is that code, and `platform/sdl3` replaces the Android-only
parts (Java/JNI glue, EGL, OpenSL ES audio, touch controls) for PC.

## Changes made here for PC (all behind `D2D_SDL3`)

| File | Change |
|---|---|
| `io/timer.c` | SDL clock (portable to Windows); pumps window events, since every wait loop reads the timer |
| `io/key.c` | `key_to_ascii()` uses the DOS scancode tables again (Android injects ASCII) |
| `2d/gr.c`, `main/game.c`, `lib/hmp.h` | skip the iOS-only CoreGraphics / AudioToolbox includes |
| `misc/error.c` | log fatal errors to stderr instead of Android's log |
| `main/hmp.c` | `#include <stdint.h>` |
| `fix/fix.c` | `int64_t` instead of glibc's `__int64_t` (Windows) |
| `main/CMakeLists.txt` | no `android/` subfolder; adds `topdown.c` |
| `main/topdown.c`, `lib/topdown.h` | **D2D:** top-down controls (new files) |
| `main/render.c` | **D2D:** `topdown_render_frame()`: overhead camera, nearby segments far to near, GL clip plane above the ship |
| `main/controls.c`, `main/kconfig.c` | **D2D:** top-down flight replaces `read_flying_controls()`; first-person-only controls zeroed |
| `main/object.c` | **D2D:** draw the player's own ship in top-down view |
| `main/inferno.c` | **D2D:** no DOS `FILES=` check (it opened `/dev/random`, which Windows lacks); Quit skips the Android outro screen |
| `main/menu.c` | **D2D:** single-player menus: no Multiplayer, View Demo or auto-demo; Options is sound, brightness and video only (Android gamepad/touch/gyro/mission-picker items removed) |
| `main/gauges.c`, `main/game.c` | **D2D:** no centre reticle in top-down; full-screen HUD by default, no cockpit art |
| `main/game.c` | **D2D:** Print Screen saves the OpenGL frame (`platform_save_screenshot`); the original copied the screen canvas, which has no pixels here, and crashed |
| `main/laser.c` | **D2D:** player shots tilt up/down toward a robot near the aim line (`topdown_aim`) |
| `main/fuelcen.c` | **D2D:** energy center sound plays 4×/s (as in Descent 2), not every frame |
| `main/menu.c`, `main/game.c` | **D2D:** Quit asks first; Shift+Esc no longer quits instantly; Show Level Timer option; settings saved on leaving Options |
| `main/gauges.c`, `main/config.c` | **D2D:** level timer only when Show Level Timer is on (`ShowLevelTimer` in descent.cfg); no texture-cache KB readout |
| `main/titles.c` | **D2D:** logo screens skip on any key or button, no fades |

The Android build is unaffected by these.

## Licence

Parallax licence: free for non-commercial use only. See `COPYING` and `GPL-3`.
Game data (`DESCENT.HOG`, `DESCENT.PIG`) is not included.
