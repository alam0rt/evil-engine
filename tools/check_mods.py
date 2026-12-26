#!/usr/bin/env python3
"""Check that the port and the mods stay apart.

    PORT_CC=... tools/check_mods.py [--out DIR] [--levels 2,3,...] [--only NAME,...]

Builds the port without mods, with all, and with each one alone (and what it
needs). The build without shows that the port does not refer to a mod. Then each
plays the same input, in which every mod is off, and has to be the same as the port
without mods: in every step all of the game's memory, chance, the memory of the sound
chip and what is played on it, and the picture every 100 steps. Last,
the build with all plays with everything on that changes the game: that has to make
a difference, and none in classic mode. First of
all it looks whether the changes to the game's code fit (mods/mods.py check).
If SKULLMONKEYS_BLB is a GAME.BLB, copies of it with one byte wrong in a sprite, in a
sound and in an object are played too: this check has to find each of them.
--only leaves out the other mods by themselves: quicker while working on one.
"""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'mods'))
import mods  # noqa: E402
from check_phantoms import fixed_places  # noqa: E402

STEPS = 400
# Right all the time, with a jump now and then, and a shot.
INPUT = '60-390:2000,' + ','.join(f'{f}-{f + 14}:40' for f in range(80, 390, 55)) + ',120:20,230:20'

# How the player likes the sound, the pad and the clock, and phantoms (check_phantoms.py): Klassic leaves them alone.
TASTE = {'classic', 'music', 'menu_song', 'effects', 'stereo', 'layout', 'timer', 'phantoms'}
SWIMMING = '5'                                  # a level for the water in the canals
# What has to be asked for in a test besides the settings.
CHANGES = {'PORT_FEEL': '1', 'PORT_CAMERA': '1', 'PORT_BETTER_ENEMIES': '1', 'PORT_WATER': '15',
           'PORT_CLEAN': '15', 'PORT_SMOOTH': '2', 'PORT_VAPOUR': '1'}
RAM, STATE = 0x80000000, 0x8009DC40
NOT_COMPARED = range(0x8009AB10, 0x8009AE40)     # port_trace.c says why


def configure(name, wanted, out, cc):
    done = subprocess.run(['cmake', '-S', f'{ROOT}/port', '-B', f'{out}/{name}', '-G', 'Ninja', f'-DCMAKE_C_COMPILER={cc}',
                           '-DCMAKE_BUILD_TYPE=Debug', f'-DMODS={wanted}'], capture_output=True, text=True)
    return done.returncode == 0 or done.stderr


def build(name, out, jobs):
    done = subprocess.run(['cmake', '--build', f'{out}/{name}', '-j', str(jobs)], capture_output=True, text=True)
    return done.returncode == 0 or '\n'.join(l for l in done.stdout.splitlines() if 'error' in l or 'undefined' in l)


def settings_of(out):
    """{setting: value} for all that the mods add, switched on. Each build writes its settings into a new file."""
    names = {}
    for build in ('none', 'all'):
        path = f'{out}/{build}.ini'
        if os.path.exists(path):
            os.remove(path)
        run(build, out, f'{out}/{build}.log', PORT_CONFIG=path, PORT_MAX_FRAMES='1')
        with open(path) as f:
            names[build] = [line.split(' = ')[0] for line in f if ' = ' in line and '    # ' in line]
    return {name: 1 for name in names['all'] if name not in names['none'] and name not in TASTE}


def run(build, out, log, **settings):
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', **settings)
    with open(log, 'w') as f:
        return subprocess.run(['timeout', '60', f'{out}/{build}/skullmonkeys'], cwd=ROOT, env=env, preexec_fn=fixed_places,
                              stdin=subprocess.DEVNULL, stdout=f, stderr=f).returncode


