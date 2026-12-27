#!/usr/bin/env python3
"""Play all parts of the game with buttons and mods chosen by chance, and tell where it ends badly.

    tools/play_random.py PORT [--first N] [--runs N] [--steps N] [--jobs N] [--out DIR]

PORT is the built program, with all mods, and SKULLMONKEYS_BLB names the game's data. A run has a number, and all that
is chance follows from it: the part of the game, where in it he starts, the buttons (also the pause menu and what is in it), the mods
and the width of the picture. So a bad one is played again with --first N --runs 1. It leaves DIR/N.log, and DIR/N.sh
to start it by hand. 98 runs, from any number on, go through all the parts once.
"""
import argparse
import os
import random
import shlex
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
from check_phantoms import fixed_places  # noqa: E402

PARTS = {1: 3, 2: 5, 3: 4, 4: 1, 5: 1, 6: 6, 7: 6, 8: 4, 9: 1, 10: 5, 11: 6, 12: 5, 13: 4, 14: 5, 15: 1, 16: 6, 17: 5,
         18: 4, 19: 6, 20: 5, 21: 1, 22: 2, 23: 6, 24: 1, 25: 5}
ALL = [(level, part) for level, parts in PARTS.items() for part in range(1, parts + 1)]
RIGHT, LEFT, DOWN, UP, JUMP, START, SHOTS = '2000', '8000', '4000', '1000', '40', '800', ('20', '80', '10', '4', '8', '1', '2', '100')


def buttons(r, steps):
    t, out = 60, []
    way = r.choice((RIGHT, RIGHT, RIGHT, LEFT))
    while t < steps:
        d = r.randint(8, 120)
        out.append(f'{t}-{t + d}:{way if r.random() < 0.7 else r.choice((RIGHT, LEFT, DOWN, UP))}')
        for _ in range(d // 25 + 1):
            a = t + r.randint(0, d)
            out.append(f'{a}-{a + r.randint(2, 25)}:{JUMP if r.random() < 0.6 else r.choice(SHOTS)}')
        t += d
        if r.random() < 0.06:               # the pause menu, and something in it
            out.append(f'{t}-{t + 3}:{START}')
            for _ in range(r.randint(0, 6)):
                t += 20
                out.append(f'{t}-{t + 3}:{r.choice((DOWN, UP, JUMP, LEFT, RIGHT))}')
            t += 20
            out.append(f'{t}-{t + 3}:{START}')
            t += 20
    return ','.join(out)


def settings(number, steps):
    r = random.Random(number)
    level, part = ALL[number * 37 % len(ALL)]
    env = {'PORT_LEVEL': str(level), 'PORT_STAGE': str(part), 'PORT_MAX_FRAMES': str(steps), 'PORT_AUTOINPUT': buttons(r, steps)}
    if r.random() < 0.8:                    # not from the beginning, but where some thing of the level is
        env['PORT_START_AT'] = str(r.randrange(2000))
    for name, values in (('FEEL', '1'), ('CAMERA', '1'), ('BETTER_ENEMIES', '1'), ('PHANTOMS', '1'), ('VAPOUR', '1'),
                         ('WATER', range(1, 16)), ('CLEAN', range(1, 32)), ('SMOOTH', '2'), ('VIEW', ('568', '900'))):
        if r.random() < 0.4:
            env['PORT_' + name] = str(r.choice(values))
    return env


def play(port, out, number, steps, patience):
    chosen = settings(number, steps)
    home = f'{out}/{number}.home'
    os.makedirs(home, exist_ok=True)
    chosen.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', HOME=home, XDG_DATA_HOME=home, PORT_CONFIG=home + '/own.ini')
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    with open(f'{out}/{number}.log', 'w') as f:
        code = subprocess.run(['timeout', str(100 * patience), port], cwd=ROOT, env={**env, **chosen}, preexec_fn=fixed_places,
                              stdin=subprocess.DEVNULL, stdout=f, stderr=f).returncode
    if code == 0:
        return None
    with open(f'{out}/{number}.sh', 'w') as f:
        f.write('#!/bin/sh\n' + ''.join(f'export {k}={shlex.quote(v)}\n' for k, v in chosen.items()) + f'exec setarch -R {shlex.quote(port)}\n')
    what = 'did not end' if code == 124 else f'ended with {code}'
    mods = ' '.join(f'{k[5:]}={v}' for k, v in chosen.items() if k[5:] in ('FEEL', 'CAMERA', 'BETTER_ENEMIES', 'PHANTOMS', 'VAPOUR', 'WATER', 'CLEAN', 'SMOOTH', 'VIEW'))
    return f'run {number}, level {chosen["PORT_LEVEL"]} part {chosen["PORT_STAGE"]} from thing {chosen.get("PORT_START_AT", "-")}, {mods or "no mods"}: {what}'


def main():
    p = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    p.add_argument('port')
    p.add_argument('--first', type=int, default=0)
    p.add_argument('--runs', type=int, default=len(ALL))
    p.add_argument('--steps', type=int, default=1500)
    p.add_argument('--jobs', type=int, default=4)
    p.add_argument('--patience', type=int, default=1, help='for a slow build: so many times as long')
    p.add_argument('--out')
    args = p.parse_args()
    out = os.path.abspath(args.out or tempfile.mkdtemp(prefix='play-random-'))
    os.makedirs(out, exist_ok=True)
    port, bad = os.path.abspath(args.port), 0
    with ThreadPoolExecutor(args.jobs) as pool:
        for said in pool.map(lambda n: play(port, out, n, args.steps, args.patience), range(args.first, args.first + args.runs)):
            if said:
                bad += 1
                print(said, flush=True)
    print(f'{args.runs} runs of {args.steps} steps, {bad} bad' + (f', see {out}' if bad else ''))
    sys.exit(bad != 0)


if __name__ == '__main__':
    main()
