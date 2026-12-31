# Mods

Everything that changes the game or adds to it. The repository has three layers, and
each one only knows about those above it:

| Layer | Where | What it may do |
|---|---|---|
| Original | `src/` | Matches the disc byte for byte. A copy from breaking-the-mold, never changed here. |
| Port | `port/` | What is needed to run on a PC: picture, sound, input, files. It plays as the original does. |
| Mods | `mods/<name>/` | Everything else. |

The port has empty hooks (`port/include/port_hooks.h`) and does not know who fills them.
**evil-engine** does: it is the mod that all others are built on, and gives them settings,
keys and a say in each frame (`evil-engine/include/evil.h`).

| Mod | What it does | Keys |
|---|---|---|
| `evil-engine` | what the others need; goes straight to the menu (`skip_intro`); saved games only, without passwords (`passwords`) | |
| `wide-view` | wide windows show more of the level; zooming out | F10, F6 |
| `smooth-motion` | pictures between two steps of the game; far layers glide by less than a pixel | F7 |
| [`level-editor`](level-editor/README.md) | changes a level while playing; makes whole maps, by hand or by chance, and shares them as `.smm` files | F8 |
| [`own-files`](own-files/README.md) | your own pictures, sounds and tiles from a folder, and mods that are only files | |
| `modern-feel` | Klaymen moves like in a modern platformer | F9 |
| [`weapons`](weapons/README.md) | choose a special weapon and use it with one button; the chosen one is shown in the corner | F, 1 to 4, wheel |
| [`splits`](splits/README.md) | tells speedrun timers such as LiveSplit what happens in the game (off by default) | |
| `better-enemies` | fixes in how the enemies behave | |
| [`evil-mode`](evil-mode/README.md) | no checkpoints, and a death takes you to the first level; a box at New Game | |
| `camera` | a smoother camera that stays calm while Klaymen jumps and turns | |
| `better-water` | reflections with waves, which answer to what lands in the water; the lava lamp and the slime falls bend without kinks; water in the canals where Klaymen swims with Finn (off by default) | |
| [`vapour`](vapour/README.md) | interactive smog in Soar Head Part 1, with PC and PSX styles, and smoke and shimmering air over what burns; its engine is there for other places | F3 |
| [`filters`](filters/README.md) | another look for the whole picture: true colour, vivid, old TV, silent film, ASCII, terminal, pocket, comic, pencil (off by default) | F2 |
| `clean-picture` | walls with depth without bends and steps in their light; soft shadows; whole echoes in the 1970's; Klaymen and enemies fade from the light of one place to the next; no faint squares around see-through backdrops | |
| `better-sound` | sound effects with more of their high tones; quieter and duller from above, below and beyond the picture, and never in one ear only; echoes indoors; for headphones, a little later in the far ear (off by default) | |
| `records` | counts what happens in each stage, and keeps the best results | |
| `replays` | records the buttons of every run, and shows the quickest ones again; F5 starts a stage once more | |
| [`network`](network/README.md) | lobbies in the same network or over the internet, with chat, and watching each other play; a ranked leaderboard. Nothing goes out before a page is opened or SEND MY RUNS is set | |
| `phantoms` | white phantoms of how you died, and messages left in the levels; off by default, in Klassic too | |
| `title-menu` | one menu, over a ride through the levels and when a level is paused | |
| [`modes`](modes/README.md) | other ways to play a map of one's own: a shooter seen from above | |
| `arena` | SPACE ARENA, a map of its own in Custom Game, made from the disc's pictures | |
| `atmosphere` | FREE FALL, a map from space down through the clouds, in Custom Game | |

## Builds

```bash
make                                # the port with all mods
make MODS=none                 # the port by itself
make MODS=title-menu,wide-view # these, and what they need
python3 mods/mods.py graph          # what needs what
python3 mods/mods.py new my-mod     # a mod to start from, which builds as it is
python3 mods/mods.py check          # do all changes to the game's code fit? Takes no time
```

### On a PlayStation

