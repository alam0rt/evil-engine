#!/usr/bin/env python3
"""Writes mods/records/pc/par.h: the time in which a good run finishes each stage, and how many Swirly Qs and 1970s icons it has.

    tools/make_par.py PORT GAME.BLB [--list]

A par is the time that the way from the start to the exit takes without a stop, and a third of it for everything in the
way. Klaymen runs 3 pixels in a step of the game, and climbing gains about one and a half; the way goes through open tiles, and
through a wall only where there is no other. Where he does not choose his speed (the cars, Finn, falling) the
speeds are those of the vehicles. Bosses have none: there is no way to measure.

Checked against real games: on speedrun.com the quickest whole games take 59 to 76 minutes by the clock on the American disc,
with loading and menus, and there are no times for single stages. All pars together, without bonus rooms and bosses, are to
stay near that. Change a number that is off in OWN below, not in the table.
"""
import argparse
import heapq
import os
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SECOND = 50                                     # steps
SIDE, UP, DOWN = 16 / 3, 11, 2.5                 # steps for a tile
MORE, BEGIN = 4 / 3, 100                        # and the drop at the start and the way out at the end
SPEEDS = {'FINN': (8, 8, 8), 'SOAR': (16 / 3, 16, 10)}
CARS = {'RUNN': 4.5}                            # pixels in a step, from one end to the other
NONE = {'MENU', 'ARNA', 'FALL', 'MEGA', 'HEAD', 'GLEN', 'WIZZ', 'KLOG'}
OWN = {}                                        # (id, part): seconds


def ground(port, blb):
    with tempfile.TemporaryDirectory() as home:
        env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'XDG_'))}
        env.update(HOME=home, XDG_DATA_HOME=home, PORT_CONFIG=f'{home}/new.ini', SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1',
                   SKULLMONKEYS_BLB=blb, PORT_TEST_GROUND=f'{home}/ground')
        subprocess.run([port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120, check=True)
        with open(f'{home}/ground') as f:
            stages = []
            for word, *rest in map(str.split, f):
                if word == 'stage':
                    level, part, name, *numbers = rest
                    w, h, x, y, _ = map(int, numbers)
                    stages.append({'level': int(level), 'part': int(part), 'id': name, 'w': w, 'h': h, 'start': (x, y), 'rows': [], 'exits': [], 'treasures': 0})
                elif word == 'thing' and rest[:2] == ['42', '2']:
                    stages[-1]['exits'].append((int(rest[2]) // 16, int(rest[3]) // 16))
                elif word == 'thing' and rest[1] == '2' and (rest[0] in ('23', '24') or (rest[0] == '26' and rest[4] in ('23', '24'))):
                    stages[-1]['treasures'] += 1
                elif word == 'zone' and stages[-1]['id'] == 'FINN':
                    l, t, r, b = map(int, rest)
                    stages[-1]['exits'].append(((l + r) // 32, (t + b) // 32))
                elif word == 'row':
                    stages[-1]['rows'].append(bytes.fromhex(rest[0]))
            return stages


def way(stage):
    """Steps to the exit that is farthest away: the others lead to secrets, or are entrances. None = there is no exit."""
    side, up, down = SPEEDS.get(stage['id'], (SIDE, UP, DOWN))
    w, h, rows = stage['w'], stage['h'], stage['rows']
    left, last = set(stage['exits']), None
    best, todo = {stage['start']: 0}, [(0, stage['start'])]
    moves = [(1, 0, side), (-1, 0, side), (0, -1, up), (0, 1, down), (1, 1, max(side, down)), (-1, 1, max(side, down)), (1, -1, up + 1), (-1, -1, up + 1)]
    while todo and left:
        steps, (x, y) = heapq.heappop(todo)
        if steps > best[(x, y)]:
            continue
        there = {e for e in left if abs(x - e[0]) <= 1 and abs(y - e[1]) <= 2}
        if there:
            left -= there
            last = steps
        for ax, ay, cost in moves:
            nx, ny = x + ax, y + ay
            if 0 <= nx < w and 0 <= ny < h:
                kind = rows[ny][nx]
                n = steps + cost * (1 if kind == 0 or kind >= 0x66 else 40 if kind == 0x65 else 3)
                if n < best.get((nx, ny), 1e9):
                    best[(nx, ny)] = n
                    heapq.heappush(todo, (n, (nx, ny)))
    return last


def par(stage):
    """In seconds, or 0."""
    if stage['id'] in NONE:
        return 0
    if (stage['id'], stage['part']) in OWN:
        return OWN[stage['id'], stage['part']]
    if stage['id'] in CARS:
        return round((stage['w'] * 16 / CARS[stage['id']] * 1.05 + BEGIN) / SECOND)
    steps = way(stage)
    if steps is None:
        return 0
    seconds = (steps * MORE + BEGIN) / SECOND
    return int(-(-seconds // 5) * 5)            # up to the next 5 seconds


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    p.add_argument('blb')
    p.add_argument('--list', action='store_true', help='only show them')
    a = p.parse_args()
    stages = ground(os.path.abspath(a.port), os.path.abspath(a.blb))
    pars = [(s, par(s)) for s in stages]
    if a.list:
        for s, seconds in pars:
            print(f'{s["id"]} {s["part"]}: {f"{seconds // 60}:{seconds % 60:02}" if seconds else "-"}, {s["treasures"]} treasures')
        print(f'{sum(n for _, n in pars) / 60:.1f} minutes, {sum(s["treasures"] for s in stages if s["id"] not in ("ARNA", "FALL"))} treasures')
        return
    with open(f'{ROOT}/mods/records/pc/par.h', 'w') as f:
        f.write('/* par.h  --  made by tools/make_par.py, which says how: do not change it here. In seconds, 0 = it has none. */\n')
        f.write('static const struct { unsigned char level, part; unsigned short seconds; unsigned char treasures; } k_par[] = {\n')
        for s, seconds in pars:
            if (seconds or s['treasures']) and s['id'] not in ('ARNA', 'FALL'):
                f.write(f'    {{ {s["level"]}, {s["part"]}, {seconds}, {s["treasures"]} }},       /* {s["id"]} */\n')
        f.write('};\n')


if __name__ == '__main__':
    main()