def play(name, level, out, build=None, settings={}, step=0):
    to = f'{out}/runs/{name}-{level}'
    os.makedirs(to, exist_ok=True)
    for old in os.listdir(to):
        os.remove(f'{to}/{old}')
    return run(build or name, out, f'{to}/log', **{
        'PORT_LEVEL': str(level), 'PORT_AUTOINPUT': INPUT, 'PORT_MAX_FRAMES': str(STEPS),
        'PORT_CAPTURE': f'{to}/%04ld.ppm', 'PORT_CAPTURE_EVERY': '100',
        'PORT_TRACE_SUMS': f'{to}/sums', 'PORT_TRACE_SUMS_AT': str(step), **settings})


def sums(folder):
    with open(f'{folder}/sums') as f:
        return [line.split() for line in f]


def place(name, level, out, step, again):
    """Where the game's memory differs in a step: both are played once more, and written down there."""
    again('none', level, step)
    again(name, level, step)
    words = []
    for n in ('none', name):
        with open(f'{out}/runs/{n}-{level}/sums.ram', 'rb') as f:
            words.append(memoryview(f.read()).cast('I'))
    for i, (v, w) in enumerate(zip(*words)):
        at = STATE + i * 4 if i < 0x68 else RAM + (i - 0x68) * 4
        if v != w and at not in NOT_COMPARED and not (0x56000000 <= v < 0x60000000 and 0x56000000 <= w < 0x60000000):
            return f'0x{at:08x} is {w:08x} instead of {v:08x}'
    return 'not found when played again'


def differences(name, level, out, again):
    """again(name, level, step): plays it once more"""
    a, b = f'{out}/runs/none-{level}', f'{out}/runs/{name}-{level}'
    x, y = sums(a), sums(b)
    if len(x) != STEPS or len(y) != STEPS:
        return f'{len(x)} and {len(y)} steps'
    for v, w in zip(x, y):
        if v == w:
            continue
        found = [what for i, what in ((2, 'chance'), (3, 'what is played'), (4, 'the sounds in memory')) if v[i] != w[i]]
        if v[1] != w[1] or v[5:] != w[5:]:
            found.append(place(name, level, out, int(v[0]), again))
        return f'step {v[0]}: ' + ', '.join(found)
    pictures = sorted(f for f in os.listdir(a) if f.endswith('.ppm'))
    if len(pictures) < STEPS // 100 - 1:
        return 'no pictures'
    for picture in pictures:
        with open(f'{a}/{picture}', 'rb') as f, open(f'{b}/{picture}', 'rb') as g:
            if f.read() != g.read():
                return f'the picture differs, {picture[:4]}'
    return ''


