#!/usr/bin/env python3
"""Can FREE FALL be played to its end (mods/atmosphere)?

    SKULLMONKEYS_BLB=GAME.BLB tools/check_fall.py PORT

Following the clayballs he has to come to the ground at the Gate without dying, and twice in the same way. Pressing
nothing he has to end on the first moon, and not get further. In the map no clayball may be in a stone, and every
checkpoint has to stand on something, and nothing may be cut off (mods/level-editor/pc/check_look.c).
"""
import os
import re
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

GATE, FIRST_MOON = 16900, 1000          # his own height: 4/3 of that in pixels


def play(port, folder, name, pilot, steps):
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL='30', PORT_MAX_FRAMES=str(steps), PORT_FALL_PILOT=pilot,
               PORT_TRACE_PLAYER='1', PORT_LOG_EVENTS='1', PORT_CONFIG=f'{folder}/{name}.ini', HOME=folder, XDG_DATA_HOME=folder)
    done = subprocess.run(['timeout', '60', port], env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, errors='replace')
    log = done.stdout + done.stderr
    way = re.findall(r'plr f=(\d+) x=(-?\d+) y=(-?\d+)', log)
    return done.returncode, way, len(re.findall(r'event: died', log))


def items(data):
    return {k: data[at:at + size] for k, size, at in (struct.unpack_from('<3I', data, 4 + 12 * i) for i in range(struct.unpack_from('<I', data)[0]))}


def misplaced(port, folder):
    """What of the map is where it should not be."""
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL='2', PORT_MAX_FRAMES='60', PORT_BAKE=folder,
               PORT_CONFIG=f'{folder}/map.ini', HOME=folder, XDG_DATA_HOME=folder)
    subprocess.run(['timeout', '60', port], env=env, stdin=subprocess.DEVNULL, capture_output=True)
    with open(f'{folder}/FALL.map', 'rb') as f:
        parts = items(f.read())
    wide, high = struct.unpack_from('<2h', parts[201], 4)       # of the first layer: the ground
    cells = struct.unpack(f'<{wide * high}H', items(parts[200])[0][:wide * high * 2])
    left, top, w, h = struct.unpack_from('<4h', parts[500])
    kinds, bad, balls, flags = parts[500][8:], [], 0, 0
    for at in range(0, len(parts[501]) - 23, 24):
        x, y = struct.unpack_from('<2h', parts[501], at + 8)
        kind, layer = struct.unpack_from('<HB', parts[501], at + 18)
        if (kind, layer) == (2, 2):
            balls += 1
            if cells[y // 16 * wide + x // 16] & 0xFFF:
                bad.append(f'the clayball at {x},{y} is in a stone')
        if (kind, layer) == (10, 2):
            flags += 1
            floor = next((r * 16 for r in range(y // 16, top + h) if kinds[(r - top) * w + x // 16 - left]), 1 << 15)
            if not 10 <= floor - y <= 16:
                bad.append(f'the checkpoint at {x},{y} does not stand on the ground, which is at {floor}')
    del env['PORT_BAKE']
    said = subprocess.run(['timeout', '60', port], env={**env, 'PORT_CUTS': '1'}, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT).stdout.decode(errors='replace')
    if 'cuts: FALL 1:' not in said:
        bad.append('the check for what is cut off did not run')
    bad += re.findall(r'cut: (FALL .*)', said)
    return bad if balls and flags else ['the map has no clayballs or no checkpoints']


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    port = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(3) as pool:
        first, again, still = pool.map(lambda a: play(port, folder, *a), (('first', '1', 4000), ('again', '1', 4000), ('still', '2', 1500)))
        bad = misplaced(port, folder)
    if any(r[0] or not r[1] for r in (first, again, still)):
        sys.exit(f'it does not run: exit {first[0]}, {again[0]}, {still[0]}')
    deepest, moon = (max(int(y) for _, _, y in r[1]) for r in (first, still))
    if first[2] or deepest < GATE:
        bad.append(f'following the clayballs he dies {first[2]} times and comes to {deepest} of {GATE}')
    if first[1] != again[1]:
        bad.append('the same buttons are not the same game')
    if still[2] or moon > FIRST_MOON:
        bad.append(f'pressing nothing he dies {still[2]} times and comes to {moon}')
    down = next((int(f) for f, _, y in first[1] if int(y) >= GATE), 0)
    print('\n'.join(bad) or f'free fall: down in {down} steps without dying, twice the same; pressing nothing he stays on the first moon')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
