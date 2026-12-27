# Matched C++ in the PC port

The port compiles `src/cxx/*.cc`, the C++ that matches the ROM, without changing
those files. `translate.py` writes a host version of each file into the build
directory, because gcc 2.7.2 for MIPS and a current i386 compiler disagree about:

- member pointers: the game stores `{s16 delta, s16 index, function}`, 8 bytes;
- the vtable pointer, which old gcc puts at the end of the class that introduces
  the first virtual function, and the layout of the tables themselves;
- constructor and destructor names, and the flags argument destructors take;
- narrow results: C callers often declare a `u8` or `s16` function as `s32`.
  MIPS code extends the value; i386 leaves the rest of the register undefined, so
  such functions get a wrapper that returns `s32`.

Register pins are dropped. `psx_abi.hh` holds the types and calls the translated
code uses, `support.cc` the few functions it needs.

## Which body is used

There is one body of each function in the program. What the port has instead of the game's own is in the list
`REPLACED` in `patches.py`, with the reason, and the translator leaves it out. These all stop the build:

- a function in the list that the file does not have (the translator);
- one that is in the program twice, because the list does not name it (the linker: `multiple definition`);
- one that is called and nowhere in the program, C or C++, function or variable (`undefined reference`).

A mod changes a function with its `patches.py` instead; inside one of the list that no longer fits, and stops too.
Only names that the C library also has can go wrong silently: `tools/check_build.py` looks for those.

`patches.py` lists the few lines of src/cxx that the port needs different. The
translator puts them in, and stops if a line is no longer found.

`extra/` has C++ that only the port has (`load_game.cc`: the page with the saved
games; `game_boot.cc`: what `patches.py` adds to `main()`; `wide_layers.cc`: the wide and
zoomed view). It is written against the headers in `src/cxx` and translated the same way,
and what it has in place of the game's functions is in `REPLACED` too. A new class there needs a
vtable written out, and an `@symbol` line in a comment for each compiler name.

## Checks

- `check_layout.py` (in breaking-the-mold, which has the old compiler): every class size and field offset, cc1plus against the host.
- `compare_runs.py OLD NEW`: plays the demo of all 20 levels in two builds and
  compares RAM after each frame. Use the default 400 frames; crashes were missed
  at 40. Demos do not reach every function, bosses in particular.
  `PORT_AUTOINPUT` gives both the same buttons.
- `tools/trace_map.py BINARY > MAP`: with `PORT_TRACE_MAP=MAP` a memory dump (`port/spec/port_trace.c`) has the
  PlayStation's pointers to functions and variables, to compare it with one from there.

## What still replaces C++

None of it is in `port/decomp`:

| Function | Reason |
|---|---|
| `PlayMovieFromCD` | The original waits for the drive and the console's film decoder sector by sector. The port has its own decoder and reads ahead |
| `PlayMovieFromBLBSectors`, `DisplayLoadingScreen` | They unpack with the same decoder, and wait in a loop of their own for time to pass; here SDL has to run meanwhile. With these three, `port/spec/films.c` is in place of the whole `movie.cc` |
| `OptionsMenu`'s constructor, `PlayerState::LevelDone` | `extra/load_game.cc`: "Load game", and saving on the results screen |
| `CdSeekWithRetry` | Left out: nothing calls it, and it needs the drive |

What else is C in `port/decomp`:

- `boot/`: the static `GameState`, which the PlayStation's start-up code makes, and a variable outside its program.
- `blbacc/DecodeRLESpriteCore.c`, `mem/`: assembly in the original, and not in `src/cxx`.
- `data/`: generated tables.
