#!/bin/sh
# What `make release` needs on Debian 12, for GitHub and for a container on one's own computer:
#   podman run -it --rm -v "$PWD":/src -w /src debian:12 sh -c 'tools/debian_packages.sh && make release'
# With the name of another compiler, clang, that too.
set -e
dpkg --add-architecture i386
apt-get update -q
i386=$(printf '%s:i386 ' libgl-dev libegl-dev libgles-dev libegl1 libgl1-mesa-dri libudev-dev libdbus-1-dev \
    libx11-dev libxext-dev libxcursor-dev libxi-dev libxrandr-dev libxss-dev libxfixes-dev \
    libwayland-dev libxkbcommon-dev libdecor-0-dev libasound2-dev libpulse-dev)
# shellcheck disable=SC2086
DEBIAN_FRONTEND=noninteractive apt-get install -qy --no-install-recommends ca-certificates curl git make cmake \
    ninja-build python3 pkg-config binutils gcc-multilib g++-multilib libwayland-bin wayland-protocols $i386 \
    ${1:+"$1" libclang-rt-dev}
