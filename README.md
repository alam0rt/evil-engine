# Evil Engine

[![The game as it was in 1998, and the same moment with everything on](https://alam0rt.github.io/evil-engine/swipe.gif)](https://alam0rt.github.io/evil-engine/)

**[Before and after: swipe between the two](https://alam0rt.github.io/evil-engine/)**, and how it is done. (`tools/make_gallery.py` makes that page again.)

<img width="1619" height="725" alt="image" src="https://github.com/user-attachments/assets/fdb5393c-c27b-45f2-b2d3-f055404269db" />

<img width="956" height="944" alt="lighting" src="https://github.com/user-attachments/assets/4beb7038-b2aa-4d6a-a2c9-3b19a300bced" />



Skullmonkeys (PlayStation, 1998) as a program for the PC. **It does not contain the game: you need
your own disc.** Drop an image of it on the window, and it plays.

This is an alpha, for Linux.

- **Klassic** is the game as it was. **ReSkullpted** and the options add to it: a wide view, smooth motion,
  a better camera, saved games, replays and ghosts, a level editor, your own pictures and sounds
  from a folder, white phantoms of your deaths and more.
  Each is a mod in [mods/](mods/README.md), and can be left out.
- The European, French, German and US discs play. The Japanese one does not yet, but maps can use what is on it.

## Playing

Take `evil-engine-linux.tar.gz` from the releases, unpack it, start `skullmonkeys`, and drop a disc image on the
window: `.bin`, `.cue`, `.iso` or `.img`. A raw image (`.bin`) is best, an `.iso` lacks part of the sound. It takes some seconds and
500 MB, and the image is not needed after that.

Arrows or WASD move, Space jumps, Left Shift runs, Left Ctrl shoots, Enter is Start and F11 the full screen. A controller
works as soon as it is plugged in.

The program is a 32-bit one. SDL is inside, but the system has to have the 32-bit C library, OpenGL driver
and PulseAudio library (also with PipeWire); Steam needs them too. Without the first it says "No such file or directory", without the
second that OpenGL, EGL or `libGL.so.1` cannot be loaded, and without the third there is no sound:

    Debian, Ubuntu    sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install libc6:i386 libgl1:i386 libgl1-mesa-dri:i386 libpulse0:i386
    Fedora            sudo dnf install glibc.i686 mesa-libGL.i686 mesa-dri-drivers.i686 pulseaudio-libs.i686
    Arch              sudo pacman -S lib32-glibc lib32-mesa lib32-libpulse        # with [multilib] enabled in /etc/pacman.conf

All keys, settings, saves and languages: [port/README.md](port/README.md).

## Known problems

- Linux on Intel and AMD only. Windows is planned.
- It is a 32-bit program. A 64-bit one can be built from the source, but is not what is tested the most.
- Replays play the same only with the version of the program that recorded them. The file says which.
- Lobbies, chat and watching others were tried on one computer and with a relay, not yet between houses. There is no public
  relay or leaderboard: anybody can run one ([evil-net](https://github.com/alam0rt/evil-engine/blob/main/net/peer/README.md),
  [server](https://github.com/alam0rt/evil-engine/blob/main/net/server/README.md)).
- The game runs at the 50 steps a second of the European version, whichever disc is used.
- An `.iso` lacks a ninth of the sound of films and music, and the program fills the holes with a guess. A `.bin` has it all.
- Klassic shows 240 of the 256 lines that a European PlayStation draws.
- In Ynt Death Garden a column of light may be brighter than on a PlayStation.
- Laptops with two graphics chips use the weaker one, unless STRONG GRAPHICS CHIP is on (Options, Picture).

If it crashes or something is wrong, please [report it](https://github.com/alam0rt/evil-engine/issues) with the log file:
`skullmonkeys.log` or `skullmonkeys.old.log` in `~/.local/share/skullmonkeys/`, and after a crash
`skullmonkeys.crash.replay` too, which repeats it
([what is in it](port/README.md#if-something-goes-wrong)).

## Building

With Nix: `nix develop`, then

    make                  # to try things out
    make run
    make test             # checks that need no copy of the game
    make net              # evil-net beside the game, for its network page; needs cargo
    make release          # as players get it
    make check-game GAME=path/to/GAME.BLB      # plays every level by chance, and again from the recording
    make check-sanitize GAME=path/to/GAME.BLB  # the same with gcc's sanitizers, see port/README.md
    make check-psx LAB=path/to/breaking-the-mold DISC=path/to/image    # which mods run on a PlayStation

Without Nix it takes CMake, Ninja, Python 3.11, gcc with 32-bit support and a 32-bit SDL2;
[debian_packages.sh](https://github.com/alam0rt/evil-engine/blob/main/tools/debian_packages.sh) has the packages for Debian.
Clang builds it too, for checks: `nix develop .#clang` and `make BUILD=build-clang`, or `make CC32=clang BUILD=build-clang`.
GitHub only does the quick checks and the release; what plays the game is run at home.

## Where the code comes from

| | |
|---|---|
| `src/cxx`, `include`, `symbol_addrs.txt` | The game's own code, reconstructed in C++ from the program on the disc until it compiled to the same bytes. No original source was used. Made in [breaking-the-mold](https://github.com/alam0rt/breaking-the-mold); **copied, never changed here**. `GAME_SOURCE` names the commit, `tools/sync_game.py` copies a newer one. |
| `port` | What takes the place of the PlayStation: picture, sound, input, files. |
| `mods` | Everything that changes the game or adds to it. |
| `net` | Programs in Rust, for playing with others: a server for the ranked leaderboard ([README](https://github.com/alam0rt/evil-engine/blob/main/net/server/README.md)), what the game starts for lobbies ([README](https://github.com/alam0rt/evil-engine/blob/main/net/peer/README.md)), and a relay that anybody can run for players in different networks ([README](https://github.com/alam0rt/evil-engine/blob/main/net/relay/README.md)). |

Notes in the code that name files in `docs/` mean those of breaking-the-mold.

The Godot project that was here before is on the branch `legacy`.

This is a fan project, and has nothing to do with the makers of Skullmonkeys or the owners of its rights.
