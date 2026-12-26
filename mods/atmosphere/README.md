# atmosphere

FREE FALL, the last map in Custom Game: so high that its top is in space. Klaymen starts there, past
the moon, turning over slowly. He catches fire, drops through the clouds and lands hard
on the stones of Skullmonkey Gate. It takes about 38 seconds, and he can be steered all the way.

- **Nothing is stored here.** The map is put together in memory from the player's own disc
  (`pc/atmosphere_stage.c`): Soar Head's moon, BRG1's clouds, and Skullmonkey Gate’s
  skyline, statues and paving (PHRO stage 1). Three layers of stars sample the Universe Enema glow above a band of luminous dust.
- The moon uses the top six tile rows of SOAR stage 2 layer 2, flipped vertically so the cut edge stays above the view.
- The cloud trial mirrors BRG1 stage 1 layers 0 and 1 vertically and leaves out the speed lines.
  Set `PORT_FALL_CLOUDS` to `WISPS` for smaller scattered curls, `SUNSET` for warm layered banks,
  or `STORM` for five cool, overlapping layers. The default is `BRG1` with two layers.
  Use `CLOU` to compare the original Monk Rushmore clouds and streaks.
- Flying skulls from CLOU loop past drifting FINN mines and EVIL projections in space. RUNN bombers cross below
  them, then SOAR birds fly through the cloud bank. These are non-colliding scenery.
  Their paths and sizes are in `Space` in `game/atmosphere.cc`.
- **What is at which height** is in `include/atmosphere.h`. The map, the speed of the fall, the fire
  and the sound all go by it, so a height is changed in one place.
- Far things are on layers that move by less than the camera. `row_when(y, scroll)` says where on its
  layer a thing has to be so that he passes it at height y.
- **Speed**: a slow drift capped at 3 pixels a step, rising to 8 at the edge of the air and 9.4 during re-entry; the camera can do 10.
- Re-entry uses one looping fire shot from HEAD, anchored behind Klaymen.
  YNT remains the host for the three-quarter player scale, fall scream and head hit.
- **Sound**: muffled and with an echo in space (`muffle` of evil-engine), clear below. The wind and the
  rumble of the fire are made in `pc/atmosphere_pc.c`.
- A run here never counts as an official one.

`PORT_LEVEL=30` starts it directly; with `PORT_FAST=1` a test of the whole fall takes a second or two.
Changes made with the editor are kept in `FALL-1.txt`.
