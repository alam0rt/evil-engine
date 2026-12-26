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

C++ definitions are weak. A C function of the same name in `port/decomp` wins.
Delete the C function to switch to the C++.

`patches.py` lists the few lines of src/cxx that the port needs different. The
translator puts them in, and stops if a line is no longer found.

`extra/` has C++ that only the port has (`load_game.cc`: the page with the saved
games). It is written against the headers in `src/cxx` and translated the same way,
but its definitions are ordinary ones, so they win too. A new class there needs a
vtable written out, and an `@symbol` line in a comment for each compiler name.

## Checks

- `check_layout.py` (in breaking-the-mold, which has the old compiler): every class size and field offset, cc1plus against the host.
- `check_functions.py BINARY`: functions whose name got lost and that link to
  zeroed memory. Run it after renaming; the demos do not reach them all.
- `compare_runs.py OLD NEW`: plays the demo of all 20 levels in two builds and
  compares RAM after each frame. Use the default 400 frames; crashes were missed
  at 40. Demos do not reach every function, bosses in particular.
  The usual build will do, with `SDL_VIDEODRIVER=offscreen PORT_FAST=1`; `PORT_AUTOINPUT` gives both the same buttons.

## C that stays in port/decomp although C++ exists

| Function | Reason |
|---|---|
| `World_LoadHeader` | Calls the port's own hooks |
| `gfx/render_core.c`, `gamecd/` | Replace console hardware: screen, sound, CD |
| `WarpedGrid_Draw` | Framebuffer offset differs |
| `tilemap_scroll`, `SmallGrid_Draw`, `MidGrid_Draw` | The console's packets: `setlen` writes into the top byte of a link, which is a whole pointer here; offsets below 0 are written with 0x8000 taken off, and the port takes them as they are; the second picture is 256 lines down; the wide view. Not studied one by one |
| `tilemap_prims` | The `MidGrid` constructor relies on two stack arrays being adjacent |
| `layer_render_ctx`, `sound/InitSPUDefaults.c` | None: the memory is the same without them in 300 steps of levels 2, 5, 8, 13 and 17. To be deleted |
| `tile_vram` | The same but for one unused byte in each `AnimatedPalette`: the C writes `active` (offset 0x14) as 16 bits, and so clears the byte after it |
