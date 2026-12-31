"""Exercise the shared PSX mods panel at the title and in Soar Head with the PAL disc."""
import argparse
import os
from pathlib import Path
import struct
import subprocess

import psx_build as B
from check_psx import STATE, COUNTER


def check(args, lab, level, buttons):
    folder = args.out / ('pause' if level else 'title')
    moved = B.build(lab, B.M.resolve('psx', 'all'), str(folder), level)
    state = moved.new(STATE)
    fields = [(state + COUNTER, 4), (state + 0x150, 1), (moved.symbols['titlePanelOpen'], 4),
              (moved.symbols['vapourOff'], 4)]
    env = dict(os.environ, PSX_COUNTER=hex(state + COUNTER), PSX_BUTTONS=buttons,
               PSX_AT=','.join(f'{a:#x}:{size}' for a, size in fields), PSX_OUT=str(folder / 'states'),
               PSX_SHOT=str(folder / 'shot'), PSX_SHOTS='50', PSX_PICTURES='560', PSX_POKE='', PSX_FILM='')
    with open(folder / 'log', 'w') as log:
        subprocess.run([args.emulator, '-no-ui', '-lua_stdout', '-stdout', '-fastboot', '-iso', args.disc,
                        '-loadexe', folder / 'game.exe', '-dofile', f'{B.ROOT}/tools/psx_run.lua', '-run'],
                       cwd=folder, env=env, stdout=log, stderr=log, timeout=120, check=True)
    verify(folder, level)


def verify(folder, level):
    states = list(struct.iter_unpack('<IBII', (folder / 'states').read_bytes()))
    expected = [(int(bool(level)), 1, 0), (int(bool(level)), 1, 1), (int(bool(level)), 0, 1)]
    # The title can start the demo and reset its frame counter before capture ends.
    resumed = None
    for frame, paused, opened, off in states:
        if expected and (paused, opened, off) == expected[0]:
            expected.pop(0)
        if not expected and not paused and not opened and off:
            if resumed is None:
                resumed = frame
            if frame >= resumed + 30:
                print(f'{folder.name}: opened, changed Vapour, closed and continued', flush=True)
                return
        else:
            resumed = None
    raise SystemExit(f'{folder}: missing transitions {expected}, last state {states[-1]}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('lab')
    parser.add_argument('--disc', type=Path, required=True)
    parser.add_argument('--out', type=Path, default=Path(B.ROOT) / 'build-psx/menu')
    parser.add_argument('--emulator', default='pcsx-redux')
    args = parser.parse_args()
    args.disc, args.out = args.disc.absolute(), args.out.absolute()
    lab = B.Lab(args.lab)
    check(args, lab, 18, '80-83:START,114-122:SELECT,118-120:UP,135-138:CROSS,170-173:SELECT,185-188:START')
    check(args, lab, 0, '5-11:SELECT,7-9:UP,25-28:CROSS,110-113:SELECT,115-270:LEFT')
