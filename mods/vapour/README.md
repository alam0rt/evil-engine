# Vapour

Something in the air that sprites stir: an engine, and a table of the places that use it. Today that is
the mist of Soar Head Part 1, and what burns, wherever that is.

There, press **F3** to switch between PC and PSX mist. In **Options → Picture**, adjust Mist Style, brightness,
movement wakes and wing push. The PC fluid also has grid size (64×32, 128×64 or 256×128), curl, density retained
per step and pressure passes. **Custom Game → Mist Light** turns the effect off. Klassic and demos keep the disc's
original clouds.

With **PSX Effects** on, Soar Head uses the PSX grid and F3 is unavailable. The port skips
fluid simulation, including the smoke from fires. Switch PSX Effects off to use the PC controls again.

## Monkey Mage

**Options → Picture → Mage Storm** (`mage_storm`, on by default) draws the red clouds of the
loading picture in a spiral above the arena. The staff lights the clouds green and draws them
inward as the spell fades. Switch it off to see the painted sky. Klassic and PSX Effects use
the painted sky too. For scripted captures add 512 to `PORT_LAKE`.

## A place

A mod with a map of its own can have `vapour_guest` (`include/vapour.h`) instead of a row, and change its colour and depth while it is played, as
`atmosphere` does.

Each has a row in `game/vapour_places.cc`: level and stage, tint, how far back the vapour is, which of the
stage's layers it takes the place of, and what its sprites do to the air besides moving through it (a wingbeat, or
nothing at all). A stage without a row has no vapour, and only layers that its row names are hidden. They are
noted anew whenever a stage loads or starts again.

Soar Head hides its two repeating strips of clouds. They go on scrolling, but are left out of the picture. The moon,
platforms and game objects keep their original draw order.

## Among the walls: wind and grains

A row with `among` is about the air in which Klaymen is, not about clouds far behind him. Today only fires use it; wind and
grains are to be tried first, see below. Then

- **the level's walls stop the air.** `pc/ground.c` makes a map of them from the kinds of tiles that the game
  itself goes by, with its slopes. The game only knows a floor, a tile thick, so what is out of Klaymen's reach or
  drawn below a floor is filled up, and the unseen walls at both ends of a level are opened for the wind. It is looked at again
  every 32 steps, for the level editor. **Platforms that move are no walls yet**; they only push the air, like all sprites.
- **there is a wind** (`VapourWind`): whole numbers, for the PlayStation too. Gusts and lulls come from the number of the
  step (`game/vapour_wind.cc`), not from the game's chance.
- **what happens pushes once**: landing, jumping off a head, being hurt, a beaten enemy, a Phart Head, the Universe Enema.
- **there are grains**: snow, dust or embers, by rows in `pc/grains.c` (weight, drag, when they are lifted, how steep they
  lie, how many may lie, size, life, colours). They fly, fall, slide off steep heaps, lie in the pixels of the level and are lifted
  again. They are drawn in front of the ground and behind Klaymen, in whole pixels of the game, in the level's own light. They have
  chance of their own. Between two steps (smooth motion) they move with the level only.

The console uses a separate table in `psx/vapour_psx.cc`. Soar Head keeps the shared shaded grid
and a wake at the player. The console skips tracking individual birds and wing beats. Monkey Shrines
and the Castle have a low bank of mist. The garden has a glow and pollen. The Boiler, Sno part 3,
Shards and Evil Engine #9 have embers, snow or dust. The 48 specks move with the game clock and
camera and pass through walls. They use no game random numbers.

## Fog on the floors

A row with `fog` has it lie on every floor, thicker here and thinner there. Who goes through it takes some along, and it comes back.
The Castle's is still (`castle_fog`). That of the Monkey Shrines (`deep_places`) goes with the weather, `VAPOUR_WEATHER`: the
wind that also bends the tendrils of Ynt Eggs. It takes the mist over the edge of a block, and there it falls. Platforms that move have none on them.

## Fires

