#!/usr/bin/env python3
"""Writes mods/records/pc/par.h, and the times to beat for the server's pages: for each stage the time to beat, the time of a good run, and how many Swirly Qs and 1970s icons it has.

    tools/make_par.py PORT GAME.BLB [--list]

The times to beat are those of a filmed speedrun of 2018, Any% on the American disc: RECORDS. They were read off its video, from the
first picture of a stage to the word LOADING after it, good to a tenth of a second. The American game does the same in each step as the
European one (he moves by the same 3.5 or 4 pixels), but 60 times a second instead of 50, so the seconds of the video times 60 are steps.
Deaths are in them: they take the same number of steps in both. Parts that this run went past with the red warps have none.

A par is a quarter more than that. Where there is none, it is the time that the way from the start to the exit takes without
a stop, times what the other parts of that level take for theirs. Klaymen runs 3 pixels in a step of the game, and climbing gains about one and a half; the way goes through open tiles, and
through a wall only where there is no other. Where he does not choose his speed (the cars, Finn, falling) the
speeds are those of the vehicles. Bosses have none: there is no way to measure.

Change a par that is off in OWN below, not in the table.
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
BEGIN = 100                                     # and the drop at the start and the way out at the end
SPEEDS = {'FINN': (8, 8, 8), 'SOAR': (16 / 3, 16, 10)}
CARS = {'RUNN': 4.5}                            # pixels in a step, from one end to the other
NONE = {'MENU', 'ARNA', 'FALL', 'MEGA', 'HEAD', 'GLEN', 'WIZZ', 'KLOG'}
OWN = {}                                        # (id, part): seconds
# In steps. BOIL 1 and 4, GLID 4, EVIL 3 and 4 and WIZZ have a death in them, CLOU 3, CRYS 1 and MOSS 4 two.
RECORDS = {
    'SCIE': {1: 2444, 3: 1376, 4: 2468},
    'TMPL': {1: 760, 3: 1924},
    'MEGA': {1: 566},
    'BOIL': {1: 2752, 3: 2388, 4: 2812, 5: 3820},
    'SNOW': {1: 2318, 3: 1092, 5: 3828},
    'FOOD': {1: 6078, 2: 2036, 3: 4644},
    'HEAD': {1: 446},
    'BRG1': {1: 1556, 2: 2244, 4: 1360},
    'GLID': {1: 3548, 2: 4258, 3: 4140, 4: 5368, 5: 5248},
    'CAVE': {1: 2068, 3: 788, 4: 2218},
    'WEED': {1: 3344, 2: 3322, 3: 4180},
    'EGGS': {1: 3898, 2: 5696, 3: 3856, 4: 5150},
    'GLEN': {1: 1764},
    'CLOU': {1: 2014, 3: 5438, 5: 4072},
    'SOAR': {1: 1206, 2: 1124, 3: 1180},
    'CRYS': {1: 4384, 2: 3214, 4: 4088},
    'CSTL': {1: 3934, 2: 3008, 3: 1690, 4: 3980},
    'WIZZ': {1: 1794},
    'RUNN': {1: 4184},
    'MOSS': {1: 3746, 2: 2078, 4: 4036},
    'KLOG': {1: 3124},
    'EVIL': {1: 7254, 2: 5454, 3: 4310, 4: 4342, 5: 4012},
}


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


def straight(stage):
    """Steps without a stop, or None."""
    if stage['id'] in CARS:
        return stage['w'] * 16 / CARS[stage['id']]
    return way(stage)


def slower(stages):
    """How many times that the record takes, for each level; None: for those without one."""
    found = {}
    for s in stages:
        steps, record = straight(s), RECORDS.get(s['id'], {}).get(s['part'])
        if steps and record:
            found.setdefault(s['id'], []).append(record / (steps + BEGIN))
    found = {k: sum(v) / len(v) for k, v in found.items()}
    found[None] = sorted(found.values())[len(found) // 2]
    return found


def par(stage, times):
    """In seconds, or 0."""
    if stage['id'] in NONE:
        return 0
    if (stage['id'], stage['part']) in OWN:
        return OWN[stage['id'], stage['part']]
    record = RECORDS.get(stage['id'], {}).get(stage['part'])
    if not record:
        steps = straight(stage)
        if steps is None:
            return 0
        record = (steps + BEGIN) * times.get(stage['id'], times[None])
    seconds = record * 1.25 / SECOND
    return int(-(-seconds // 5) * 5)            # up to the next 5 seconds


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    p.add_argument('blb')
    p.add_argument('--list', action='store_true', help='only show them')
    a = p.parse_args()
    stages = ground(os.path.abspath(a.port), os.path.abspath(a.blb))
    times = slower(stages)
    pars = [(s, par(s, times)) for s in stages]
    if a.list:
        for s, seconds in pars:
            record = RECORDS.get(s['id'], {}).get(s['part'], 0)
            print(f'{s["id"]} {s["part"]}: record {record / SECOND}, par {f"{seconds // 60}:{seconds % 60:02}" if seconds else "-"}, {s["treasures"]} treasures')
        print(f'{sum(n for _, n in pars) / 60:.1f} minutes, {sum(s["treasures"] for s in stages if s["id"] not in ("ARNA", "FALL"))} treasures')
        return
    with open(f'{ROOT}/mods/records/pc/par.h', 'w') as f:
        f.write('/* par.h  --  made by tools/make_par.py, which says how: do not change it here. The record is in steps, the par in seconds, 0 = it has none. */\n')
        f.write('static const struct { unsigned char level, part; unsigned short record, seconds; unsigned char treasures; } k_par[] = {\n')
        for s, seconds in pars:
            record = RECORDS.get(s['id'], {}).get(s['part'], 0)
            if (record or seconds or s['treasures']) and s['id'] not in ('ARNA', 'FALL'):
                f.write(f'    {{ {s["level"]}, {s["part"]}, {record}, {seconds}, {s["treasures"]} }},       /* {s["id"]} */\n')
        f.write('};\n')
    with open(f'{ROOT}/net/server/src/records.txt', 'w') as f:       # the server's pages show them too
        f.writelines(f'{s["level"]} {s["part"]} {RECORDS[s["id"]][s["part"]]}\n' for s in stages if s['part'] in RECORDS.get(s['id'], {}))


if __name__ == '__main__':
    main()
