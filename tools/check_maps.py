#!/usr/bin/env python3
"""Can maps be made, saved, read again and played, and can a broken one do no harm?

    tools/check_maps.py build/skullmonkeys [--jobs N] [--broken N] [--first N] [--levels "SCIE SNOW"] [--out DIR]

1. The program makes maps of all kinds of some levels, saves them, reads them again and compares (map_test).
2. Some of those are played.
3. Their files are damaged, each in another way (--first is the seed of the first), and played: whatever a file from a
   stranger says, the game has to go on or say why it does not open the map, and never crash or hang.
SKULLMONKEYS_BLB names the game's data. With --out the damaged files and what was said stay there.
"""
import argparse
import glob
import os
import random
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ODD = ['-1', '0', '1', '255', '1000', '1001', '1128', '4095', '4096', '32767', '-32768', '65535', '65536', '99999999', '-2147483648',
       '4294967295', '99999999999999999999', 'x', '%s%n', '']
WHOLE = ['map canal 3 ffffffffffff', 'map canal 99999 0', 'map canal -1 ffffffffffffffffffff', 'map canal', 'map base FINN 1', 'add zone : 0 5 -99 -99 32000 32000',
         'map path 99 9999 -5 0', 'map path 6 1 1 1 ' + '9999,-9999 ' * 60, 'map path 5 0 0 1', 'map path', 'map look CSTL 1', 'map look FINN 1', 'map look XXXX 1', 'map look SNOW 99', 'map look SCIE -1', 'map look', 'map platform 0 0 99999 9 1',
         'map size 99999 99999', 'map size 1 1', 'map size 0 0', 'map base XXXX 1', 'map base SCIE 99', 'map base ../../etc 1', 'map format 9',
         'map air own 1 fog 99999 fogsize 0 count 99999999 every 0', 'add : 141 1  300 100  0  200 0 400 200  0 0 0 0',
         'add : 23 1  300 100  5000  200 0 400 200  0 0 0 0', 'add : 23 1  300 100  77  200 0 400 200  0 0 0 0',
         'add : 27 2  300 100  0  200 0 400 200  0 0 0 0', 'add : 28 1  300 100  200  200 0 400 200  0 0 0 0',
         'add zone : 5 -1 -9999 -9999 9999 9999', 'start -5 -5', 'start 9999 9999', 'A' * 20000, '\0\1\2']


PARTS = 6                       # no level has more


def settings(blb, home, **more):
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(HOME=home, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home, PORT_CONFIG=f'{home}/config', SKULLMONKEYS_BLB=blb,
               SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL='2', **more)
    return env


def start(program, env, seconds):
    try:
        r = subprocess.run([program], env=env, stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=seconds)
        return r.returncode, r.stdout.decode(errors='replace')
    except subprocess.TimeoutExpired as late:
        return 'hangs', (late.stdout or b'').decode(errors='replace')


