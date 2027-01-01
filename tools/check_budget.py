#!/usr/bin/env python3
"""Where the time of a step and of a picture goes, and whether each part keeps to what it is allowed.

    SKULLMONKEYS_BLB=GAME.BLB tools/check_budget.py build/skullmonkeys [--place "14 2"] [--window 5] [--steps 600]

A step is due every 20 ms, and at 144 Hz a picture every 6.9 ms: the two share the processor, and other programs want some
of it too. So all that the processor does for a step may take 5 ms, and for a picture 2 ms; the graphics card has 5 ms for
a picture. The 99th of 100 counts, so that one hiccup of the computer is no failure, but ten of the game are.
Without a window; see tools/measure_pictures.py about choosing the graphics card. Nothing else should be running.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

ALLOWED = {'game': 1500, 'fluid': 2000, 'effects': 1500, 'draw': 1500, 'show': 500, 'gpu': 5000}    # microseconds
PLACES = '2 1|3 1|3 3|4 1|6 2|7 1|7 3|8 1|11 2|13 2|13 4|14 2|16 1|16 5|16 6|18 1|20 2|21 1|23 2|25 3'


def measure(port, place, window, steps, more):
    level, part = place.split()
    with tempfile.TemporaryDirectory() as d:
        with open(f'{d}/ini', 'w') as f:
            f.write(f'window_scale = {window}\nfire_smoke = 1\n')
        env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
        env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_VIEW='568', PORT_LAKE='1023', PORT_CLEAN='31', PORT_WATER='7',
                   PORT_VAPOUR='1', PORT_LEVEL=level, PORT_STAGE=part, PORT_AUTOINPUT='60-9000:2000,130-150:40,250-270:40,340-360:80',
                   PORT_MAX_FRAMES=str(steps), PORT_BUDGET=f'{d}/out', PORT_BUDGET_SKIP='30', PORT_CONFIG=f'{d}/ini',
                   HOME=d, XDG_DATA_HOME=d, XDG_CONFIG_HOME=d)
        env.update(more)
        done = subprocess.run([port], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=120)
        if done.returncode or not os.path.exists(f'{d}/out'):
            raise SystemExit(f'{place}: the program ended with {done.returncode}\n{done.stdout[-600:].decode(errors="replace")}')
        with open(f'{d}/out') as f:
            return {name: [float(x) for x in numbers.split()] for name, numbers in
                    (re.match(r'(\D+?) (\d.*)', line).groups() for line in f.readlines()[1:])}


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    p.add_argument('--place', action='append')
    p.add_argument('--window', type=int, default=5, help='how many times the original size')
    p.add_argument('--steps', type=int, default=600)
    p.add_argument('--draws', action='store_true', help='what the graphics card does in its time')
    p.add_argument('--set', action='append', default=[], help='NAME=VALUE for the program')
    args = p.parse_args()
    over = 0
    print('place    ' + ''.join(f'{k:>22}' for k in ALLOWED) + '\n         ' + '    mean   p99  worst ' * len(ALLOWED))
    for place in args.place or PLACES.split('|'):
        got = measure(os.path.abspath(args.port), place, args.window, args.steps, dict(s.split('=', 1) for s in args.set))
        line = f'{place:9}'
        for k, most in ALLOWED.items():
            if k not in got:
                line += f'{"-":>22}'
                continue
            _, mean, _, p99, worst, _ = got[k]
            over += p99 > most
            line += f'{mean / 1000:8.2f}{p99 / 1000:6.2f}{"*" if p99 > most else " "}{worst / 1000:6.2f} '
        print(line, flush=True)
        if args.draws:
            kinds = sorted(((v[1], k[4:]) for k, v in got.items() if k.startswith('gpu:')), reverse=True)
            print('         ' + ', '.join(f'{k} {v / 1000:.2f}' for v, k in kinds if v >= 20), flush=True)
    print(f'{over} parts over what they are allowed (*)' if over else 'all within what they are allowed')
    raise SystemExit(over > 0)


if __name__ == '__main__':
    main()
