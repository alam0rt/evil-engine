#!/bin/sh
# tools/build_sdl.sh FOLDER -- a 32-bit SDL to link into the program, for releases.
# What a player's system has for picture and sound (X11, Wayland, PulseAudio, ALSA ...) is
# found when the game starts, but its headers are needed here. CC may name the compiler.
set -e
VERSION=2.32.10
SHA256=5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165
[ -n "$1" ] || { sed -n 2,4p "$0"; exit 2; }
mkdir -p "$1"
to=$(cd "$1" && pwd)
[ -f "$to/lib/pkgconfig/sdl2.pc" ] && exit 0
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
curl -fsSL -o "$work/sdl.tar.gz" "https://github.com/libsdl-org/SDL/releases/download/release-$VERSION/SDL2-$VERSION.tar.gz"
echo "$SHA256  $work/sdl.tar.gz" | sha256sum -c -
tar xzf "$work/sdl.tar.gz" -C "$work"
# Debian keeps what describes the 32-bit libraries here.
export PKG_CONFIG_PATH="${PKG_CONFIG_PATH:-/usr/lib/i386-linux-gnu/pkgconfig}"
cmake -S "$work/SDL2-$VERSION" -B "$work/build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="${CC:-gcc}" -DCMAKE_C_FLAGS=-m32 -DCMAKE_ASM_FLAGS=-m32 -DCMAKE_CXX_FLAGS=-m32 \
    -DCMAKE_INSTALL_PREFIX="$to" -DCMAKE_INSTALL_LIBDIR=lib \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST=OFF
cmake --build "$work/build"
cmake --install "$work/build" >/dev/null
