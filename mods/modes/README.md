# Modes

Other ways to play a map of one's own. Which one a map has is in its file, so it goes with the map wherever that goes.

To make one: Custom Game → the maps → level editor → **9 Make** → *Played*: `Shooter`. The arrows go through all modes and back to
"as its level". **3 Things** then has the mode's own things under *Foes*, and **7 Map** says what is wrong for that mode.

## Shooter

Seen from above, in Finn's tiles. The picture moves up by itself, and Klaymen flies in it: the direction buttons steer, jump or
shoot (held) fires. Five hits, which a bar like that of the bosses shows. Who is caught between a wall and the edge of the picture is lost; walls push him aside where there is a way.
The exit is at the top.

| Foe | Hits | What it does |
|---|---|---|
| red ship | 2 | aims at him |
| green ship | 4 | a fan of five |
| violet ship | 6 | rings, each turned a little further |
| monkey | 1 | waits, takes aim once, and dives |
| robot | 10 | spirals |
| blimp | 5 | stays at the top for a while and drops bombs |
| mine | 3 | bursts into ten bullets when it is shot |
| Klogg in his machine | 40 a meeting | the picture stands still until he is gone |

Klogg has one life for all his meetings in a map. With each he loses his share and makes off, and the less he has left, the worse he is. The last time the
machine breaks. A map can have as many meetings as one likes; one made by chance has up to three, the last at the top.

| Treat | What it does |
|---|---|
| green orb | one more shot at once, up to four; a hit takes one away |
| arrows | shoots faster, twice |
| phoenix | birds that find their own way, twice |
| hamster | one hit back |
| Universe Enema | no bullets any more, and 12 hits for everyone in the picture |

Every tenth foe leaves one, always in the same order. With a new life he begins with one shot again.

Behind the canal is the way of FREE FALL the other way round (`game/shooter_sky.cc`): evening clouds with lightning, the blue edge of the air, stars
and moons, with the light of `vapour` if that is there. It goes by the height in the map. No picture is drawn larger than it is on the disc.

A foe begins when the picture comes to its place. With a path (as for platforms) it flies along that, without one it does what is said above. What flashes hurts; what does not flash is clay.

## The file

`map play shooter`, and `map format 2`. Versions that know no modes refuse format 2 and say that the map is newer; one that lacks only this mode
names it. Maps without a mode stay format 1, byte for byte. The mode is part of the sum by which best times and replays know a map.

## Another mode

1. A `PlayMode` (level-editor's `include/play_mode.h`): its word, name, tiles, things, check and maker. Add it in `pc/modes_pc.c`. That is all
   for the editor, the list of maps, and the file.
2. Its player, in `game/`: `mode_player()` returns it for `own_play()`. In a map seen from above it has to be a `Glide`, as other mods expect.
3. Its things are layer 3, types from `PLAY_THING` on; `mode_thing()` keeps them from the original's list.
4. A line in `MODES` of `tools/check_modes.py`.

`game/` keeps to what a PlayStation can do: whole numbers, fixed pools (160 bullets), pictures of the disc. It is not built for it yet.

For tests: `PORT_MAP=file.smm` plays a map, `PORT_SHOOTER_PILOT=1` flies by itself (2 = presses nothing), `PORT_TRACE_SHOOTER=1` tells how it goes.