**Options → Picture → Fire Smoke** (`fire_smoke`, off at first). What burns heats the air: it shimmers and rises, and carries
smoke along, which curls, is lit by what is hot near it, slides along ceilings, and is gone about 2.5 seconds after the fire.
Loose grains go up with it. It is only for the eye: what hurts, and when, is the game's as before.

`game/vapour_fires.cc` is a table in whole numbers: a sprite, the pictures in which it burns, how hot, how much smoke, how fast
it blows up, and how much of its height smokes. The size is that of the picture shown.

| What burns | Where |
|---|---|
| vents, small and as high as the screen | Hard Boiler |
| burning skulls that fly up and fall | Castle de los Muertos, Worm Graveyard |
| hot shots | Joe-Head-Joe |
| sparks of glowing monkeys | Monkey Shrines |
| small explosions from an enemy, shot or platform | everywhere |
| burning bowls | Soar Head, Parts 2 and 3; Part 1 has its own mist instead |

Hot air and smoke preserve the alpha channel of the scene. The lighting pass uses it to tell which surfaces cast shadows.

A sprite's number can be another thing in another level: that of the bowls' flames is an axe in the Castle. The pictures keep them apart.
All flames of the game that were found are sprites. The bowls of the Monkey Shrines are empty or hold a lamp, and the Castle's windows only glow.

A mod that lets something burn adds its line, and that is all. The row with level 0 in `game/vapour_places.cc` is for all levels without
one, and the rows with `fires` have no mist, no grains and no wind.

**How long smoke stays** is one number, `SMOKE_GOES` in `pc/flow.h`: twice as much is half the time.

Nothing is worked out while no fire and no smoke is near the picture. Heat and soot are only worked out in the box in which there is some.

| File | What it does |
|---|---|
| `include/vapour.h` | a place, and what is handed on in each step: origin, time, tint and pushes, in whole numbers |
| `game/vapour_places.cc` | the table |
| `game/vapour_fires.cc` | what burns |
| `game/vapour.cc` | watches the sprites, hides the layers |
| `game/vapour_wind.cc` | the wind in a step |
| `game/vapour_grid.cc` | the console's picture: short trails over a 10×8 grid of shaded quads. On the PC it goes on into the extra screen area |
| `psx/vapour_psx.cc` | the PlayStation, with fixed settings |
| `pc/air.c`, `pc/air.h` | what all of it shares: the noise of every shader, and the one wind |
| `pc/lake.c` | what is only drawn, far behind the level: strips of mist, tendrils, water, smoke, falls |
| `pc/shroud.c`, `pc/clouds.h` | the cumulus clouds and the dark lid of Monk Rushmore; the billows and swirls they share with `lake.c` |
| `pc/moon.c` | the moon of Soar Head, read from the disc and made smaller, for the sky of another level |
| `pc/fireflies.c` | fireflies of Ynt Death Garden in the evening: points among the far plants, and near the level a light on what is around them |
| `game/vapour_halls.cc` | which levels go on far behind what is painted: a row for each, with whose platforms, how small, how far, what colours, who lives there |
| `pc/far_halls.c` | builds those halls with the map generator (`map_far`), shrinks and lights them once while the level loads, and draws them |
| `pc/far_folk.c` | who lives in them: runners, workers and lifts, drawn as points from the level's own sprites |
| `pc/disc_tiles.h` | the colours of a level's tiles on the disc |
| `pc/streams.c` | a little of the lake of clouds that goes through a tower: over the floor, up a wall, out of a window |
| `pc/flow.c` | the PC's solver. It knows no screen, level or sprite |
| `pc/mist.c` | lays the solver's grid over the picture, or among the walls of the level, and turns pushes into its cells |
| `pc/ground.c` | where in the level there is no air |
| `pc/grains.c` | the grains |
| `pc/panel.c` | to try it all, only with `PORT_VAPOUR_EVERYWHERE=1` |
| `pc/vapour_pc.c` | the shader and the settings |

