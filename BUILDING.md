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

## Running

Put `DESCENT.HOG` and `DESCENT.PIG` next to `d2d.exe` (or in a `data`
folder beside it), or pass `-data <folder>`. Pilots, saves and
`descent.cfg` are written to the same folder.

| Option | |
|---|---|
| `-data <dir>` | game data folder |
| `-width <w> -height <h>` | window / game resolution (default 1280x960) |
| `-fullscreen` | borderless fullscreen at desktop resolution |
| `-novsync` | don't wait for vertical sync |
| `-nomouseflight` | mouse doesn't steer the ship |

Plus Descent's own switches (`-nosound`, `-nomusic`, ...).

## Controls

Descent's default keyboard controls, changeable in Options → Customize.
In flight the mouse is captured and steers; left button fires primary,
right button fires secondary. In menus the mouse clicks.