def spoilt_games(game, folder, level=2):
    """{what: copy of the game with one byte wrong}: of all of the level's pictures the same place, as it is
    not known which one is shown."""
    with open(game, 'rb') as f:
        data = f.read()
    entry = next(e for e in range(0, 26 * 0x70, 0x70) if data[e + 0x0C] == level)

    def blocks(at, count):
        return [(s * 2048, n) for s, n in zip(struct.unpack_from('<7H', data, entry + at), struct.unpack_from('<7H', data, entry + count))][:1]

    def items(at):
        count = struct.unpack_from('<I', data, at)[0]
        return [(n, at + o, size) for n, size, o in struct.iter_unpack('<III', data[at + 4:at + 4 + 12 * count])]

    whole = [(struct.unpack_from('<H', data, entry)[0] * 2048, 0)] + blocks(0x3A, 0x48)
    assets = [(n, at, size) for block, _ in whole for n, at, size in items(block)]
    wrong = {'sprite': bytearray(data), 'sound': bytearray(data), 'object': bytearray(data)}
    for number, at, size in assets:
        if number == 600:
            for _, sprite, size in items(at):
                pixels = struct.unpack_from('<I', data, sprite + 4)[0]
                runs = struct.unpack_from('<H', data, sprite + pixels)[0]
                first = sprite + pixels + 2 + 2 * runs
                wrong['sprite'][first] ^= 1
        elif number == 601:
            _, sound, size = items(at)[0]
            wrong['sound'][sound + size // 2 // 16 * 16 + 5] ^= 1
        elif number == 501:
            wrong['object'][at + 8] ^= 8            # where the first one is
    paths = {}
    for what, copy in wrong.items():
        if copy != data:
            paths[what] = f'{folder}/{what}.blb'
            with open(paths[what], 'wb') as f:
                f.write(copy)
    return paths


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default=f'{ROOT}/port/build-mods')
    ap.add_argument('--levels', default='2,3,5,6,9,11,13,18,22')   # 5, 11, 18, 22: he swims, glides, flies, rides; 9: a boss
    ap.add_argument('--only', help='only these, besides none and all')
    args = ap.parse_args()
    if bad := mods.check():
        sys.exit('\n'.join(f'[{build}] {say}' for build, say in bad))
    cc = os.environ.get('PORT_CC') or sys.exit('PORT_CC: the 32-bit compiler')
    levels, cores = args.levels.split(','), os.cpu_count() or 2
    out = os.path.abspath(args.out)
    sets = {'none': 'none', 'all': 'all', **{n: n for n, m in mods.load().items() if 'pc' in m['builds']}}
    if args.only:
        only = args.only.split(',')
        if unknown := set(only) - set(sets):
            sys.exit(f'no mod {", ".join(sorted(unknown))}')
        sets = {n: w for n, w in sets.items() if n in ('none', 'all', *only)}
    failed = 0
    for name, wanted in sets.items():           # one by one: it writes port/decomp/_auto*.c
        if (ok := configure(name, wanted, out, cc)) is not True:
            sys.exit(f'{name}: cannot configure\n{ok}')
    with ThreadPoolExecutor(2) as pool:
        for name, ok in zip(sets, pool.map(lambda n: build(n, out, max(1, cores // 2)), sets)):
            if ok is not True:
                failed = 1
                print(f'{name}: does not build\n{ok}')
    if failed:
        sys.exit(1)
    wanted, inis = settings_of(out), {}
    for name in ('changed', 'classic'):
        inis[name] = f'{out}/{name}.ini'
        with open(inis[name], 'w') as f:
            f.writelines(f'{k} = {v}\n' for k, v in {**wanted, 'classic': int(name == 'classic')}.items())

    def again(name, level, step=0):
        more = {**CHANGES, 'PORT_CONFIG': inis[name]} if name in inis else {'SKULLMONKEYS_BLB': spoilt[name]} if name in spoilt else {}
        return play(name, level, out, 'all' if name in inis else 'none' if name in spoilt else name, more, step)

    more = levels + [SWIMMING] * (SWIMMING not in levels)
    game = os.environ.get('SKULLMONKEYS_BLB', '')
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(min(6, cores)) as pool:
        spoilt = spoilt_games(game, folder) if game.lower().endswith('.blb') and '2' in levels else {}
        runs = [(n, l) for n in sets for l in levels] + [(n, l) for n in inis for l in more] + [(n, '2') for n in spoilt]
        runs += [('none', SWIMMING)] * (SWIMMING not in levels)
        codes = dict(zip(runs, pool.map(lambda r: again(*r), runs)))
        for name in (*sets, *inis, *spoilt):
            mine = more if name in inis else ['2'] if name in spoilt else levels
            bad = [f'level {l}: exit {codes[n, l]}' for l in mine for n in dict.fromkeys(('none', name)) if codes[n, l]]
            found = [] if bad or name == 'none' else [f'level {l}: {d}' for l in mine if (d := differences(name, l, out, again))]
            say = 'ok'
            if name == 'changed':
                bad = bad or ([] if found else ['the mods change nothing, so classic mode is not checked'])
            elif name in spoilt:
                bad = bad or ([] if found else ['not noticed'])
                say = f'noticed, {found[0]}' if found else ''
                name = f'a wrong {name}'
            else:
                bad += found
            failed |= bool(bad)
            print(f'{name}: ' + ('; '.join(bad) or say))
        if not spoilt:
            print('SKULLMONKEYS_BLB is not a GAME.BLB, so it was not tried if this check notices what is wrong')
    sys.exit(failed)


if __name__ == '__main__':
    main()
