# Level editor

F8 opens the stage you are in, where you are. The game waits meanwhile.

| | |
|---|---|
| 1 Tiles | Left paints, right (or a right-drag for a block) picks up. Drag over the tiles at the side for a block too. "+Ground" copies the ground with the tiles. |
| 2 Ground | What can be stood on, walls, pits, poles and what hurts. Left paints, right picks up. |
| 3 Things | Enemies, platforms, pickups and sounds. Choose one at the side and click to add it. Drag to move, Del, Ctrl+D copies. |
| 4 Zones | Exits, wind, camera, secrets and the player's colour. Drag; the yellow corner changes the size. |
| 5 Start | Where the stage starts. |
| Wheel, middle-drag, arrows or WASD | Zoom and move. |
| G, H, L, E | Show the ground, the things, a grid; erase. |
| Ctrl+Z, Ctrl+Y, Ctrl+S | Undo, redo, save. |
| F5 / F6 | Play from the mouse / from the start of the stage. |
| F8, Esc | Back to the game, with the changes. |
| F8, or BACK TO THE MAP MAKER in the pause menu | From the game to the editor again, where you left it. |

The numbers at the side change with - and + or the wheel: Shift by 10, Ctrl by 100.

Ctrl+S writes `stages/PHRO-1.txt` beside the settings. It is text and says only what is different
from the disc, so it holds none of the game's art and can be shared. The port uses it
whenever that stage is loaded; delete it for the original. It fits every disc: the discs number the same tiles differently,
so the file names each by a check sum (`tile 5a3 1c2d3e4f`).

Things of other levels can be added too. The file then lists the sprites that this level lacks (`need sprite ...`), and they are
taken from wherever your disc, or any other in the library, has them. If none does, the game says so and plays the stage as it was.
`format 1` is the number of the format. A program that meets a higher one plays the stage as it is on the disc, says so, and does
not write over the file. Files from before this have no such lines and load as they always did; `PORT_RESAVE=folder` writes all of yours anew there.
`PORT_BAKE=folder` writes the maps that are not on the disc as they would be there, for `tools/psx_disc.py`.

 Changes that were not saved when the
program ended are in `PHRO-1.unsaved.txt`.

In a stage of the disc it cannot draw new tiles, make the stage bigger or change paths; a map of your own has its own size and paths. A new thing that follows a path
or belongs to a switch copies its number from one already in the stage.

## Maps of your own

"Maps" in the editor lists yours, starts a new one and opens one that somebody sent you; a file dropped on the window
does that too. A map is one `.smm` file in `maps/` beside the settings: text, with none of the game's art in it. It says
which stage of the disc its tiles and backdrops are from and names each tile by a check sum, so it is the same map on
every disc that has those tiles. What a disc lacks is left out, and the game says how much.

| | |
|---|---|
| 6 Platforms | Drag to draw one: it begins, goes on and ends with the right pieces. Two on one line that touch become one. Drag it, or one of its ends; N gives it another look; a right-drag rubs out. |
| 1 Tiles, Set pieces | Towers, windows, statues, all that stands about in the level whose tiles the map has. Click one and then the map; each goes to the layers the game has it in, behind him or in front. "With ground": he can stand on it. |
| 7 Map | Name, author, size, colour behind, and what the check found: click on a line to go there. |
| 8 Air | Fog, wind, what falls and clouds: twelve to begin with, and each number to change. The author chose it, so it is there whatever effects the player has on, but not in Klassic. |
| 9 Make | A map by chance: which stage it is like, how large, open over a pit or closed like a cave, how rough, how many enemies and treats. Or, with "As it is", a part of the game, to go on from. |

What he does in a map goes with the level it is made of. Made of The Amazing Drivey Finn he swims with Finn, seen from
above, and tool 6 is **Canals**: draw water and land with a brush, and the banks, corners and the walls down to the
bottom are made to fit. "The exit" goes into the water too. In such a map only mines and treats work; the check looks
for a way through the water.

**Another tileset**: at the top of tool 1, for every map and for the stages of the game. The arrows and Part change it at
once: Science Center as the castle, for one. The ground, the start, everything that lives or lies there, the zones and where
the camera stops are kept, so it plays the same step for step. Only what is drawn is made anew from the pieces of the other
level (`pc/look.c`): pieces that are as high as the floor there, walls from the inside of its walls, and some of its set
pieces on floors and in walls, never where they would look like a floor. Some levels have no piece for a slope, and then the
nearest is used.

- A stage of the game becomes a map of your own by it; the stage stays as it is. Its exits lead back to the maps.
- Back in a tileset that the map had before, all is as it was there, except where the ground was changed since. A stage of the
  game in its own tileset is the original again. Undo goes across it too.
- What you drew by hand in *other* tilesets is remembered until the map is closed. The file has the one that you see.
- Platforms can still be moved. They are then made of the new pieces.
- Canals (Finn) have the only tileset that is seen from above.

**Set pieces**: tool 1 has them beside the tiles: towers, statues, torches, whatever the level has standing about. Choose
one and click where it goes.

A flyer or a moving platform has a **way**: side to side, up and down, a circle, an eight, a swoop, or a line you draw. Drag the
white points of a drawn one. The dots are 8 steps apart, so where they are close it is slow.

The check looks for a start, a floor under it, an exit he can get to, things in walls or outside, and ways that leave the
map. It also finds what is **cut off**: a solid piece that ends in a straight line along the edges of tiles with nothing
beside it, because its other half is missing. Ends that the level itself has are fine. `PORT_CUTS=1` lists them for all
stages, also for the maps that are not on the disc (`pc/check_look.c`). A map with canals is seen from above, where walls
do end like that, so its walls are left out. More than the original PlayStation could hold is only a warning; the port has room.

"Make" and new platforms (tool 6) go by the same idea (`pc/joiner.c`, `pc/generate.c`): stones are joined where they were
joined on the disc, a thing that would be cut in half is left out, the same few pieces are not used again and again, and of
some maps that can be played the one with the fewest cuts is taken. Some levels have only pieces that were cut on the disc, so
a few cuts are left. Platforms in maps from before keep their look. The same number under "Make" may give another map than before.

A file from somebody else can hold anything, so all of it is read as if it was wrong: numbers out of range, unknown
things, bosses, paths that are not there and lines without sense are left out. `tools/check_maps.py` damages maps in
many ways and plays them, also with the sanitizers.

### The file

What `stages/*.txt` has, and first:

    map format 1
    map title SCIE 1 FLOORS
    map base SCIE 1              its tiles, backdrops, sprites and music
    map size 80 60               in tiles
    map play shooter             if it is there, the map is format 2: it has a mode (../modes), and is not played like its base
    map look CSTL 1              if it is there: tiles, backdrops and colours are from this one; ground, sprites and music from the base
    map copy 1                   made of that stage of the disc: in its own tileset it has all of its layers
    map air own 0 fog 90 high 44 what is not named is as usual
    map platform 3 8 48 48 6231  x, y, the width that was asked for, the one it got, which look; -1 = drawn by another tileset
    map canal 3 00efff00fff0     seen from above, row 3 of the cells of 4 x 4 tiles: a bit for each, 1 = water, the first is the lowest
    map path 0 96 48 4           shape (0 side to side, 1 up and down, 2 circle, 3 eight, 4 swoop, 5 line, 6 ring), width, height,
                                 half pixels in a step; for 5 and 6 the points. A thing's group is 1001 for the first one
