#!/usr/bin/env python3
"""Check that white phantoms (mods/phantoms) leave the game exactly as it was.

    tools/check_phantoms.py PORT [--levels 2,3,...] [--steps N] [--jobs N]

Plays the same buttons in each level without phantoms, twice; with them, so that deaths are written down;
and with many of them to be seen: those deaths, messages all along the way he goes, and a file full of
nonsense. After every step all 2 MB of the game's memory have to be the same, and at the end the buttons and
check sums of the recording (what he has, and chance). The picture has to differ, or nothing was tried.
Every death says which version of the program made it. With as many deaths as are kept at most, the next one has
the whole file written anew: the oldest thousand go, and the others have to stay as they were, with their versions.
Last, a message is written in the pause menu, which has to leave the same game as a pause in which nothing was done.
"""
import argparse
import ctypes
import os
import re
import subprocess
import sys
import tempfile
import threading
import zlib
from concurrent.futures import ThreadPoolExecutor

from check_replays import ROOT, buttons

NONSENSE = """skullmonkeys phantoms 1
death 999 1
p 1 1 1 1 1 1
end
g 5 5 5
say {level} 1 ESCAPE \x1b[31m %s%n%x
p ffffffff 99999 3 10000 {x} {y}
end
say {level} 1 A PICTURE THAT IS NOT THERE
p {sprite} 99999 3 10000 {x} {y}
end
say {level} 1 {long}
p {sprite} 0 0 7fffffff {x} {y}
end
message {level} 1 -1 999999 3 4 5
p {sprite} 0 0 10000 {x} {y}
end
death {level} 1
g 100 1 1
p {sprite} 0 0 10000 {x} {y}
g 2000000000 30000 30000
end
death {level} 1 99999 -99999
p {sprite} 0 0 10000 {x} {y}
end
death {level} 1 {x} {y}
made {long}
made \x1b[31m%s%n
p 1 0 0 10000 {x} {y}
made
end
made of nothing
death {level} 1
p {sprite} -7 9 10000 99999 {y}
"""


# What a file can say of the version, and what is left of that when it is written again.
MADE = [('', ''), ('made v0.1-3-gabcdef0\n', 'made v0.1-3-gabcdef0\n'), ('made ' + 39 * 'v' + '\n', 'made ' + 39 * 'v' + '\n'),
        ('made ' + 40 * 'v' + '\n', ''), ('made ' + 600 * 'v' + '\n', ''), ('made two words\n', ''), ('made \x1b[31m\n', '')]
MOST_DEATHS, FEWER = 10000, 1000            # as in phantom_files.c
HEAD = 'skullmonkeys phantoms 1\n'


def fixed_places():
    """No random addresses, so that a pointer in the game's memory is the same number in both runs."""
    ctypes.CDLL(None).personality(0x0040000)