`make check-psx` compiles each mod into the original program, with the compiler that gives the original byte for
byte, and plays the demo and first level in PCSX-Redux. The supported mods are `evil-engine`, `better-enemies`,
`camera`, `modern-feel`, `vapour`, `weapons`, `title-menu` and `evil-mode`. Building all eight enables Evil Mode for every run.
These checks use emulation. They have yet to be repeated on a console.

Use a built breaking-the-mold tree and its development shell. Put `cpp`, the lab's
`mipsel-unknown-linux-gnu-` binutils and PCSX-Redux on PATH. The old compiler needs 32-bit executable
support. Even with `-no-ui` the emulator needs graphics. Pass `--emulator /absolute/path/to/wrapper`
if your system needs a graphics wrapper. Software rendering with `LIBGL_ALWAYS_SOFTWARE=1` also works here.

    python3 tools/check_psx.py LAB --disc PAL.iso --mods vapour,all --levels 3 11 18
    python3 tools/psx_gallery.py LAB --disc PAL.iso
    python3 tools/check_psx_menu.py LAB --disc PAL.iso

The first command compares the first part of each selected level against the original using the same
controller input. The step count includes disc loads. With all mods enabled, a death in the Garden
returns the player to the Science Center and the extra load trips the 3% slowdown check. Use
`--mods vapour` to measure the graphics alone. The second command needs FFmpeg with libx264 and libwebp. It makes local previews in
`build/psx-gallery` for Soar Head and the Castle. Stock PSX is on the left and PSX Vapour on the right.
Both use the PAL picture and the same level entry. The capture checks player and camera positions on
every step. The PC gallery and its publish command stay separate.

- A mod can supply `psx/patches.py` in place of its usual `patches.py`. Set `psx_game` in `mod.toml` to
  list the files from `game/` that the console needs. Omitting the key includes them all. An empty list includes none.
- `psx/*.cc` has what `pc/*.c` does on the PC, and takes the place of a file of the same name in `game/`.
- With `title-menu`, hold **Select** and press **Up** on the title screen or once paused.
  The panel lists the linked mods. **Cross** switches Vapour on or off when present. **Select** goes back.
  This setting lasts until reset. Other mods stay on. The third command tests both menu paths.
- `evil_<mod>_event()` hears what happens in the game.
- The mods are compiled by gcc 2.7.2: no designated initialisers, no C++ of today. No floating point either.
- The memory is the console's; what a mod takes, the game has less. The check says how much.

## What a mod consists of

```
mods/<name>/
  mod.toml       description, builds ("pc", "psx"), needs (other mods), needs_pc (needed on the PC only)
  patches.py     its changes to the game's code: PATCHES and the HEADERS they use
  include/       headers
  game/*.cc      C++ like the game's own, translated with it (port/cxx/README.md)
  pc/*.c         C for the PC only
  psx/*.cc       C++ for the PlayStation only
  build.cmake    options for the compiler, for single files of pc/
```

- All parts but `mod.toml` are optional, except that a C file defines the mod's
  `EvilMod`: `evil_modern_feel` for `modern-feel`.
- `needs_pc` is a debt, not a place to stay: it says that something of the mod is missing on the PlayStation. Whoever adds one says
  beside it what is missing there, and where it can be done it should be resolved, so that the PlayStation has it too (worked out by
  `tools/psx_build.py` beforehand, if the console cannot do it itself).
- `needs` makes a graph without circles. A mod comes after what it needs, both when the
  game's code is changed and when the hooks are called. Every mod needs `evil-engine`;
  that does not have to be written down.
- `patches.py` replaces text in a copy of `src/cxx`, never in the files themselves. The
  build stops if the text is not there as often as expected. Two mods that change the
  same line do not go together, unless one needs the other and expects its text.
- File names in `game/` must be different in all mods.
- What a C file gives the game to keep, such as a sprite or a list of tiles, comes from `port_lend()`
  (`port/include/game_ptr.h`) and not from `malloc()`: a 64-bit build keeps no other pointers.
- A setting with a label is in the options of the title menu by itself.
- A mod that is off changes nothing. The settings of mods that are not in a build stay
  in the settings file.

## What happens in the game