def damage(lines, dice):
    """One to five mistakes."""
    lines = list(lines)
    for _ in range(dice.randint(1, 5)):
        # Few lines say most of it: each kind of line is as likely as the others.
        kinds = {}
        for i, line in enumerate(lines):
            kinds.setdefault(re.sub(r'[-\d].*', '', line), []).append(i)
        i = dice.choice(kinds[dice.choice(sorted(kinds))])
        how = dice.randrange(8)
        if how <= 3:                                    # another number
            numbers = list(re.finditer(r'-?\w+', lines[i]))
            if numbers:
                m = dice.choice(numbers)
                lines[i] = lines[i][:m.start()] + dice.choice(ODD) + lines[i][m.end():]
        elif how == 4:
            lines.insert(dice.randrange(len(lines) + 1), dice.choice(WHOLE))
        elif how == 5:
            del lines[i]
        elif how == 6:
            lines[i:i] = [lines[i]] * dice.choice([1, 3, 2000])
        else:
            lines = lines[:max(1, dice.randrange(len(lines)))]
            lines[-1] = lines[-1][:dice.randrange(len(lines[-1]) + 1)]
    return lines


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port')
    ap.add_argument('--jobs', type=int, default=min(4, os.cpu_count() or 1))
    ap.add_argument('--broken', type=int, default=100)
    ap.add_argument('--first', type=int, default=1)
    ap.add_argument('--levels', default='PHRO SCIE SNOW WEED FINN')
    ap.add_argument('--out')
    a = ap.parse_args()
    blb = os.environ.get('SKULLMONKEYS_BLB') or sys.exit('SKULLMONKEYS_BLB has to name the game\'s data')
    program = os.path.abspath(a.port)
    folder = tempfile.TemporaryDirectory()
    out = os.path.abspath(a.out or folder.name)
    os.makedirs(f'{out}/made', exist_ok=True)
    bad = []

    def make(job):
        level, part = job
        home = f'{out}/home-{level}-{part}'
        os.makedirs(home, exist_ok=True)
        return level, *start(program, settings(blb, home, PORT_TEST_MAPS=f'{out}/made', PORT_TEST_ONLY=level, PORT_TEST_PART=str(part)), 300)

    def play(name, path):
        home = f'{out}/{name}'
        os.makedirs(home, exist_ok=True)
        code, said = start(program, settings(blb, home, PORT_MAP=path, PORT_VIEW='427', PORT_MAX_FRAMES='420',
                                             PORT_AUTOINPUT='130-400:2000,180-200:2040,260-280:2040,330-350:2040'), 120)
        with open(f'{home}/said', 'w') as f:
            f.write(said)
        opened = 'map: read' in said
        why = '' if code == 0 else f'ends with {code}'
        if code == 0 and opened and 'level 29' not in said:
            why = 'was opened and not played'
        return name, opened, why

    with ThreadPoolExecutor(a.jobs) as pool:
        levels = dict.fromkeys(a.levels.split(), 0)
        for level, code, said in pool.map(make, [(level, part) for level in levels for part in range(1, PARTS + 1)]):
            made = re.search(r'maps: (\d+) made, (\d+) bad', said)
            # An exit that looks out of reach is for the player to know, and no mistake of the file.
            other = [l for l in re.findall(r'maps: (.*\.smm: .*)', said) if 'OUT OF REACH' not in l]
            levels[level] += int(made[1]) if made else 0
            if other:
                print(f'{level}: {"; ".join(other[:3])}', flush=True)
            if code or not made or other:
                bad.append(f'{level} (ends with {code})')
        for level, made in levels.items():
            print(f'{level}: {made} maps made', flush=True)
            if not made:
                bad.append(f'{level} has none')
        good = sorted(glob.glob(f'{glob.escape(out)}/made/*.smm'))
        if not good:
            sys.exit('no maps were made')
        dice = random.Random(a.first)
        for name, opened, why in pool.map(lambda p: play('play-' + os.path.basename(p)[:-4], p), dice.sample(good, min(8, len(good)))):
            if why or not opened:
                bad.append(f'{name} {why or "was not opened"}')
        broken = []
        for seed in range(a.first, a.first + a.broken):
            dice = random.Random(seed)
            with open(dice.choice(good), encoding='latin-1') as f:
                lines = damage(f.read().split('\n'), dice)
            os.makedirs(f'{out}/broken-{seed}', exist_ok=True)
            broken.append(f'{out}/broken-{seed}/map.smm')
            with open(broken[-1], 'w', encoding='latin-1') as f:
                f.write('\n'.join(lines))
        results = list(pool.map(lambda p: play(os.path.basename(os.path.dirname(p)), p), broken))
        opened = sum(r[1] for r in results)
        print(f'{len(results)} damaged files: {opened} opened and played, {len(results) - opened} refused')
        bad += [f'{name} {why}' for name, _, why in results if why]
    if results and not opened:
        bad.append('no damaged file was opened, so this shows nothing')
    print('BAD: ' + '; '.join(bad[:20]) if bad else 'ok')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
