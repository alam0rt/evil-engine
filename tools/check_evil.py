#!/usr/bin/env python3
"""Check evil mode (mods/evil-mode): where a death leads, and that it is not there when it is off.

    tools/check_evil.py PORT [--out DIR]

Random buttons are pressed in some stages until he has died a few times. In evil mode each death has to be followed by the first
level, without it by the same stage; and in evil mode nothing bounces off a checkpoint. Then a saved game of each kind goes on
from the menu: after a death in the evil one it is erased, and only that one. SKULLMONKEYS_BLB is the game's data.
"""
import argparse
import os
import re
import struct
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from check_replays import ROOT, buttons


def play(port, out, name, **more):
    home = f'{out}/{name}'
    os.makedirs(home, exist_ok=True)
    with open(f'{home}/new.ini', 'w') as f:
        f.write('wide = 0\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'XDG_'))}
    env.update(HOME=home, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home, PORT_CONFIG=f'{home}/new.ini', SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1',
               PORT_LOG_EVENTS='1', **more)
    with open(f'{home}/log', 'w') as f:
        code = subprocess.run(['timeout', '150', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=f).returncode
    with open(f'{home}/log', errors='replace') as f:
        return code, f.read()


def stage(port, out, level, part, evil):
    """What follows each death: (level, part) of the next stage."""
    code, log = play(port, out, f'{level}-{part}-{evil}', PORT_LEVEL=str(level), PORT_STAGE=str(part), PORT_EVIL=str(evil), PORT_MAX_FRAMES='6000',
                     PORT_AUTOINPUT=buttons(level * 10 + part, 6000, False))
    events = re.findall(r'event: (stage start|stage left|died|bounce|new game), kind (-?\d+), count (-?\d+)', log)
    here, deaths, bad, was_dead = (level, part), 0, [], 0
    for what, kind, count in events:
        if what == 'died':
            deaths += 1
            was_dead = 1
        elif what == 'stage start':
            now = (int(kind), int(count))
            if here[0] == 5 and now == (2, 1) and not was_dead:
                bad.append('being lost with Finn counts as a death')
            if was_dead and evil and now != (2, 1):
                bad.append(f'a death in {here} leads to {now}')
            if was_dead and not evil and now != here:
                bad.append(f'without it: a death in {here} leads to {now}')
            here, was_dead = now, 0
        elif what == 'bounce' and kind == '1' and evil:
            bad.append(f'he bounces off a checkpoint in {here}')
    if code:
        bad.append(f'exit {code}')
    return f'level {level} part {part}, {"evil" if evil else "as always"}: {deaths} deaths', deaths, bad


def saved(level, evil, order):
    """A game as port/spec/saves.c keeps it: ReSkullpted, with the box or without."""
    game = struct.pack('<BBH6B6BI', 2 | (1 << 4 << 2 if evil else 0), level, 10, *[5, 0, 0, 0, 0, 0], *[0] * 6, order)
    return game + struct.pack('<I', 1 + sum(game))


def goes_on(port, out, evil):
    """Continue, with the game of this kind as the newest of two."""
    name = f'saved-{evil}'
    file = f'{out}/{name}.sav'
    os.makedirs(out, exist_ok=True)
    with open(file, 'wb') as f:
        f.write((b'SKMSAVE1' + saved(7, evil, 2) + saved(6, not evil, 1)).ljust(8 + 32 * 24, b'\0'))
    keys = '200-202:40,' + ','.join(f'{int(a) + 600}-{int(b) + 600}:{c}' for a, b, c in re.findall(r'(\d+)-(\d+):(\w+)', buttons(5, 7000, False)))
    code, log = play(port, out, name, PORT_MENU='1', PORT_SAVES=file, PORT_MAX_FRAMES='7600', PORT_AUTOINPUT=keys)
    events = re.findall(r'event: (stage start|died), kind (\d+), count (\d+)', log)
    after = [events[i + 1][1:] for i in range(len(events) - 1) if events[i][0] == 'died' and events[i + 1][0] == 'stage start']
    with open(file, 'rb') as f:
        data = f.read()
    levels = [data[8 + 1], data[8 + 24 + 1]]
    bad = [f'exit {code}'] if code else []
    if not events or events[0] != ('stage start', '7', '1'):
        bad.append(f'it does not go on at level 7: {events[:1]}')
    if len(after) < 2:
        bad.append('he did not die often enough')
    if any((a == ('2', '1')) != bool(evil) for a in after):
        bad.append(f'deaths lead to {after}')
    if levels != ([0, 6] if evil else [7, 6]):
        bad.append(f'the saved games are {levels}')
    return f'a saved game, {"evil" if evil else "as always"}: {len(after)} deaths', bad


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    p.add_argument('--out')
    p.add_argument('--jobs', type=int, default=6)
    a = p.parse_args()
    if not os.environ.get('SKULLMONKEYS_BLB'):
        sys.exit('SKULLMONKEYS_BLB is not set')
    out, port = a.out or tempfile.mkdtemp(prefix='check_evil.'), os.path.abspath(a.port)
    jobs = [(level, part, evil) for level, part in ((2, 1), (2, 3), (3, 2), (5, 1), (6, 1), (7, 2), (9, 1), (11, 1), (13, 1), (18, 1)) for evil in (1, 0)]
    failed, deaths = 0, [0, 0]
    with ThreadPoolExecutor(a.jobs) as pool:
        for (_, _, evil), (name, n, bad) in zip(jobs, pool.map(lambda j: stage(port, out, *j), jobs)):
            print(f'{name}: {"; ".join(sorted(set(bad))) or "ok"}', flush=True)
            failed += bool(bad)
            deaths[evil] += n
        for name, bad in pool.map(lambda e: goes_on(port, out, e), (1, 0)):
            print(f'{name}: {"; ".join(bad) or "ok"}', flush=True)
            failed += bool(bad)
    print(f'{deaths[1]} deaths in evil mode, {deaths[0]} without it, {failed} runs with mistakes')
    sys.exit(bool(failed or min(deaths) < 5))


if __name__ == '__main__':
    main()
