# D2D

Descent 1 levels played as a 2D top-down shooter (PC).

- [`docs/PLAN.md`](docs/PLAN.md): approach, measurements and milestones
- [`BUILDING.md`](BUILDING.md): build and run on Windows / Linux
- [`engine/`](engine): the original Descent 1 source, via the Descent-Android
  port's portability work
- [`platform/sdl3`](platform/sdl3): the PC layer (SDL3 window, input, sound;
  OpenGL rendering)
- [`tools/flatten`](tools/flatten): proof of concept that flattens every
  Descent 1 level into 2D layers and checks each one is still finishable

Game data (`DESCENT.HOG`, `DESCENT.PIG`) is not included; bring your own copy.
