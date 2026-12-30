#!/usr/bin/env python3
"""Do the modes of a map work (mods/modes)?

    SKULLMONKEYS_BLB=GAME.BLB tools/check_modes.py PORT

For each mode: maps made by chance have nothing wrong and nothing cut off, and are format 2. Somebody has to be able to
finish one, the same buttons are the same game, and who does nothing has to lose. After the map the next level is
played as always. A map with a mode that nobody knows, or that does not go with its tiles, is refused; one without a
mode stays format 1, for all versions. What damaged files do: tools/check_maps.py --play.
"""
import glob
import os
import re
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from check_maps import settings, start

MODES = {'shooter': 'FINN'}
FLIES, IDLE = '1', '2'


def ships(path):
    with open(path, encoding='latin-1') as f:
        return len(re.findall(r'^add \S* ?: 10\d 3 ', f.read(), re.M))


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    program = os.path.abspath(sys.argv[1])
    blb = os.environ.get('SKULLMONKEYS_BLB') or sys.exit('SKULLMONKEYS_BLB has to name the game\'s data')
    bad = []

    def run(folder, name, **more):
        home = f'{folder}/home-{name}'
        os.makedirs(home)
        code, said = start(program, settings(blb, home, **more), 60)
        if code:
            bad.append(f'{name} ends with {code}')
        return said

    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(min(6, os.cpu_count() or 1)) as pool:
        os.makedirs(f'{folder}/plain')
        said = run(folder, 'plain', PORT_TEST_MAPS=f'{folder}/plain', PORT_TEST_ONLY='FINN')
        plain = [open(p, encoding='latin-1').read() for p in glob.glob(f'{folder}/plain/*.smm')]
        if not plain or any('map format 1\n' not in t or 'map play' in t for t in plain):
            bad.append('maps without a mode are not format 1')
        for mode, base in MODES.items():
            made = f'{folder}/{mode}'
            os.makedirs(made)
            said = run(folder, mode, PORT_TEST_MAPS=made, PORT_TEST_ONLY=base, PORT_TEST_PLAY=mode, PORT_TEST_CUTS='1')
            count = re.search(r'maps: (\d+) made, (\d+) bad, (\d+) cuts', said)
            maps = sorted(glob.glob(f'{made}/*.smm'))
            if not count or count[1] == '0' or count[2] != '0' or count[3] != '0' or not maps:
                bad.append(f'{mode}: {count[0] if count else "no maps"}: ' + '; '.join(re.findall(r'maps: (.*\.smm: \D.*)', said)[:3]))
                continue
            if any('map format 2\n' not in open(p, encoding='latin-1').read() for p in maps):
                bad.append(f'{mode}: a map is not format 2')

            def fly(job):
                name, path, how, steps = job
                said = run(folder, f'{mode}-{name}', PORT_MAP=path, PORT_SHOOTER_PILOT=how, PORT_TRACE_SHOOTER='1', PORT_MAX_FRAMES=str(steps))
                return ('finished' in said, re.findall(r'shooter: .*', said), re.findall(r'order: level (\w+)[\s\S]*', said), said)
            flights = list(pool.map(fly, [(f'flies-{i}', p, FLIES, 6500) for i, p in enumerate(maps)]))
            won = [i for i, f in enumerate(flights) if f[0]]
            if any(not f[1] for f in flights):
                bad.append(f'{mode}: a map is not played in its mode')
            if not won:
                bad.append(f'{mode}: nobody can finish any of {len(maps)} maps')
            else:
                print(f'{mode}: {count[1]} maps, the pilot finishes {len(won)}')
                again, idle = pool.map(fly, [('again', maps[won[0]], FLIES, 6500), ('idle', max(maps, key=ships), IDLE, 6500)])
                if again[1] != flights[won[0]][1]:
                    bad.append(f'{mode}: the same buttons are not the same game')
                if idle[0]:
                    bad.append(f'{mode}: who does nothing gets to the exit')
                after = flights[won[0]][3].split('finished', 1)[1]
                if 'shooter:' in after:
                    bad.append(f'{mode}: it goes on in the level after the map')
            with open(maps[0], encoding='latin-1') as f:
                text = f.read()
            for name, wrong in (('unknown', text.replace(f'map play {mode}', 'map play chess')), ('tiles', text.replace(f'map base {base}', 'map base SCIE')),
                                ('missing', text.replace(f'map play {mode}\n', '')), ('future', text.replace('map format 2', 'map format 3'))):
                path = f'{folder}/{mode}-{name}.smm'
                with open(path, 'w', encoding='latin-1') as f:
                    f.write(wrong)
                if 'map: read' in run(folder, f'{mode}-{name}', PORT_MAP=path, PORT_MAX_FRAMES='60'):
                    bad.append(f'{mode}: the {name} map is opened')
    print('BAD: ' + '; '.join(bad) if bad else 'ok')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
