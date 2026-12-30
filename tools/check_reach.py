#!/usr/bin/env python3
"""Is what the map editor says about his jumps true (mods/level-editor, reach.c)?

    SKULLMONKEYS_BLB=GAME.BLB tools/check_reach.py PORT [--jobs N] [--steps N] [--runs N] [--levels "SCIE EGGS"] [--out DIR]

1. All stages of the disc where he is on foot can be finished, but for those in KNOWN.
2. It says how wide a gap he can jump. The game is played with such a gap, with every step to set off at: one of them has to
   get him to the other side, and none if the gap is a tile wider. The same with wider ones that have something to bounce off.
3. Buttons are pressed by chance in stages of the disc: where it says that he cannot get to, he may not be (1 % is let
   go: it does not know where an enemy has walked to, that he bounces off).
"""
import argparse
import glob
import os
import re
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from check_maps import settings, start
from check_replays import buttons

LEVELS = 'PHRO SCIE SNOW TMPL BOIL FOOD BRG1 GLID CAVE WEED EGGS CLOU CRYS CSTL MOSS EVIL'.split()
JUMPED = 'SCIE EGGS SNOW EVIL'.split()          # where gaps are jumped: his usual size, smaller, and other rules; those with something to bounce off everywhere
KNOWN = {'GLID 2', 'GLID 3', 'SNOW 6'}          # gliding for so long is not looked at; that one has no exit
CELL, EDGE, NEAR = 4, 60 * 16, 3                # NEAR: cells that he may be beside it, as an enemy can push him into a wall
SUNK = 6                                        # ... and below it: who is hurt sinks into the floor and comes up again
NOWHERE = (160, 120)                            # where he is said to be while a stage starts again
RIGHT, JUMP, RUN = 0x2000, 0x40, 0x80


def track(said):
    """In pixels of the map; the game counts in those of his size, which is not the same in all levels."""
    return [(int(f), int(x) * int(s) >> 16, int(y) * int(s) >> 16) for f, x, y, s in re.findall(r'plr f=(\d+) x=(-?\d+) y=(-?\d+).* size=(-?\d+)', said)]


