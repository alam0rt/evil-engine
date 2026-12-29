#!/usr/bin/env python3
"""A PlayStation disc to try a map of a mod on.

    PORT_BAKE=FOLDER skullmonkeys                                   writes the maps as they would be on the disc
    tools/psx_disc.py IMAGE FOLDER FALL WEED NEW                    puts FALL in the place of WEED's first parts

IMAGE is the European disc (SLES-01090) with 2048 bytes a sector, and is only read. NEW is a copy of it in which that
level begins with the map; its parts that had to go for that are the map as well. The level has to be the map's host
(own_stage.h): the map relies on its sounds, and on the sprites in its level file. To play it: psx_build.py, and the
mod with its psx/.

It only fits if the level's parts together are as large as the map, and level and map together not larger than what the
game has room for; both are checked.
"""
import argparse
import os
import shutil
import struct
import sys

SECTOR, ENTRY, HEADER = 2048, 0x70, 4096
MOST = 1083488              # the largest that the original has in memory while playing: HEAD
SOUNDS = (601, 602)


def items(data):
    n = struct.unpack_from('<I', data)[0]
    return [(k, data[at:at + size]) for k, size, at in (struct.unpack_from('<3I', data, 4 + 12 * i) for i in range(n))]


def pack(parts):
    at, table, body = 4 + 12 * len(parts), struct.pack('<I', len(parts)), b''
    for number, data in parts:
        table += struct.pack('<3I', number, len(data), at + len(body))
        body += data + bytes(-len(data) % 4)
    return table + body


