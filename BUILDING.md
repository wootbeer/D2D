# Building D2D

The game is C with CMake. SDL3 is built from source automatically (static,
so the game needs no extra DLLs) unless an installed SDL3 is found.

You need your own `DESCENT.HOG` and `DESCENT.PIG` (registered v1.5, e.g. the
GOG version). SHA-1:

- `DESCENT.HOG` 4d6fb40e943f92574aba2c9fc1574330de89905b
- `DESCENT.PIG` 53f6453d5a836cf660c6dcca0f636d46a28ee20c

## Windows (MSYS2 MinGW, recommended)

Install [MSYS2](https://www.msys2.org), open the **UCRT64** shell, then:

```bash
pacman -S --needed mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-cmake mingw-w64-ucrt-x86_64-ninja git
```
```bash
cd /c/dev/d2d
```
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
```
```bash
cmake --build build
```

Visual Studio (MSVC) is not tested yet.

## Linux

```bash
sudo apt install build-essential cmake ninja-build libgl-dev libx11-dev libxext-dev
```
```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build build
```

## Windows .exe from Linux

```bash
sudo apt install mingw-w64
```
```bash
cmake -S . -B build-win -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-w64.cmake -DCMAKE_BUILD_TYPE=Release && cmake --build build-win
```

Offline, point at an SDL3 checkout instead of downloading it:
`-DD2D_SDL3_SOURCE=/path/to/SDL`.

## Android

The `android` folder is a small Gradle project around the same C code:
SDL's own activity runs it as `libmain.so`, a first-run screen imports the
game files with the system folder picker (from Descent GX), and music plays
through Android's MIDI player. Needs the Android SDK with NDK
27.3.13750724 and CMake 3.22.1 (Android Studio installs them), and JDK 17+.

```bash
cd android
```
```bash
./gradlew assembleDebug
```

The APK is `android/app/build/outputs/apk/debug/D2D-0.1-debug.apk`. It is
signed with `android/d2d-debug.keystore` (in git, password `android`) so
every build installs over the last one and keeps pilots and saves. For your
own release key, put `storeFile`, `storePassword`, `keyAlias` and
`keyPassword` in `android/keystore.properties` (git-ignored).

Offline: `./gradlew assembleDebug -Pd2d.sdl3Source=/path/to/SDL` (an SDL
3.2.24 checkout). For old 32-bit phones add `armeabi-v7a` to `d2d.abis` in
`android/gradle.properties`.

On the phone: open D2D, **Choose folder**, pick the folder with
`DESCENT.HOG` and `DESCENT.PIG`; they are copied into the app and the game
starts. It plays with a gamepad (the same buttons as on PC, see below);
touching the screen works like the mouse (tap to select in menus, touch to
aim and fire in flight). Back is Esc. The log is in the app's files
(`adb logcat -s D2D` shows it live).

## Running

Put `DESCENT.HOG` and `DESCENT.PIG` next to `d2d.exe` (or in a `data`
folder beside it), or pass `-data <folder>`. The game is portable:
pilots, saves, `descent.cfg`, high scores, add-on missions and `d2d.log`
all live next to `d2d.exe`, wherever the data is. Nothing is written
anywhere else.

| Option | |
|---|---|
| `-data <dir>` | game data folder |
| `-width <w> -height <h>` | window / game resolution (default 1280x960) |
| `-fullscreen` | borderless fullscreen at desktop resolution |
| `-novsync` | don't wait for vertical sync |
| `-firstperson` | original first-person Descent instead of top-down |
| `-nomouseflight` | first person only: mouse doesn't steer the ship |

Plus Descent's own switches (`-nosound`, `-nomusic`, ...).

## Controls

Top-down (the default):

| Keyboard / mouse | Gamepad | Action |
|---|---|---|
| W / S, arrows ↑ ↓ | | fly forward / back (the way the ship faces) |
| A / D, arrows ← → | | strafe left / right |
| | left stick | move up / left / down / right on screen |
| mouse | right stick | aim (the ship turns to face it) |
| left button / Ctrl | RT | fire primary |
| right button / Space | LT | fire secondary |
| E / Q | RB / LB | lift up / down |
| wheel, keypad + / − | D-pad up / down | zoom |
| 1–5, 6–0 | Y, D-pad ← → / B | primary / secondary weapon |
| F | A | flare |
| B | X | drop bomb |
| Tab | Back | automap |
| Esc | Start | game menu |
| Print Screen | | screenshot (`screen000.bmp`… next to `d2d.exe`) |

Any key, click or gamepad button skips the logo screens. Options → Video
Options has Show FPS Counter and Show Level Timer. Settings are saved when
you leave Options.

In menus the gamepad's D-pad or left stick moves, A selects and B goes
back. Gamepads can be plugged in at any time. Options → Gamepad Buttons rebinds
every flight button and trigger: pick an action and press the button for
it (the one it had stays as a second; Esc clears it). The layout is saved
in gamepad.txt next to the pilots. Menus always use A / B / D-pad.

With `-screenmove`, W A S D move up / left / down / right on the screen
instead.

The ship hovers above the floor and follows it wherever it goes: ramps,
steps, and drops through openings in the floor, so the level plays flat.
Hovering over a door in the floor for a moment opens it (keys still
apply). Flying at an opening or door set higher or lower in a wall lifts
or lowers the ship to line up with it. Only shafts and doors leading up
need a key: E / RB (Q / LB goes down on purpose). A blinking "E: UP"
label marks each way up that leads to another area; ways down are taken
automatically and are not marked.

Doors in walls are drawn flat as coloured strips: blue, red or gold for
key doors, amber for the rest, faint grey for secret (hatch) doors.
Breakable walls, like the ones around the hostages, keep their texture so
their damage shows.

Robots, shots and pickups above or below the cut-away are drawn whole
when the ship has a clear line of sight to them.

Abort Game (Esc menu) goes back to the main menu. Quit and the window's
close button ask first, with the game's own Yes / No box.

Shots aim themselves up or down at a robot near the aim line (within
about 15° left or right), since the view gives no way to aim vertically.
A shot that would graze a robot goes straight at it.

The camera follows the ship smoothly, so bumping into robots does not
shake the view.

Single player only: the menus have no Multiplayer or View Demo, and
Options is sound volume, brightness and video detail.

There is no pitch, turn, bank, slide, accelerate/reverse, cruise or rear
view in top-down mode; those bindings are ignored. With `-firstperson` all of
Descent's default controls work as before (Options → Customize), and the
mouse is captured and steers.

## If it closes on start

The game writes `d2d.log` next to `d2d.exe` on every run: the command
line, the data folder, the OpenGL driver, how far it got (first frame,
level start) and any error. Fatal errors show a message box, and a crash
also writes `d2d-crash.txt` with the crash address. The address maps to a
function with `nm -n d2d.exe` on the same build.