def run(port, out, name, level, steps, keys, folder=None, **extra):
    pipe, sums = f'{out}/{name}.fifo', []
    os.mkfifo(pipe)

    def listen():
        with open(pipe, 'rb') as f:
            while head := f.read(12):
                sums.append(zlib.crc32(f.read(int.from_bytes(head[8:12], 'little'))))

    ear = threading.Thread(target=listen)
    ear.start()
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_MAX_FRAMES=str(steps), PORT_LEVEL=str(level),
               PORT_AUTOINPUT=keys, PORT_TRACE_FIFO=pipe, PORT_TRACE_REGION='full', PORT_TRACE_RAW='1',
               PORT_RECORD=f'{out}/{name}.replay', PORT_LOG_EVENTS='1', PORT_CAPTURE=f'{out}/{name}.ppm', PORT_CAPTURE_FRAME='160', **extra)
    if folder:
        env['PORT_PHANTOMS'] = folder
    with open(f'{out}/{name}.log', 'w') as log:
        code = subprocess.run(['timeout', '100', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                              preexec_fn=fixed_places).returncode
    if not sums and ear.is_alive():         # it never opened the pipe
        os.close(os.open(pipe, os.O_WRONLY))
    ear.join()
    return code, sums


def recording(out, name, all_of_it=True):
    with open(f'{out}/{name}.replay') as f:
        return [l for l in f if l[:2] in (('k ', 's ', 'g ', 'p ') if all_of_it else ('s ',)) or l.startswith('steps')]


def events(out, name):
    with open(f'{out}/{name}.log', errors='replace') as f:
        return [l for l in f if 'event:' in l]


def compare(a, b):
    if a[0] or b[0]:
        return f'exit {a[0]} and {b[0]}'
    if len(a[1]) != len(b[1]) or len(a[1]) < 100:
        return f'{len(a[1])} and {len(b[1])} steps'
    return next((f'memory differs from step {i} on' for i, (x, y) in enumerate(zip(a[1], b[1])) if x != y), '')


def crowd(out, level, folder):
    """Messages every 60 steps of his way, and the nonsense."""
    look, at, step, marks = None, [0, 0], 0, []
    with open(f'{out}/{level}-plain.replay') as f:
        for l in f:
            w = l.split()
            if l.startswith('p '):
                look = w[1:5]
            elif l.startswith('g ') and look:
                for _ in range(int(w[1])):
                    at = [at[0] + int(w[2]), at[1] + int(w[3])]
                    if step % 60 == 0 and int(look[0], 16):
                        marks.append((list(look), list(at)))
                    step += 1
    if not marks:
        return 0
    with open(f'{folder}/friend.phantoms', 'w') as f:
        f.write('skullmonkeys phantoms 1\n')
        for i, (p, (x, y)) in enumerate(marks):
            f.write(f'message {level} 1 {i % 14} {i % 40} {i % 6} 3 4\n' if i % 2 else f'say {level} 1 WHO GOES THERE? NUMBER {i}, AND NOT THE LAST!\n')
            f.write(f'p {" ".join(p)} {x} {y}\nend\n')
    with open(f'{folder}/nonsense.phantoms', 'w') as f:
        f.write(NONSENSE.format(level=level, sprite=marks[0][0][0], x=marks[0][1][0], y=marks[0][1][1], long='LONG ' * 40))
        f.write('\0\xff' * 3000)
    return len(marks)


def deaths(folder):
    """The text of each death in own.phantoms."""
    try:
        with open(f'{folder}/own.phantoms') as f:
            text = f.read()
    except FileNotFoundError:
        return []
    return re.findall(r'^death .*?^end\n', text, re.M | re.S) if text.startswith(HEAD) else []


def fill(folder):
    """As many deaths of another level before his own as are kept at most. Gives what has to stay after one more."""
    had = deaths(folder)
    new = [(f'death 99 1 {i} 7\n', *MADE[i % len(MADE)], f'p 5 1 0 10000 {i} 7\nend\n') for i in range(MOST_DEATHS - len(had))]
    with open(f'{folder}/own.phantoms', 'w') as f:
        f.write(HEAD + ''.join(a + given + z for a, given, _, z in new) + ''.join(had))
    return ([a + left + z for a, _, left, z in new] + had)[FEWER:]


def check_deaths(port, folder, kept, died):
    """What was there is still there, and what came to it is of this version."""
    now = deaths(folder)
    if now[:len(kept)] != kept:
        return 'deaths of before are not as they were'
    version = subprocess.run([port, '--version'], stdin=subprocess.DEVNULL, capture_output=True, text=True).stdout
    if len(now) != len(kept) + died or not all(d.split('\n', 1)[1].startswith(f'made {version}p ') for d in now[len(kept):]):
        return f'not {died} new deaths of this version'
    return ''


def check(port, out, level, steps, extra):
    keys, folder = buttons(level, steps, False), f'{out}/marks-{level}'
    os.mkdir(folder)
    plain = run(port, out, f'{level}-plain', level, steps, keys, **extra)
    bad = compare(plain, run(port, out, f'{level}-again', level, steps, keys, **extra))
    if bad:
        return f'level {level}: not the same twice without phantoms, so nothing is known: {bad}', 0, 0
    first = compare(plain, run(port, out, f'{level}-first', level, steps, keys, folder, **extra))
    died = sum('event: died' in l for l in events(out, f'{level}-first'))
    bad = first or check_deaths(port, folder, [], died)
    messages = crowd(out, level, folder)
    kept = fill(folder) if died else []
    bad = bad or compare(plain, run(port, out, f'{level}-crowd', level, steps, keys, folder, **extra))
    for name in ('first', 'crowd'):
        if not bad and recording(out, f'{level}-plain') != recording(out, f'{level}-{name}'):
            bad = f'{name}: another recording'
        if not bad and events(out, f'{level}-plain') != events(out, f'{level}-{name}'):
            bad = f'{name}: other events'
    with open(f'{out}/{level}-plain.ppm', 'rb') as f, open(f'{out}/{level}-crowd.ppm', 'rb') as g:
        if not bad and f.read() == g.read():
            bad = 'the picture is the same, so no phantom was there'
    bad = bad or check_deaths(port, folder, kept, died)
    return bad and f'level {level}: {bad}', messages, died


def writing(port, out):
    """Pause, open the page, spell a word, leave it, resume; then the same time in the plain pause menu."""
    at, steps = 200, []
    for mask in ['800'] + ['0'] * 5 + ['4000', '40', '4000', '40'] + ['4000'] * 8 + ['2000'] + ['4000'] * 5 + ['800', '4000', '40'] + ['0'] * 2:
        steps.append((at, mask))
        at += 10
    after = f'{at}-{at + 2}:800,{at + 60}-{at + 200}:2000,{at + 100}-{at + 110}:40'
    folder = f'{out}/written'
    os.mkdir(folder)
    run(port, out, 'write', 6, at + 300, ','.join(f'{t}-{t + 2}:{m}' for t, m in steps) + ',' + after, folder, PORT_MENU='1')
    run(port, out, 'wait', 6, at + 300, '200-202:800,' + after, PORT_MENU='1')
    try:
        with open(f'{folder}/own.phantoms') as f:
            if not re.search(r'^say 6 1 [A-Z]+\nmade \S+$', f.read(), re.M):
                return 'the message was not written'
    except FileNotFoundError:
        return 'the message was not written'
    a, b = recording(out, 'write'), recording(out, 'wait')
    return '' if a == b and len(a) > 5 else 'writing a message changes the game'


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port')
    ap.add_argument('--levels', default='2,3,4,5,6,7,8,9,11,13,16,17,18')
    ap.add_argument('--steps', type=int, default=1200)
    ap.add_argument('--jobs', type=int, default=min(8, os.cpu_count() or 1))
    ap.add_argument('--klassic', action='store_true')
    ap.add_argument('--out')
    args = ap.parse_args()
    port, extra = os.path.abspath(args.port), {'PORT_CLASSIC': '1'} if args.klassic else {}
    with tempfile.TemporaryDirectory() as temp:
        out = os.path.abspath(args.out or temp)
        os.makedirs(out, exist_ok=True)
        with ThreadPoolExecutor(args.jobs) as pool:
            wrote = pool.submit(writing, port, out)
            done = list(pool.map(lambda l: check(port, out, int(l), args.steps, extra), args.levels.split(',')))
        bad = [d[0] for d in done if d[0]] + [w for w in [wrote.result()] if w]
        print('\n'.join(bad + [f'{sum(not d[0] for d in done)} of {len(done)} levels the same in every byte of {args.steps} steps, '
                               f'with {sum(d[1] for d in done)} messages and {sum(d[2] for d in done)} deaths']))
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
