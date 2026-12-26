# Vapour

Something in the air that sprites stir: an engine, and a table of the places that use it. Today that is one,
the mist of Soar Head Part 1.

There, press **F3** to switch between PC and PSX mist. In **Options → Picture**, adjust Mist Style, brightness,
movement wakes and wing push. The PC fluid also has grid size (64×32, 128×64 or 256×128), curl, density retained
per step and pressure passes. **Custom Game → Mist Light** turns the effect off. Klassic and demos keep the disc's
original clouds.

## A place

Each has a row in `game/vapour_places.cc`: level and stage, tint, how far back the vapour is, which of the
stage's layers it takes the place of, and what its sprites do to the air besides moving through it (a wingbeat, or
nothing at all). A stage without a row has no vapour, and only layers that its row names are hidden. They are
noted anew whenever a stage loads or starts again.

Soar Head hides its two repeating strips of clouds. They go on scrolling, but are left out of the picture. The moon,
platforms and game objects keep their original draw order.

| File | What it does |
|---|---|
| `include/vapour.h` | a place, and what is handed on in each step: origin, time, tint and pushes, in whole numbers |
| `game/vapour_places.cc` | the table |
| `game/vapour.cc` | watches the sprites, hides the layers |
| `game/vapour_grid.cc` | the console's picture: short trails over a 10×8 grid of shaded quads. On the PC it goes on into the extra screen area |
| `psx/vapour_psx.cc` | the PlayStation, with fixed settings |
| `pc/flow.c` | the PC's solver. It knows no screen, level or sprite |
| `pc/mist.c` | lays the solver's grid over the picture, and turns pushes into its cells |
| `pc/vapour_pc.c` | the shader and the settings |

Motion is measured in world pixels. A downstroke adds a separate downward impulse once per animation frame
change. The camera moves the field without generating impulses.

## The solver

One step per step of the game. It carries speed and smoke along, adds the pushes, restores small eddies, and solves
for pressure (Jacobi, starting from 0.8 of the last step's). Around the grid is a border without air: what leaves is
gone. A place that smokes by itself is a push in every step (`FlowPush`). A steady wind over all of the grid is a
part of `shiftX` and `shiftY`. There are no walls yet; a mask of solid cells belongs into `project`, where a cell
takes its neighbours' pressure, and into `advect`.

Milliseconds per step, 32-bit, on a laptop with other work going on (the least of several runs, each
the best of 40 times 30 steps):

| Passes | 64×32 | 128×64 (usual) | 256×128 |
|---|---|---|---|
| 2 | 0.06 | 0.18 | 0.60 |
| 8 (usual) | 0.07 | 0.22 | 0.62 |
| 24 | 0.09 | 0.31 | 1.01 |

Most of it is the way back to where the air came from, so fewer passes gain little. `build.cmake` has the
options that the loops need to do four cells at once, also in a build to try things out. Values below 1e-12 become 0:
in air that comes to rest they would get so small that the processor is slow with them.

## Trying it

`PORT_VAPOUR` is 0 (original), 1 (PC) or 2 (PSX) for scripted runs; Klassic still takes precedence.
Soar Head is `PORT_LEVEL=18 PORT_STAGE=1`. `PORT_VAPOUR_EVERYWHERE=1` lays the vapour over every stage without a row
too, and hides nothing.

- `tests/flow_test.c`, with `make test`: the solver stays within bounds, nothing comes in on the other side, and
  the same start gives the same air.
- `tools/check_vapour.py PORT`, with `make check-game`: in eight stages no layer goes missing, in both styles.