Motion is measured in world pixels. A downstroke adds a separate downward impulse once per animation frame
change. The camera moves the field without generating impulses.

## The solver

One step per step of the game. It carries speed and smoke along, adds the pushes, restores small eddies, and solves
for pressure (Jacobi, starting from 0.8 of the last step's). Around the grid is a border without air: what leaves is
gone. A place that smokes by itself is a push in every step (`FlowPush`), and
`burst` is new air that blows away on all sides: a push on all sides would only squeeze the air, and the pressure takes that out.

Cells can be walls (`flow_walls`). Speeds are kept at the sides of the cells, so a wall is a side that is shut: nothing flows
there, and it has no part in the pressure. The way back to where air came from stops at walls. `hold` is how much of the last step's pressure is kept: with
0.98 the air knows of walls far away after a few steps, at 8 passes. The wind is at the edges, and all air slowly goes back to it.
Among walls the grid has four cells to a tile and moves by whole cells with the camera; a larger view has larger cells.

Milliseconds per step, 32-bit, on a laptop with other work going on (the least of several runs, each
the best of 40 times 30 steps):

| Passes | 64×32 | 128×64 (usual) | 256×128 |
|---|---|---|---|
| 2 | 0.04 | 0.18 | 0.71 |
| 8 (usual) | 0.06 | 0.20 | 0.91 |
| 24 | 0.10 | 0.37 | 1.34 |

In the game, with cold caches: about 0.35 ms for the air among walls (94×76), and 0.3 to 0.7 ms for 3000 grains. The shader
is drawn at two pixels for one of the game's and enlarged (`port/spec/gpu_light.c`): 0.7 instead of 4.5 ms at 2880×2160.

Most of it is the way back to where the air came from, so fewer passes gain little. `build.cmake` has the
options that the loops need to do four cells at once, also in a build to try things out. Values below 1e-12 become 0:
in air that comes to rest they would get so small that the processor is slow with them.

## What moves the air

Every sprite that moves and stands in the level: its place is one in the level, as it is or with a scale (`InLevel` in
`game/vapour.cc`). What adds the camera to its place, as the HUD does, does not, and neither does what a mod draws
over the finished picture (phantoms, stains, messages, ghosts), which is no sprite of the game at all. Something that a mod puts
in the level only to be seen has its sprite in `vapour_shown` (`game/vapour_places.cc`), as the game's own boxes with hints.

## Trying it

`PORT_VAPOUR` is 0 (original), 1 (PC) or 2 (PSX) for scripted runs; Klassic still takes precedence.
Soar Head is `PORT_LEVEL=18 PORT_STAGE=1`.

`PORT_VAPOUR_EVERYWHERE=1` puts wind and grains into every stage without a row, and hides nothing. What burns does so too; the levels with
a row for fires start without wind, mist and grains. A panel shows the numbers:

| Key | |
|---|---|
| `[` `]` | where the wind blows to |
| `,` `.` | how strong it is |
| `N` `M` | gusts |
| `V` `B` | swirl: how much its eddies are kept alive |
| `C` | snow, dust, embers, none |
| `6` `7` | how many |
| `T` | the air as arrows, as colours, its heat, not at all; walls are red |
| `R` | the mist |
| `F` | writes a row for the table to the log |
| `F4` | hides the panel and its keys |

`PORT_VAPOUR_TRY="wind=28,kind=1,grains=3000,swirl=30,view=1,panel=0"` sets them for scripted runs; also `angle`, `gust`, `every`, `sway`,
`light` and `fires`. Good levels to try: `PORT_LEVEL=6` (ledges, a pillar and gaps) and `PORT_LEVEL=2` (heaps against a wall).

- `tests/flow_test.c`, with `make test`: the solver stays within bounds, nothing comes in on the other side, and
  the same start gives the same air.
- `tests/fire_test.c`: hot air rises, smoke goes along a ceiling and not through it, a blast lifts grains that lie there, and all of it cools and ends.
  With a number: how long a step takes with a vent and with a jet.
- `tests/wind_test.c`: eddies behind a pillar, more wind in a gap, nothing through walls, no grain in one, heaps lie still.
- `tools/check_vapour.py PORT` also plays with the whole HUD out (`PORT_VAPOUR_COUNTERS=1`), with phantoms, stains and messages, and with a
  ghost: `PORT_VAPOUR_SUMS=file` writes sums of the air and of the grains for each step, and they have to be the same as without.
- `tools/check_vapour.py PORT`, with `make check-game`: in eight stages no layer goes missing, in both styles, and grains are the same each time. Four stages are for fires: a vent, a hot shot, bowls or a skull has to burn on the way. The game's memory
  is the same in every byte with and without all this, but for the links to what is drawn (`--only-game`).

## Mist on a lake

Ynt Eggs lays four see-through strips over its lake, which repeat and drift to the left. `lake_mist` puts three long
clouds in the place of each, in the same colours (`game/vapour_lake.cc`, `pc/lake.c`): twelve, one behind the other, the
nearer the longer, the thicker and the faster: rolls, light above and darker below, with a gap to the next. They are not light that is added, as
the strips were: each hides what is behind it (`covers` in `surface.h`), so nothing glows where two cross. The lake itself is the level's
own still picture, a mirror. The columns as high as the screen in parts 2, 3 and 5
are gone.

There is a breeze to the left. Now and then a gust goes over from the right, and the clouds swing where it is. A strong one is a
squall: it catches one to three of the twelve, which bend up out of their beds and whirl into the sky, let go from below, and
are gone after 12 seconds. As each bit of them has gone with the wind since it rose, a gust goes up in them as a bend. `PORT_LAKE` 8 tries the same on the smoke of Worm Graveyard. For tests:
`PORT_LAKE=n`, 1 Ynt Eggs, 4 the levels below, 16 the Castle; add them up.

Ynt Weeds goes with `deep_places` too (`woods.c`, and the strips of `lake.c` with `WOODS`): mist between each two rows of trees,
out of which a squall takes a wisp now and then. The blue columns are lifts, so what is drawn for them stands on the same tiles
and is as easy to see. Their air is worked out with `flow.c`: it goes up at one speed, and who rides in it or runs through is in its
way, which bends the steam and tears wisps out of it. In part 2 there is rain in five depths. It comes in sheets and slants with the gusts. Each ray of it ends
at the first thing in its way: the level's ground, or a sprite, for which its picture's box is taken as an ellipse. There it bursts
into drops that fly on with the wind, and behind it is dry.

Shards has a layer of flat blue wedges between its crystals, in all parts but the fourth. With `lighting` they are shafts of the same
light as in Evil Engine #9 (`k_shafts` in `gpu_light.c`, `vapour_beamsOf`), which comes in from above here: they go with the camera as the
wedges did, crystals, ground and sprites throw a faint blue shadow in them, and dust is only seen in them.

Ynt Death Garden is full of life: streams of pollen wind along between the rows of plants and before the level, each at its own distance (`pc/pollen.c`), and a little lies on the
platforms until somebody runs past (`POLLEN` in `pc/grains.c`), all with `deep_places`; `lighting` adds a faint hard light the way of the rays,
and with `far_birds` the green flying Ynts pass (`birdsAt`, `nearBirdsAt`, `ynts` = 1) and swarms of bees stay (`beesAt`, `ynts` = 2). The bees
are the game's own at their own size, dim and behind the plants, as those that sting look the same. All of them lose pollen on their way.

Part 4 of Monk Rushmore has the rain of Ynt Weeds part 2, in its own colour (`woodsAt`), with `deep_places`.

Monk Rushmore, with `lighting`: in part 5 the low sun of the backdrop shines towards us (`fans`), so shadows go out from it to all sides, and
sprites, which the original left at half the brightness of the clouds, get their tint (`spritesAt`, `TonePacket.sprites`). In the other parts, but
for the one in the rain, the sun is high above (`day`). Both have soft shadows: they flow through the picture in steps of 1, 2, 4 pixels and so on
(`k_flow` in `gpu_light.c`), a little wider and weaker each time, so that only large things throw long ones.

Monk Rushmore (parts 1, 2, 3, 5 and 6) has a sea of clouds in place of the painted strips (`ALSO_HEAPS` in `vapour_lake.cc`, `HEAPS` in `lake.c`).
The nearest bank is before the level and drawn after the light, so no shadow falls on it. Fat clouds drift behind and before the mountain, which
looks far away because of what is in between, not because of haze; `shroudAt` says where, `lidAt` where dark clouds hang at the top. They go with
the camera and the wind, never with a layer that drifts by itself: that starts over after its length, and all of them would leap.

When more than 240 lines are in view the port enlarges and moves each layer of a backdrop by its own amount (`wide_layers.cc`). What is drawn
on a layer has to follow it: `vapour_follow(layer)` before, `vapour_follow(0)` after. `vapour_whole(1)` keeps all of a still backdrop in view
and goes on beside it in the mirror.

Behind Ynt Mines there are three depths of a mine without end, in clusters between the painted columns; round the middle
of the screen a gorge is left free (`open`). In the
Castle walls stand one behind the other, down from a horizon that is the same in all parts (`strip`, `rise`); in part 1 of Monkey Shrines and in SNO there
are the level's own buildings again (seed 0), in SNO by day (`lamps` 3); in Hard Boiler a few platforms with fires. Soar Head and
Shards have six of them, one behind the other, with clouds that drift between each and the next (`bank`). In Evil Engine #9 rows of its own machines stand
between the platforms, and the hard light throws the shadows of all of it. In Hard Boiler
the great balls and in SNO the ice are one painted layer alone (`only`). Ropes, ladders and lifts are for mines (`mine`): only Ynt Mines and Shards have them.
Another level needs one more row in
`vapour_halls.cc`. `hide` can take painted layers away; with layer 0 in it, the halls
have a dark haze of their own behind them. Building them takes one to two seconds the first time; meanwhile
there is the level's loading picture (`port_loading`, title-menu).

In Ynt Death Garden the sun goes down from part to part: `tone` in `vapour_beams.cc`. From part 4 on there is less pollen, and there are fireflies.
In the Elevated Structure of Terror a day goes by, with `lighting` (`vapour_beams.cc`): the sun is high in part 1, golden in 3, and sets in 4; 5 is
night. `sky` says that a light is in the open air: shade is cool, only a thin line of light is on edges, and tiles before Klaymen do not count as
sprites. `tone` is what the evening leaves of the painted colours; sprites keep more. Shadows go out from the sun to all sides (`fans`).
By day it is soft; only the night is hard.
With `deep_places` parts 2 and 5 have a lake of clouds at the height of its platforms (`InLevel` in `vapour_lake.cc`). Its banks are the level's own painted
clouds, layers 0 and 1, cut from the video memory (`CutClouds`) and drawn at four depths (`PAINTED` in `lake.c`), pixel for pixel: wind, gusts and what
stands in them move whole pixels by whole pixels. Only the mist at their feet is not painted. The near bank goes with the level, the
furthest hardly moves, and the moon stands on that one. The near banks go round what stands in them (`FindStands`), and a little of the lake goes through each tower (`streamsAt`):
strands of it bow over and come down into it again, and one that has gone up a wall now and then pours back into itself (`sometimes`). The way of part 2 goes
down to its lake, which is far below at first (`LakeCamera`).

Ynt Death Garden has haze between its three rows of plants (`HAZE` in `lake.c`): thicker at the back, rising very slowly, with
light that comes in aslant from above.

All its tints are 64, half of what is painted, in every version of the game, but for the ground of part 1, which is at 102. With `lighting` 64
counts as 102 everywhere there: tiles, sprites, haze, and the colour behind all layers, which is the sky and has to stay lighter than the plants
far away. What is nearly at full brightness already gets hardly any more. The renderer does it (`TonePacket`), so the game knows nothing of it.

Its columns of steam, which lift him, are painted on two layers that add up, and burn out to white once the level is brighter. With
`deep_places` or `lighting` `vapour_steams` (`woods.c`) draws them where they are painted (`steamsAt`, `FindSteams`) with the flow of the
other mists: they part around who goes through, and whirl behind him. Without the two the painted ones are shown.

In Soar Head, where Klaymen falls, long clouds come up behind the moon, before it, and faintly before everything, each row at a
speed of its own (`fallSpeeds` in `vapour_lake.cc`; part of `lake_also`, the setting for the other levels).

The Castle looks as on its loading picture. With `lighting` a pale light stands somewhere behind the fog (`vapour_beams.cc`; in part 2 the great painted moon
shines instead): what stands before it has a warm edge, the red sky is a little brighter (`bright`), what is far is blurred by the haze (`blur`), and the walls'
darkest grey, which ends in a straight line in the original, is black like the rest (`black`). With `castle_fog` fog swirls between the far walls and the
level (`murk` in `vapour_halls.cc`, `pc/murk.c`), and on its floors.

The dust of Evil Engine #9 (`VAPOUR_FINE`) is half a pixel of the game large and is only seen in the air: what lies on something is not drawn until somebody stirs it up.

`light_detail` says how finely light and shadows are worked out: 1, 2 or 3 pixels for one of the game's (low, medium, high; `PORT_LIGHT`=0 to 2
in tests), never more than the picture has: the port's `picture_detail` (`PORT_DETAIL`) can make that smaller, too.

