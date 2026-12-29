# atmosphere

FREE FALL, the last map in Custom Game: so high that its top is in space. Klaymen starts there, past
the moon. He catches fire, drops through the clouds and lands hard
on the stones of Skullmonkey Gate. It takes about a minute, and he can be steered all the way.

| Part | How he falls | What is in the way |
|---|---|---|
| The moons | he weighs little, drifts and jumps high | ruins adrift to land on, with skullmonkeys; flyers to bounce off, mines, comets |
| The fire | fast, like down a shaft | rows of mines with one gap each; comets and bombers cross between them |
| The clouds | the air is thick: slower, and he steers well | lightning, which glows for a moment where he was before it strikes; wind |
| The towers | the same air | the Elevated Structure of Terror hangs in it: green slabs to land on, two with skullmonkeys; lightning, flyers, wind |
| The Gate | as in any other level | |

Down dives; Up brakes, once there is air. The clayballs show a safe way. There is a checkpoint on the fifth and on the last of the ruins,
and on the one that is stuck in the clouds. The finish flag has no level behind it yet.

- **Nothing is stored here.** The map is put together in memory from the player's own disc
  (`pc/atmosphere_stage.c`): Soar Head's moon, BRG1's clouds, towers and slabs, and Skullmonkey Gate’s
  skyline, statues, columns and paving (PHRO stage 1). Three layers of stars sample the Universe Enema glow.
- **The towers** (`make_structure`) are at four depths: small and hazy at 0.30 and 0.36 of the camera's speed, whole at 0.47, slabs at 1, and dark
  columns of the Gate before him at 1.35. The far ones share the layers of the Gate's statues, as a layer more is 23 KB on the console. The columns
  are placed by `fall_way`, so whoever follows the clayballs sees them pass beside him. Colours go from the evening under the clouds to the dark of the Gate.
- **The light in the air** is the caustic light of `vapour`, with a colour for each height (`glows` in `game/fall_air.cc`): a nebula, embers, mist.
  A fluid on the PC, a grid of light on the console; F3 switches. It is dim and far away: `PACE` says how little it moves, and nobody stirs it. A build without `vapour` has none.
- What he lands on in space is of the Gate's stones, in three shapes (`k_shapes`), tinted as grey, sandy and blue as moons (`looks`).
- The moon uses the top six tile rows of SOAR stage 2 layer 2, flipped vertically so the cut edge stays above the view.
- The cloud trial mirrors BRG1 stage 1 layers 0 and 1 vertically and leaves out the speed lines.
  Set `PORT_FALL_CLOUDS` to `WISPS` for smaller scattered curls, `SUNSET` for warm layered banks,
  or `STORM` for five cool, overlapping layers. The default is `BRG1` with two layers.
  Use `CLOU` to compare the original Monk Rushmore clouds and streaks.
- EVIL projections hang in space. Flying skulls from CLOU loop above the clouds, and SOAR birds fly through them. These are non-colliding scenery.
  Their paths and sizes are in `Space` in `game/atmosphere.cc`.
- **What is at which height** is in `include/atmosphere.h`. The map, the speed of the fall, the fire
  and the sound all go by it, so a height is changed in one place.
- Far things are on layers that move by less than the camera. `row_when(y, scroll)` says where on its
  layer a thing has to be so that he passes it at height y.
- **What can hurt him** and how he falls and steers are in `game/fall_things.cc`. Mines, flyers and moons are things and tiles of the map.
  Comets, bombers, lightning and wind are things of type 240 told apart by `group` (`FALL_COMET_RIGHT` and so on): the editor can move and delete
  them, but does not have them in its list to add. Nothing goes by chance, so a run can be replayed.
- **Speed** on the screen: about 2 to 3 pixels a step in space, 7 in the fire, 5 in the clouds; the camera can do 10.
- Re-entry uses one looping fire shot from HEAD, anchored behind Klaymen.
  YNT remains the host for the three-quarter player scale, fall scream and head hit.
- **Sound**: all are the disc's, put into the map by `make_sounds`. `beds` in `game/fall_air.cc` says what is heard at which height: the Gate's globe
  in space and again at the end, fire, rushing air, rain, the Structure's wind. Comets, bombers, lightning and holograms have their own, and below the
  clouds his steps are those on stone. On the PC it is besides muffled and with an echo in space (`muffle` of evil-engine), and
  wind and the rumble of the fire are made in `pc/atmosphere_pc.c`.
- A run here never counts as an official one.

`PORT_LEVEL=30` starts it directly. `PORT_FALL_PILOT=1` follows the clayballs, `2` presses nothing; `tools/check_fall.py` uses both.

**On a PlayStation** it is the same map and the same game code, with `psx/` in the place of `pc/`. The map is written out with what the editor changed, and
put on a copy of the disc in the place of WEED's first parts, to try it; it is not in the playing order yet:

    PORT_BAKE=folder skullmonkeys
    tools/psx_disc.py IMAGE folder FALL WEED NEW

The program is built by `tools/psx_build.py` with `evil-engine`, `vapour` and `atmosphere`. At the least 43 KB of its memory were free. The disc tool makes the backdrops lighter for the console, and says
how much memory they take. Only sprites that the map uses go with it (`k_later` and `extras` in `pc/atmosphere_stage.c`), as the console has no room for more.
In PCSX-Redux whole layers are missing in every second picture while the camera is 1025 to 1280 pixels below a multiple of 2048. That is the emulator:
the disc's own CAVE stage 1 does the same there. Not tried on a real console.
Changes made with the editor are kept in `FALL-1.txt`.