def lighter(play):
    """The map with layers that take less memory while playing.

    The game has three kinds of them (World::MakeLayers). A large one takes 23 KB whatever is in it, a middling one 32
    bytes for a tile, but that only is for up to 357 tiles, not further down or right than 128, and if it repeats, only
    with a period of 64. Ours repeat for the PC's wide pictures. The console's is 320 wide, so as many columns as the
    camera can come to see will do, without repeating."""
    parts = dict(items(play))
    width = struct.unpack_from('<h', parts[100], 8)[0]
    layers, cells, heap = bytearray(parts[201]), [c for _, c in items(parts[200])], 0
    for i in range(len(cells)):
        at = i * 92
        left, top, wide, high, w, h, _, count = struct.unpack_from('<7hH', layers, at)
        scroll, speed = struct.unpack_from('<i', layers, at + 16)[0], struct.unpack_from('<h', layers, at + 24)[0]
        from_right, from_bottom, repeat_x, stretch = (layers[at + o] for o in (28, 29, 34, 35))
        down = repeat_x or stretch                          # the names are the wrong way round in the game
        across = struct.unpack_from('<H', layers, at + 36)[0]
        rows = [cells[i][r * wide * 2:(r + 1) * wide * 2] for r in range(high)]
        if across and not down and not speed and not from_right and not left and w == wide:
            seen = 320 + (scroll * (width * 16 - 320) >> 16) + 8        # 8: when it shakes
            columns = (seen + 15) // 16
            new = [(r * (columns // wide + 1))[:columns * 2] for r in rows]
            n = sum(r[c:c + 2] != b'\0\0' for r in new for c in range(0, len(r), 2))
            if n <= 357 or columns < wide:
                rows, wide, w, across, count = new, columns, columns, 0, n
        if not across and not down and not from_bottom and count <= 357 and w <= 128:
            h = min(h, 128)
        cells[i] = b''.join(rows)
        struct.pack_into('<7hH', layers, at, left, top, wide, high, w, h, _, count)
        struct.pack_into('<H', layers, at + 36, across)
        if not struct.unpack_from('<H', layers, at + 40)[0]:
            middling = count <= 357 and w <= 128 and h <= 128 and not across and not down
            heap += count * 32 + 1056 if middling else 23000
    print(f'{len(cells)} layers, about {heap // 1024} KB for them')
    parts[200], parts[201] = pack(list(enumerate(cells))), bytes(layers)
    return pack(list(parts.items()))


def sectors(size):
    return (size + SECTOR - 1) // SECTOR


def find_blb(f):
    """Where GAME.BLB begins, in bytes."""
    f.seek(16 * SECTOR)
    volume = f.read(SECTOR)
    if volume[1:6] != b'CD001':
        sys.exit('that is not an image with 2048 bytes a sector')
    place, size = struct.unpack_from('<I', volume, 158)[0], struct.unpack_from('<I', volume, 166)[0]
    f.seek(place * SECTOR)
    folder, at = f.read(size), 0
    while at < size:
        if not folder[at]:
            at = (at // SECTOR + 1) * SECTOR
            continue
        if folder[at + 33:at + 33 + folder[at + 32]].split(b';')[0] == b'GAME.BLB':
            return struct.unpack_from('<I', folder, at + 2)[0] * SECTOR
        at += folder[at]
    sys.exit('there is no GAME.BLB on it')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    for name in ('image', 'folder', 'map', 'level', 'new'):
        ap.add_argument(name)
    args = ap.parse_args()
    if os.path.exists(args.new) and os.path.samefile(args.image, args.new):
        sys.exit('the new image has to be another file')
    with open(args.image, 'rb') as f:
        blb = find_blb(f)

        def read(sector, count):
            f.seek(blb + sector * SECTOR)
            return f.read(count * SECTOR)
        header = bytearray(read(0, HEADER // SECTOR))
        level = next((i for i in range(26) if header[i * ENTRY + 0x56:i * ENTRY + 0x5A] == args.level.encode()), None)
        if level is None:
            sys.exit(f'there is no level {args.level}')
        entry = bytearray(header[level * ENTRY:(level + 1) * ENTRY])
        parts = entry[14]
        tiles_at, tiles_n, map_at, map_n = (list(struct.unpack_from('<7H', entry, o)) for o in (0x1E, 0x2C, 0x3A, 0x48))
        host = dict(items(read(tiles_at[0], tiles_n[0])))
    with open(f'{args.folder}/{args.map}.tiles', 'rb') as f:
        tiles = items(f.read())
        if 601 not in dict(tiles):
            tiles += [(n, host[n]) for n in SOUNDS if n in host]
        tiles = pack(tiles)
    with open(f'{args.folder}/{args.map}.map', 'rb') as f:
        play = lighter(f.read())
    second = struct.unpack_from('<I', entry, 8)[0]
    room = sum(tiles_n[:parts]) + sum(map_n[:parts])
    need = sectors(len(tiles)) + sectors(len(play))
    print(f'{args.map}: tiles {len(tiles) // 1024} KB, map {len(play) // 1024} KB; {need} of {room} sectors; '
          f'{(second + len(play)) // 1024} of {MOST // 1024} KB while playing')
    if need > room:
        sys.exit('it is larger than the level')
    if second + len(play) > MOST:
        sys.exit('it is larger than what the game has room for')
    first = tiles_at[0]
    end = first + need
    for i in range(parts):
        if i and min(tiles_at[i], map_at[i]) >= end:
            continue                        # this part is still whole
        tiles_at[i], tiles_n[i], map_at[i], map_n[i] = first, sectors(len(tiles)), first + sectors(len(tiles)), sectors(len(play))
        struct.pack_into('<H', entry, 0x10 + 2 * i, (second + len(play) + 31) // 32)
        print(f'{args.level} part {i + 1} is {args.map} now')
    for o, values in ((0x1E, tiles_at), (0x2C, tiles_n), (0x3A, map_at), (0x48, map_n)):
        struct.pack_into('<7H', entry, o, *values)
    whole = max(struct.unpack_from('<I', entry, 4)[0], second + max(sectors(len(tiles)), sectors(len(play))) * SECTOR)
    struct.pack_into('<I', entry, 4, whole)
    header[level * ENTRY:(level + 1) * ENTRY] = entry
    shutil.copyfile(args.image, args.new + '.part')
    with open(args.new + '.part', 'r+b') as f:
        for at, data in ((0, header), (first, tiles), (first + sectors(len(tiles)), play)):
            f.seek(blb + at * SECTOR)
            f.write(data + bytes(-len(data) % SECTOR))
    os.replace(args.new + '.part', args.new)


if __name__ == '__main__':
    main()
