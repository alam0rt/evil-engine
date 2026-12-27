#!/usr/bin/env python3
"""Does the game go on when a level has far more in it than the memory can hold?

    tools/check_full.py build/skullmonkeys [--types 2,8,...] [--count N] [--jobs N]

SKULLMONKEYS_BLB names GAME.BLB. Puts N things of one kind into a level, all to be made at once, and plays some steps.
The game must end by itself. The same with a few that name something that is not there. For the kinds of the first list the log has to say that the memory was full, or this
would test nothing. And the levels as they are on the disc must never get there.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

FULL = 'heap: full'
LEVELS = {1: 'PHRO-1', 3: 'TMPL-1', 6: 'BOIL-1'}
FILLS = (2, 8, 23, 25, 26)              # clayballs, enemies, and 23 and 25 make small effects all the time
OTHERS = (48, 1, 60, 100)
LOST = (2, 3, 8, 10, 26, 27, 29, 31, 97, 98)     # these get a path, or a set of moving tiles, that the level does not have
INPUT = '60-200:2000,80-94:40,150-164:40'


def run(program, folder, level, steps, lines=()):
    os.makedirs(folder)
    if lines:
        with open(f'{folder}/{LEVELS[level]}.txt', 'w') as f:
            f.write(f'stage {LEVELS[level].replace("-", " ")}\n' + ''.join(lines))
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL=str(level), PORT_MAX_FRAMES=str(steps),
               PORT_AUTOINPUT=INPUT, PORT_STAGES=folder, PORT_CONFIG=f'{folder}/own.ini', HOME=folder, XDG_DATA_HOME=folder)
    r = subprocess.run(['timeout', '100', program], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
    return r.returncode, r.stdout.decode(errors='replace')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('program')
    ap.add_argument('--types', help='kinds of things, instead of a few of each sort')
    ap.add_argument('--count', type=int, default=1900)
    ap.add_argument('--jobs', type=int, default=3)
    args = ap.parse_args()
    program, bad = os.path.abspath(args.program), 0
    kinds = [int(t) for t in args.types.split(',')] if args.types else FILLS + OTHERS

    def crowd(job):
        kind, level, group = job
        count = args.count if not group else 60
        lines = [f'add : {kind} 2  {200 + i % 40 * 16} {200 + i // 40 * 8 % 200}  {group}  0 0 3000 3000  0 0 0 0\n' for i in range(count)]
        code, log = run(program, f'{out}/{kind}-{level}-{group}', level, 250, lines)
        full = FULL in log
        wrong = (f'ended with {code}' if code else 'the stage file was not used' if f'{LEVELS[level]}.txt' not in log
                 else 'the memory was not full' if not full and not group and not args.types and kind in FILLS and args.count >= 1900 else None)
        return f'{count} of kind {kind}, level {level}' + (', lost' if group else ''), wrong, 'memory full' if full else 'all fit'

    def original(level):
        code, log = run(program, f'{out}/disc-{level}', level, 250)
        return f'level {level} as it is', f'ended with {code}' if code else 'the memory was full' if FULL in log else None, ''

    with tempfile.TemporaryDirectory() as out, ThreadPoolExecutor(args.jobs) as pool:
        jobs = [(k, lv, 0) for i, k in enumerate(kinds) for lv in ([list(LEVELS)[i % 3]] if args.types else (1, 3))]
        jobs += [(k, 1, 999) for k in LOST] if not args.types else []
        for results in (pool.map(crowd, jobs), pool.map(original, range(1, 27))):
            for name, wrong, note in results:
                bad += bool(wrong)
                print(f'{name}: {wrong or note or "ok"}', flush=True)
    print(f'{bad} wrong' if bad else 'the game goes on in all of them')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