Set `.event` in the mod's `EvilMod` to be told when a stage starts or is left, of every step, and
when Klaymen jumps, bounces, lands, is hurt, dies, picks something up, uses something or finds a
secret, and when an enemy is beaten. It needs no change to the game's code, and any number of
mods can listen. `evil-engine/include/events.h` lists them. `PORT_LOG_EVENTS=1` logs them.

```c
static void event(const EvilEvent *e) {
    if (e->what == EVIL_ENEMY_BEATEN) port_log("one less, at %d,%d", e->x, e->y);
}
const EvilMod evil_my_mod = { .name = "my-mod", .event = event };
```

## Files

What a mod keeps for the player it writes with `safe_open` and `safe_close` (`port/include/port_files.h`), so that a
full disk or a power failure does not cost the old file. They wait for the disk: not while something moves. Folders are
made and listed with what is in there too.

## Instead of what is on the disc

A mod that has something to put in the place of a part of a stage, a sprite or a sound lists a layer in
`EvilMod.layers` (`evil-engine/include/assets.h`). It needs no change to the game's code. The game's request goes
through all of them, from the lowest to the highest: disc, code of a mod, files (`own-files`), maps, the level editor.
The dust of `modern-feel`, the maps of `arena` and `atmosphere` and the stage files come in this way.
`PORT_LOG_ASSETS=1` logs who gave what.

## Klassic, ReSkullpted and custom games

New Game asks for one of the first two (`evil-engine/include/play.h`). Klassic is the game as on the
PlayStation: all that changes how it plays or looks is off. A mod asks `evil_classic()` for that
where it asks its own setting; `EvilMod.rule` must return 0 then. In a ReSkullpted game the settings
of the mods have values that belong to it, and the player's own come back afterwards. A setting says
which with `.play`, and has `.locked = evil_locked`:

| `.play` | in ReSkullpted | where it is shown |
|---|---|---|
| `EVIL_PART` | on | Custom Game |
| `EVIL_BOX + n` | a box at New Game, off at first; the number is in the saves | New Game, Custom Game |
| `EVIL_FIXED` | as in a new settings file | Custom Game |
| 0 | the player's own | Options |

A setting that only changes the picture says so with `.looks = 1`. Options, Check Mods tests that
promise (mods/replays), so nothing in the game may depend on it: no rand(), no entity, no memory of
the game.

What changes how the game plays is a box, not a part. `classic = 1` in the settings (All As In
Klassic) does the same for custom games. Tests are neither: there the settings count as they are.

## Replays

A run is recorded as its buttons, and has to come out the same when it is played again
(`mods/replays/README.md`). So a mod that changes the game does not go by the clock, by what is
drawn, or by what it remembers of the stage before: forget that at `EVIL_STAGE_START`. An address is no
sign that something is the same as before; the next Klaymen is often made where the last one was.
`tools/check_replays.py port/build/skullmonkeys` tries it in many levels.
What counts things leaves out events with `e->watched`: a replay is being shown.

## Official runs

`mods/records` marks a stage that was finished with everything as in the original. A mod with a
`rule` counts against that by itself. One that has none, but does make a difference, sets
`EvilMod.unofficial`: the wide view and the calm camera do, because things begin when they come
into the picture. `mods/mods.py check` wants one of these for every setting with `.play`, or `.looks = 1` (tried by
`tools/check_replays.py`), or `controls = ["my_setting"]` in `mod.toml`: only another way to ask for the same.
"It only changes the picture" has to be tried: the same input for 1000 steps with
the setting on and off, and the events (`PORT_LOG_EVENTS=1`) and the state of the game have to be
the same. On 2026-12-25 that was so in levels 2, 3, 6 and 13 for clean picture, better water without
the canals, and smooth motion.

## Checking

`PORT_CC=... python3 tools/check_mods.py` builds the port without mods, with all, and with
each one alone, and plays the same input through all of them with the mods off. In every step all of
the game's memory, its chance and its sounds have to be the same, and so do the pictures. It says in which
step something differs, and where; and it spoils a copy of the game, to see that it would notice.
`--only my-mod` leaves out the other mods by themselves.
