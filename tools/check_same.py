#!/usr/bin/env python3
"""Do two builds play the same game? Such as the 32-bit one and that of make BITS=64.

    tools/check_same.py build/skullmonkeys build64/skullmonkeys [--kinds plain,mods,wide] [--levels 2,3] [--jobs N] [--out DIR]
        [--random 98]

SKULLMONKEYS_BLB names the game's data. The first build records a run of each level (tools/check_replays.py); then both
play it. The sums in the recording have to be the same, and for each step those of all of the console's memory
(PORT_TRACE_SUMS, port/spec/port_trace.c). Of a step that differs it says in which blocks of 64 KB.
--random: instead, so many runs of tools/play_random.py, from its number --first-run on.
"""
import argparse
import os
import shutil
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import check_replays as replays
import play_random

FIRST = ['the step', 'the GameState', 'chance', 'what was played', "the sounds' memory"]        # then the blocks


def differs(a, b):
    """Of two files of sums."""
    with open(a) as f, open(b) as g:
        one, two = f.read().split('\n'), g.read().split('\n')
    if len(one) < 20 or len(one) != len(two):
        return f'{len(one) - 1} and {len(two) - 1} steps'
    bad = [(x.split(), y.split()) for x, y in zip(one, two) if x != y]
    if not bad:
        return ''
    where = [FIRST[i] if i < len(FIRST) else f'{0x80000000 + (i - len(FIRST)) * 0x10000:08x}' for i, (x, y) in enumerate(zip(*bad[0])) if x != y]
    return f'the memory differs in {len(bad)} of {len(one) - 1} steps, first in step {bad[0][0][0]}: {", ".join(where)}'


def check(first, second, out, kind, level, steps):
    name, extra = f'{out}/{kind}-{level}', replays.KINDS[kind]
    code, _ = replays.run(first, name + '.record', steps, PORT_LEVEL=str(level), PORT_RECORD=name + '.replay',
                          PORT_AUTOINPUT=replays.buttons(level, steps, kind == 'pauses'), **extra)
    if code or not os.path.exists(name + '.replay'):
        return f'{kind}, level {level}: recording failed, exit {code}'
    for port, which in ((first, 'first'), (second, 'second')):
        length, (code, said) = replays.play(port, name + '.replay', f'{name}.{which}', {**extra, 'PORT_TRACE_SUMS': f'{name}.{which}.sums'})
        if code or not said or 'the same in all' not in said[-1]:
            return f'{kind}, level {level}, the {which}: ' + (f'exit {code}; ' if code else '') + ('; '.join(said) or 'nothing was played')
    found = differs(f'{name}.first.sums', f'{name}.second.sums')
    return f'{kind}, level {level}: {found}' if found else length


def check_random(first, second, out, number):
    chosen = play_random.settings(number, 1500)
    steps = int(chosen.pop('PORT_MAX_FRAMES'))
    for port, which in ((first, 'first'), (second, 'second')):
        home = f'{out}/{number}-{which}.home'
        shutil.rmtree(home, ignore_errors=True)         # what the run before saved
        os.makedirs(home)
        code, _ = replays.run(port, f'{out}/{number}.{which}', steps, **{**chosen, 'HOME': home, 'XDG_DATA_HOME': home, 'PORT_CONFIG': home + '/own.ini',
                                                                       'PORT_TRACE_SUMS': f'{out}/{number}.{which}.sums'})
        if code:
            return f'random {number}, the {which}: exit {code}'
    found = differs(f'{out}/{number}.first.sums', f'{out}/{number}.second.sums')
    with open(f'{out}/{number}.first.sums') as f:
        played = len(f.readlines())
    return f'random {number}, level {chosen["PORT_LEVEL"]}: {found}' if found else played


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('first', type=os.path.abspath)
    ap.add_argument('second', type=os.path.abspath)
    ap.add_argument('--levels', default='2,3,4,5,6,7,8,9,11,13,16,17,18')
    ap.add_argument('--kinds', default='plain,mods,wide')
    ap.add_argument('--steps', type=int, default=2000)
    ap.add_argument('--jobs', type=int, default=3)
    ap.add_argument('--out')
    ap.add_argument('--random', type=int, default=0)
    ap.add_argument('--first-run', type=int, default=0)
    args = ap.parse_args()
    # Pointers to what the port made itself are in the memory too. The sums leave out what is in the program or right behind it, so
    # the system has to put it at the same place each time, and malloc() all that it gives behind it.
    os.environ['MALLOC_MMAP_THRESHOLD_'] = str(1 << 30)
    if shutil.which('setarch') and not os.environ.get('CHECK_SAME'):
        os.execvpe('setarch', ['setarch', '-R', sys.executable, *sys.argv], {**os.environ, 'CHECK_SAME': '1'})
    with tempfile.TemporaryDirectory() as temp:
        out = os.path.abspath(args.out or temp)
        os.makedirs(out, exist_ok=True)
        jobs = [(k, int(l)) for k in args.kinds.split(',') for l in args.levels.split(',')]
        with ThreadPoolExecutor(args.jobs) as pool:
            if args.random:
                done = list(pool.map(lambda n: check_random(args.first, args.second, out, n), range(args.first_run, args.first_run + args.random)))
            else:
                done = list(pool.map(lambda j: check(args.first, args.second, out, *j, args.steps), jobs))
        bad = [d for d in done if isinstance(d, str)]
        print('\n'.join(bad + [f'{len(done) - len(bad)} of {len(done)} the same, {sum(d for d in done if isinstance(d, int))} steps']))
        if not args.random and 'plain' in args.kinds.split(',') and not replays.spoilt(args.second, out, int(args.levels.split(',')[0])):
            bad.append('')
            print('a recording with a press less was not noticed')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
