#!/usr/bin/env python3
"""Do the mods run on a PlayStation?

    tools/check_psx.py LAB --disc IMAGE [--emulator pcsx-redux] [--mods NAME,...] [--levels 2 3 18] [--jobs N]

Each mod is compiled into the original program with the original's compiler and played in PCSX-Redux from the
disc, without a window. LAB is a built breaking-the-mold; IMAGE the European disc (SLES-01090).

    demo   the menu, and the game's own demo. Mods are off in demos, so every step has to be as in the original.
    level  each selected level, with buttons pressed by chance. It has to go on to the end, and not slower.
    all    those with "psx" in their mod.toml, together.

Of a mod without "psx" it says what is in the way, and does not count that as a failure. First it is checked that
the method is right: without mods the program is the original byte for byte, and one that is only moved in memory
plays the same.
"""
import argparse
import os
import random
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

import psx_build as B

STATE, SIZE, COUNTER, DEMO = 0x8009DC40, 0x1A0, 0x10C, 0x152       # GameState, and in it: steps, is it a demo
DEMO_PICTURES, LEVEL_PICTURES, LEVEL = 2150, 1600, 2
MOMENT = 5                                      # a slow step can be seen half done, now and then


def buttons():
    r, at, out = random.Random(1), 90, []
    while at < LEVEL_PICTURES:
        n = r.randint(20, 90)
        out.append(f'{at}-{at + n}:{r.choice(["RIGHT"] * 4 + ["LEFT"])}')
        jump = at + r.randint(0, n)
        out.append(f'{jump}-{jump + r.randint(2, 20)}:{r.choice(["CROSS", "CROSS", "SQUARE", "CIRCLE"])}')
        at += n + 1
    return ','.join(out)


class Check:
    def __init__(self, args):
        self.lab, self.args, self.out = B.Lab(args.lab), args, os.path.abspath(args.out)

    def play(self, names, name, level, pad=0):
        """(the Moved, {(how often it was started, step): GameState})"""
        suffix = 'demo' if not level else ('level' if level == LEVEL else f'level-{level}')
        out = f'{self.out}/{name}-{suffix}'
        moved = B.build(self.lab, names, out, level, pad)
        state = moved.new(STATE)
        env = {**os.environ, 'PSX_AT': f'{state:#x}:{SIZE}', 'PSX_COUNTER': hex(state + COUNTER), 'PSX_OUT': f'{out}/state',
               'PSX_PICTURES': str(LEVEL_PICTURES if level else DEMO_PICTURES), 'PSX_BUTTONS': buttons() if level else '',
               'PSX_SHOT': f'{out}/picture', 'PSX_FILM': '', 'PSX_POKE': '', 'PSX_SHOTS': '0'}
        with open(f'{out}/log', 'w') as log:
            code = subprocess.run(['timeout', '90', self.args.emulator, '-no-ui', '-lua_stdout', '-stdout', '-fastboot', '-iso', os.path.abspath(self.args.disc),
                                   '-loadexe', f'{out}/game.exe', '-dofile', f'{B.ROOT}/tools/psx_run.lua', '-run'], cwd=out, env=env,
                                  stdin=subprocess.DEVNULL, stdout=log, stderr=log).returncode
        if code:
            raise B.Fails(f'the emulator ended with {code}, see {out}/log')
        if os.path.getsize(f'{out}/state') != SIZE * int(env['PSX_PICTURES']):
            raise B.Fails(f'incomplete memory capture, see {out}/log')
        # Two steps can fall into one picture, after loading, so they go by the game's own number.
        steps, starts, last, since = {}, 0, 0, 0
        with open(f'{out}/state', 'rb') as f:
            while len(s := f.read(SIZE)) == SIZE:
                count = int.from_bytes(s[COUNTER:COUNTER + 4], 'little')
                starts += count < last
                since = since + 1 if count == last else 0
                steps[starts, count], last = s, count
        if since > 100:
            raise B.Fails(f'it hangs after {len(steps)} steps, see {out}')
        return moved, steps

    def differences(self, a, b):
        """{offset in GameState: how many steps}"""
        found = {}
        for step in a[1].keys() & b[1].keys():
            x, y = a[1][step], b[1][step]
            for i, (v, w) in enumerate(zip(struct.unpack(f'<{SIZE // 4}I', x), struct.unpack(f'<{SIZE // 4}I', y))):
                if v != w and a[0].same(v) != b[0].same(w):
                    found[i * 4] = found.get(i * 4, 0) + 1
        return found

    def demo(self, names, name, pad=0):
        got = self.play(names, name, 0, pad)
        want, seen = sum(s[DEMO] for s in self.original[0][1].values()), sum(s[DEMO] for s in got[1].values())
        bad = {k: n for k, n in self.differences(self.original[0], got).items() if n > MOMENT}
        if len(got[1]) < len(self.original[0][1]) - 60 or seen < want - 60:
            raise B.Fails(f'only {seen} of {want} steps of the demo in the same time')
        if bad:
            raise B.Fails('the demo is another one: ' + ', '.join(f'GameState +{k:#x} in {n} steps' for k, n in sorted(bad.items())[:6]))
        return got, seen

    def mod(self, name, names):
        try:
            got, seen = self.demo(names, name)
            results, ok = [], True
            for number in self.args.levels:
                level = self.play(names, name, number)
                was = self.original[number]
                count, baseline = len(level[1]), len(was[1])
                slower = baseline - count > baseline * .03
                ok &= not slower
                other = max(self.differences(was, level).values(), default=0) > MOMENT
                label = ' (slower)' if slower else ' (changed)' if other else ''
                results.append(f'level {number}: {count}/{baseline} steps{label}')
        except B.Fails as e:
            return name, False, why(str(e))
        return name, ok, (f'{seen} demo steps as in the original; ' + '; '.join(results)
                            + f'; {(got[0].end + 1023) // 1024} KB less for the game')