Now and then a flock of the game's own flamingos, read from the player's disc, passes far away as dark shapes (`far_birds`, off by default): over the falls of the Shrines, before the
Castle's moon, between the houses of Sno. In the Ynt Eggs a few circle the great egg. `birdsAt` in `vapour_lake.cc` says where. In Monk Rushmore
a second flock (`nearBirdsAt`) passes nearer, in the birds' own colours; before the sun of part 5 it is dark too.

Every level that has no weather of its own gets a little haze between its far layers (`depth_haze`, on by default, never in
Klassic). Nothing is set by hand: the layers' speed says how far away they are, and the colour is that of what stands furthest
away. The canals, which are seen from above, have none.

Fire, shots, explosions, lamps and lightning light what is near them (`fire_light`, off by default). Which sprites do, in which
of their pictures, how far and in what colour is one table, `game/vapour_shines.cc`, and works in every level; below it is how
strong the light is in each level. Nothing is painted over the picture: tiles and sprites get back the colours that the level's
tint takes away, sprites most at the edge towards the light, and black stays black.

Sno has the clouds of Ynt Eggs at every height of its sky (`SKY` in `lake.c`), each strip before another of its layers, so
that they pass between the houses. In part 4 the last strip takes the place of the snow that blew there. The faint squares round
its houses are in their pictures; the mod clean-picture takes them away.

Where it snows in Sno (part 3), the level has two layers of painted snow. `flakes.c` cuts each flake out of them while the level
runs, and lets it go with the wind from where it was drawn, through small whirls. Between the two there are more of the same
flakes at Klaymen's distance: those are grains, so platforms stop them, they bounce off sprites, gather in dips, and a gust
takes them away again.

`deep_places` (off by default) does the like for other levels: the ribbons of smoke in Worm Graveyard, mist between the
clouds of Monk Rushmore (parts 1, 2, 3, 6), whose strips now move with the camera, the nearer the more, and a surface
for the sludge of the hot dog factory (parts 1, 3, 4), with a smog on it. What runs out of
the pipes there takes the colour of the sludge. The speed and the colour of layers are settled when a part begins, so a
change of this setting shows in full from the next part on. In Monkey Shrines the pool behind the path gets waves (parts
1, 2) and the painted falls run, with spray at their foot (3, 4). The backdrop of Worm Graveyard has no tiles where it is
dark; behind them is its own darkest colour now, not black, so that the gaps do not show.