def main():
    ask = argparse.ArgumentParser()
    ask.add_argument('program')
    ask.add_argument('--jobs', type=int, default=min(6, os.cpu_count() or 1))
    ask.add_argument('--steps', type=int, default=2500)
    ask.add_argument('--runs', type=int, default=1, help='of each stage, with buttons by chance')
    ask.add_argument('--levels', default=' '.join(LEVELS))
    ask.add_argument('--out')
    a = ask.parse_args()
    program = os.path.abspath(a.program)
    blb = os.environ.get('SKULLMONKEYS_BLB') or sys.exit('SKULLMONKEYS_BLB has to name the game\'s data')
    levels, bad, reached = a.levels.split(), [], {}
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(a.jobs) as pool:
        out = os.path.abspath(a.out) if a.out else folder
        count = iter(range(1 << 30))

        def run(what, seconds=60, **more):
            home = f'{folder}/home{next(count)}'
            os.makedirs(home)
            code, said = start(program, {**settings(blb, home), 'PORT_NO_PICTURE': '1', **more}, seconds)
            if code:
                bad.append(f'{what} ends with {code}')
            return said

        def ask_about(level):
            to = f'{out}/{level}'
            os.makedirs(to, exist_ok=True)
            return level, run(f'the search in {level}', 100, PORT_TEST_REACH=to, PORT_TEST_ONLY=level)

        # 1
        for level, said in pool.map(ask_about, levels):
            stages = re.findall(r'reach: (\w+ \d): ([^;]*);', said)
            if not stages:
                bad.append(f'{level}: nothing was measured')
            for name, how in stages:
                reached[name] = how
                if how in ('LOST', 'no exit') and name not in KNOWN:
                    bad.append(f'{name} cannot be finished, it says')
        # 2
        def jump(job):
            path, at = job
            keys = f'60-900:{RIGHT | RUN:x}' + (f',{at}-{at + 40}:{JUMP:x}' if at else '')
            return track(run(os.path.basename(path), PORT_MAP=path, PORT_CLASSIC='1', PORT_TRACE_PLAYER='1', PORT_AUTOINPUT=keys, PORT_MAX_FRAMES='900'))

        maps = sorted(p for l in levels for p in glob.glob(f'{out}/{l}/*.smm') if l in JUMPED or ' bounce ' in p)
        falls = []
        for path, way in zip(maps, pool.map(jump, [(p, 0) for p in maps])):
            floor = 24 * 16
            off = next((f for f, x, y in way if x > EDGE - 40 and y > floor + 4), 0)
            if not off:
                bad.append(f'{os.path.basename(path)}: he never came to the gap')
            falls.append(off)
        tries, got = 0, {}

        def over(job):
            path, off = job
            level, _, up, gap, more = os.path.basename(path)[:-4].split()
            other, row = EDGE + (int(gap) + int(more)) * 16, (24 - int(up)) * 16
            for n, k in enumerate((8, 9, 7, 10, 6, 11, 5, 12, 4, 3, 13, 2, 1, 0, 14)):       # the best ones first
                if any(x > other + 24 and abs(y - row) < 10 for f, x, y in jump((path, off - k)) if f > off - k):
                    return path, 1, n + 1
            return path, 0, 15

        for path, n, took in pool.map(over, [(p, f) for p, f in zip(maps, falls) if f]):
            got[path] = n
            tries += took
        for path, n in got.items():
            more = path[:-4].endswith(' 1')
            if bool(n) == more:
                bad.append(f'{os.path.basename(path)[:-4]}: ' + ('he gets over it, it says that he cannot' if more else 'he does not get over it, it says that he can'))
        # 3
        def wander(job):
            name, seed = job
            level, part = name.split()
            with open(f'{out}/{level}/{level}-{part}.pgm', 'rb') as f:
                head = re.match(rb'P5\n# level (\d+)\n(\d+) (\d+)\n255\n', data := f.read())
            number, wide, high, data = int(head[1]), int(head[2]), int(head[3]), data[head.end():]
            said = run(f'{name} by chance', PORT_LEVEL=str(number), PORT_STAGE=part, PORT_CLASSIC='1', PORT_TRACE_PLAYER='1',
                       PORT_AUTOINPUT=buttons(seed, a.steps, False), PORT_MAX_FRAMES=str(a.steps))
            away, seen = [], set()
            first = said.split('order: level')
            if len(first) < 2 or not first[1].startswith(f' {level}'):
                bad.append(f'{name}: another stage was played')
                return name, seed, 0, []
            for f, x, y in track(first[1].split(' left: ')[0]):         # until he leaves the stage
                cx, cy = x // CELL, y // CELL
                if f < 100 or (x, y) == NOWHERE or (cx, cy) in seen or not (0 <= cx < wide and 0 <= cy < high):
                    continue
                seen.add((cx, cy))
                if not any(data[max(cy + j, 0) * wide + cx - NEAR:max(cy + j, 0) * wide + cx + NEAR + 1].strip(b'\0') for j in range(-SUNK, NEAR + 1) if cy + j < high):
                    away.append((f, x, y))
            return name, seed, len(seen), away

        jobs = [(n, s) for n, how in sorted(reached.items()) if n not in KNOWN for s in range(a.runs)]
        places = 0
        for name, seed, seen, away in pool.map(wander, jobs):
            places += seen
            if len(away) * 100 > seen:              # an enemy may have walked off and thrown him up elsewhere
                bad.append(f'{name}, buttons {seed}: he is at {len(away)} of {seen} places where he cannot get to, first at step {away[0][0]}: ' + ' '.join(f'{x},{y}' for f, x, y in away[:8]))
    for line in bad:
        print('reach:', line)
    print(f'reach: {len(reached)} stages, {len(got)} gaps tried {tries} times, {places} places in {len(jobs)} runs; ' + (f'{len(bad)} wrong' if bad else 'all is true'))
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