def why(text):
    missing = sorted(set(re.findall(r"undefined reference to [`']([^']+)'", text)))
    if missing:
        return f'needs {len(missing)} things that only the PC has: ' + ', '.join(missing[:6]) + (' ...' if len(missing) > 6 else '')
    if 'does not compile' in text:
        files = re.findall(r'^(\w+\.cc) does not compile', text, re.M)
        error = next((l for l in text.splitlines() if re.search(r':\d+:', l) and 'warning' not in l and 'from ' not in l), '')
        return f'{", ".join(files[:4])} not for the old compiler: ' + error.split('/')[-1][:120]
    return text.strip()[:300]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('lab')
    ap.add_argument('--disc', required=True)
    ap.add_argument('--emulator', default='pcsx-redux')
    ap.add_argument('--mods')
    ap.add_argument('--levels', type=int, nargs='+', default=[LEVEL], help='level numbers, first part (default 2)')
    ap.add_argument('--jobs', type=int, default=4)
    ap.add_argument('--out', default=f'{B.ROOT}/build-psx')
    args = ap.parse_args()
    if any(n < 1 or n > 255 for n in args.levels):
        ap.error('level numbers must be between 1 and 255')
    args.levels = list(dict.fromkeys(args.levels))
    c, mods = Check(args), B.M.load()
    B.build(c.lab, [], f'{c.out}/plain')
    with open(f'{c.out}/plain/game.exe', 'rb') as f, open(c.lab / 'build/SLES_010.90.bin', 'rb') as g:
        if f.read() != g.read():
            sys.exit('without mods it is not the original')
    with ThreadPoolExecutor(args.jobs) as pool:
        levels = [0, *args.levels]
        c.original = dict(zip(levels, pool.map(lambda level: c.play([], 'original', level), levels)))
        _, seen = c.demo([], 'moved', 0x1230)
        print(f'method: the original byte for byte without mods; moved in memory, the same in {seen} steps of the demo', flush=True)
        for_psx = [n for n in mods if 'psx' in mods[n]['builds']]
        todo = [(n, B.M.resolve('psx' if n in for_psx or n == 'all' else 'pc', n)) for n in (args.mods.split(',') if args.mods else mods)]
        if not args.mods:
            todo.append(('all', B.M.resolve('psx', 'all')))
        bad = 0
        for name, ok, say in pool.map(lambda t: c.mod(*t), todo):
            wanted = name in for_psx or name == 'all'
            bad |= wanted and not ok
            print(f'{name:15} {"yes" if ok else "NO " if wanted else "no "}  {say}', flush=True)
            if ok and not wanted:
                print(f'{"":20} it could have "psx" in its mod.toml')
    sys.exit(bad)


if __name__ == '__main__':
    main()
