# Skullmonkeys PC port (`port/`)

What takes the place of the PlayStation: its libraries for picture, sound, input and disc
(`spec/`), what it adds to the game (`decomp/`), and the lines of the game that are different on a PC (`cxx/patches.py`).
How it began: [pc-port.md](https://github.com/alam0rt/breaking-the-mold/blob/master/docs/plans/pc-port.md).

Without a player, for tests:

```bash
PORT_MAX_FRAMES=25 build/skullmonkeys                   # 25 steps, then exit
PORT_FAST=1 PORT_MAX_FRAMES=1000 build/skullmonkeys     # without waiting for the clock
SKULLMONKEYS_BLB=/path/to/GAME.BLB build/skullmonkeys   # other level data
```

## Playing

Start it, and drop an image of your disc on the window: `.bin`, `.cue`, `.iso` or `.img`.
That copies the game into the library, which takes some seconds and 500 MB. The image is
not needed after that. See "Game files and languages".

To play an image where it is, name it when starting (`skullmonkeys 'My disc.cue'`), or put it
into the `game/` folder beside the settings, which Enter opens. The line `game` in the
settings remembers it; Options, Game files can import it later.

- The European, French, German and US versions play. The Japanese one does not yet.
- GAME.BLB alone is enough to play, without music and films.
- In the repository, `disks/blb/GAME.BLB` and the images in `disks/` are found by themselves.
- `SKULLMONKEYS_DISC=path` or `SKULLMONKEYS_BLB=path` is for one run, and is not remembered.
- A test (`host_options_scripted`) never asks: without a game it ends with 1.
- An error that ends the program is written to stderr, and shown in a message box if a player can see it: not in a
  test, with `--check`, `--verify`, `--export` or `PORT_FAST`, with the SDL drivers `offscreen` and `dummy`, or without a desktop. The box names the log file.

| Key | |
|---|---|
| Arrows or WASD | move |
| Space / Left Shift / Left Ctrl | Cross (jump) / Square (run) / Circle (shoot) |
| Q, E or the wheel; 1 to 4; F | choose the last or next special weapon; choose one at once; use it ([`weapons`](../mods/weapons/README.md)) |
| Enter or Escape | Start |
| F11 or Alt+Enter | fullscreen |
| P or Pause | freeze the port (the game's own pause is Start) |
| Backspace, held | fast-forward, up to 4x |
| - and = | volume |
| F12 | screenshot, saved beside the settings file |
| Ctrl+Q | quit |

A controller works too, and can be plugged in at any time. The game also freezes
while another window has the focus.

The settings and all button bindings are in `skullmonkeys.ini`, which the first
run writes (on Linux in `~/.local/share/skullmonkeys/`; the log prints the path).
`PORT_CONFIG=path` uses another file. Quick keys that a binding also uses do both.

The results screen after each world saves the game by itself. "Load game" on the
title menu lists the saves, newest first; erasing one has to be asked for twice. There are 32 slots: a new game takes a free one, or the
oldest if none is free, and a loaded game goes on in its own. They are in
`skullmonkeys.sav`, beside the settings; `PORT_SAVES=path` uses another file. A
damaged file is renamed to `.bad`. Passwords still work, from the same page, unless a mod turns them off: evil-engine does,
and its setting `passwords=1` brings them back. Without saves there are always passwords.

A run driven by a test (`PORT_MAX_FRAMES`, `PORT_AUTOINPUT`, `PORT_CAPTURE`,
`PORT_TRACE_*`) reads no settings or saves unless `PORT_CONFIG` or `PORT_SAVES` names a file, and never
freezes for a lost focus, so that it gives the
same result everywhere. None of the port's own settings may change what the game computes.
With `PORT_NO_PICTURE=1` it has no window and draws nothing, which is many times faster if only what happens matters.

Settings, saves, records, replays and stages are written to a second file (`.new`) first, which then
takes the place of the old one (`include/port_files.h`). If that fails, on a full disk or in a folder that cannot be
written to, the old file stays as it was, the log says why, and the game goes on.

### Picture settings

For the lowest rendering cost, turn on **Options → Picture → PSX Effects** (`psx_effects = 1`,
`PORT_PSX_EFFECTS=1` in tests). It draws at 1×, uses the console mist grid in Soar Head when
Mist Light is on, and skips PC filters, enhanced lighting, distant halls, fluid smoke and decorative
water effects. It keeps your view width and game rules, including canal physics. The PC renderer still
requires OpenGL. Turn the option off to restore the individual settings. It defaults to off.

PICTURE DETAIL under Options, Picture (`picture_detail`, `PORT_DETAIL` in tests) is how many pixels are drawn for one of the game's before the picture is enlarged with
sharp edges: 2 by default, which is much less work; 0 = as many as the window has.

### Laptops with two graphics chips

The game is drawn by the chip that has the screen. STRONG GRAPHICS CHIP under Options, Picture (`strong_gpu = 1`) asks for the other
one from the next start on: several times as quick, but it uses more battery. The log says which one it is. With NVIDIA's own driver the
window is one of X11 then, also on Wayland (that needs Xwayland), and files may not be dropped on it from every file manager.
If the chip gives no picture, the game starts again without it. `DRI_PRIME` and NVIDIA's variables, if you have set them, count more.

### If something goes wrong

`skullmonkeys.log`, beside the settings, has what the program says, and where it was if it crashed.
`skullmonkeys.old.log` is that of the run before: after a crash, take it before starting twice. Send it with a report.

- In it: the version, when the program was started (UTC), the graphics driver, sound and controller by their names, the
  names and check sums of your game files, the levels played, and errors with the names of the files. After a crash
  also which functions and libraries it was in. Nothing is sent by itself.
- The home folder is written as `~`, and its name in other paths as `(user)`. Any other name of a file
  or folder stays as it is: read the file before you publish it.
- Each is 1 MB at most. When it is full, the beginning stays and the lines after it make room for new ones.
- There is none in a test, with `--check`, `--verify`, `--export` or `PORT_FAST`. `PORT_LOG_FILE=path` writes one in any case.
- `skullmonkeys.crash.replay` beside it is the run in which it crashed, up to that step, if it was in a level. It holds
  the buttons, the settings that change the game and the start of the level, and no names. Send it too. The next crash replaces it.
- A build with the sanitizers leaves crashes to them. Crashes are written on Linux only.

### Game files and languages

More discs can be dropped on the window at any time. Options, Game files lists them, and says
which one gives the levels (the base). Options, Language takes the menu pictures, loading and
result screens, credits and films from a disc in another language. Pictures inside the levels,
and the original pause page, stay those of the base. Both change at the next start.

    library/<SHA-256 of the image>.txt      the receipt
    library/objects/<SHA-256 of the file>   GAME.BLB, films, music and the program, each once

- What several discs have in common is stored once: a second language takes 250 MB.
- A receipt names the source file and its SHA-256, the `.cue`, the disc ID, and the place and
  SHA-256 of every file that was kept. Verify files compares them. That shows that nothing has
  changed since the import. "Known release" means that GAME.BLB and the program are those of a
  European, French, German or US disc.
- Dropping the same disc again repairs damaged files.
- The music is the same on all discs. If there is an `.iso` and a `.bin`, the `.bin` gives the
  films and music, as it has all of the sound.
- Japanese discs are kept, but cannot be chosen.

### Sound

- The effects have 11 or 22 thousand samples a second. What is between them is made as in the console's sound chip
  (`port/spec/spu_curve.h`), or, with the mod `better-sound`, clearer.
- Volume: everything (`volume`), and with the mods `music`, `effects` (all in the levels) and `menu_sounds`.
- `PORT_AUDIO_DUMP=path.wav` writes what is heard. Without a sound card: `SDL_AUDIODRIVER=dummy`.

### Films and music

These are only on the disc, not in GAME.BLB. If the port plays from GAME.BLB,
it looks for an image (`.bin`, `.img` or `.iso`) in the current folder, `disks/`,
`disks/pal/`, `game/` and beside GAME.BLB. Without one the films are skipped and there is no music; the loading pictures and credits still show.

- **Use a raw image (2352 bytes a sector, `.bin`) if you can.** A plain `.iso` (2048)
  has lost a ninth of the sound of every film and song: 6 of every 53 ms. The port
  fills those holes with a guess from the sound around them (`spec/xa.c`).
- Any button skips one film; Start skips the whole introduction. `films = 0` in the
  settings leaves out the films and the notices before the menu.
- At Game Over, Triangle goes on and Start ends the game, as the picture says.
- The log says which films and pictures the disc's order has at each place (`order:`), also when they cannot be shown.
- Tests show no films unless `PORT_FILMS=1`, and have no music with `PORT_NO_AUDIO=1`.
  `PORT_AUDIO_DUMP=path.wav` records what is played.

## Mods

Whatever changes the game or adds to it is a mod in `../mods`, built in unless you say
otherwise: `make MODS=none`. See [mods/README.md](../mods/README.md). F6 to F10 and the
title menu are theirs. Code in `port/` must not refer to a mod; it offers hooks
(`include/port_hooks.h`).

## Building

See [the first page](../README.md).

`make BITS=64` makes a 64-bit program, in `build64`. It needs a 64-bit SDL2, and `PORT_PKG_CONFIG_PATH` where its `sdl2.pc` is.
It plays the same game, step for step: `port/cxx/README.md` says how it keeps the game's pointers in 4 bytes, and
`tools/check_same.py` compares the two. Releases, GitHub's builds and `flake.nix` are 32-bit only.

### Where a crash was

A crash in the log file is a list of places, the innermost first: `skullmonkeys+0x51691` is so many bytes from the start
of the program. With the symbols of that very program they become functions and lines:

```bash
tools/crash_names.py skullmonkeys.log skullmonkeys.debug
```

- `skullmonkeys.debug` is beside each release. For any other build of GitHub's, take it within 90 days from the run of that commit:
  `gh run download RUN -n evil-engine-linux-symbols`. For your own, name the program itself, such as `build/skullmonkeys`.
- The log and the symbols both have the number of the build. If they differ, the tool says so and stops: the names would be wrong.
- To have the crash once more, with the same version: `skullmonkeys --verify skullmonkeys.crash.replay` plays the run without a window,
  as fast as it goes. If it ends well, the cause is not in the game's steps: the graphics, the sound, a setting that is only
  for the looks, or a stage or files of the player's own, which the run does not hold.
- For gdb, put `skullmonkeys.debug` beside the program.
- "perhaps by" is a guess: the list above it ended early, as in a library that does not say how its stack looks, and these
  are all the places in the program that were found on it, also old ones.
- After a call through a bad pointer the first place is that pointer, and the second the call.
- Only the main thread can describe a stack that is full.

### When a level has too much in it

The original does not check if its memory is full, and its own levels never fill it. A map made with the editor can. Then
the port lends the game half a megabyte once, to finish what it was making, and makes nothing new of the level until as
much is free again (`cxx/extra/full_heap.cc`). The log says `heap: full`. `tools/check_full.py build/skullmonkeys` tries it.

### By chance

`tools/play_random.py build/skullmonkeys` plays all parts of all levels with buttons and mods chosen by chance, mostly from
somewhere in the middle (`PORT_START_AT=n`: where thing n of the part is), and says which runs ended badly. The number of a run
says all of it, so it can be played again. `tools/check_sanitize.py ... --only random` does the same with the build below.

### With gcc's sanitizers

`make check-sanitize GAME=path/to/GAME.BLB` builds with ASan and UBSan into `build-sanitize`, and plays the
replay checks with it (each level by chance, as it was, with mods and in the wide view), and those of the player's
own files and maps. Any report is a failure. `build-sanitize/checks` has the output of
each run with the whole reports (`output.N`) and what it was started with (`run.N`). At home only, not on GitHub. `JOBS=3` keeps some of
the computer free.

To start the program by hand, take `skullmonkeys` in that folder and not the one above it: with random addresses
ASan sometimes prints without end, and whatever collects that fills the memory.

- One build has both, and in 32 bits the PlayStation's memory is at its usual address, 0x80000000.
- What the game takes from its own memory is checked too: `cxx/extra/heap_marks.cc` tells ASan what of the heap is taken, so use of
  something deleted, a write behind the end of an object, and freeing twice are reported. Each block is 16 bytes longer for it.
  What does the deleting is not in the report. Start the run again with `PORT_HEAP_WATCH=` and the address in it: that prints who
  takes and who frees that place, each time.
- The level's data, and what lies in front of the heap, are one block.
- Memory that is read before anything was written to it is not found, nor are leaks (switched off: the graphics driver has many).
- SDL and the driver are not built with it. The driver is Mesa's, if there is one: with NVIDIA's, ASan ends the program at times.
  The checks have no sound output, films, imports of discs or menus.
- Only one kind is off, `shift-base`: shifting a negative number left is how the game makes its fixed point
  numbers, and gcc defines what comes out.
