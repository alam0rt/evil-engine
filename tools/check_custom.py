#!/usr/bin/env python3
"""Check what of the disc's order a custom game shows: films and pictures come once, before a level's first part.

    tools/check_custom.py PORT

Starts parts of levels from the pause menu, plays a bonus room to its end, and chooses there. The log says what
is shown, also without an image of the disc. Needs the level data (SKULLMONKEYS_BLB).
"""
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

from check_replays import ROOT

START = '150-152:800,180-182:4000,210-212:40,240-242:40,270-272:40'     # pause, Custom Game, this level, Start
# Right and jump, to the end of Worm Graveyard's bonus room.
WALK = ',460-1140:2000,' + ','.join(f'{t}-{t + 20}:40' for t in range(480, 1120, 45))
RUNS = [        # name, level, part, buttons after START, what is to be shown from the menu's Start on
    ('part 1', 3, 1, '', ['film GASS', 'picture TMPL', 'level TMPL', 'stage 3 1']),
    ('part 1 without a film', 2, 1, '', ['picture SCIE', 'level SCIE', 'stage 2 1']),
    ('part 3', 3, 3, '', ['short loading picture', 'level TMPL', 'stage 3 3']),
    ('after a bonus room, Next Level', 23, 6, WALK + ',1200-1202:40',
     ['short loading picture', 'level MOSS', 'stage 23 6', 'picture KLOG', 'level KLOG', 'stage 24 1']),
    ('after a bonus room, Play Again', 23, 6, WALK + ',1180-1182:8000,1200-1202:40',
     ['short loading picture', 'level MOSS', 'stage 23 6', 'short loading picture', 'stage 23 6']),
]


def check(port, out, number):
    name, level, part, keys, want = RUNS[number]
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(HOME=out, XDG_DATA_HOME=out, SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_MENU='1',
               PORT_LOG_EVENTS='1', PORT_LEVEL=str(level), PORT_STAGE=str(part), PORT_AUTOINPUT=START + keys,
               PORT_MAX_FRAMES='1300' if keys else '400')
    log = f'{out}/{number}.log'
    with open(log, 'w') as f:
        code = subprocess.run(['timeout', '100', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=f).returncode
    shown = None
    with open(log, errors='replace') as f:
        for line in f:
            if 'event: new game' in line and shown is None:
                shown = []
            elif shown is not None and 'order: ' in line:
                shown.append(line.split('order: ')[1].strip())
            elif shown is not None and 'event: stage start' in line:
                words = line.replace(',', '').split()
                shown.append(f'stage {words[words.index("kind") + 1]} {words[words.index("count") + 1]}')
    return '' if not code and shown == want else f'{name}: exit {code}, {shown} and not {want}'


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    port = os.path.abspath(sys.argv[1])
    with tempfile.TemporaryDirectory() as out, ThreadPoolExecutor(3) as pool:
        bad = [b for b in pool.map(lambda n: check(port, out, n), range(len(RUNS))) if b]
    print('\n'.join(bad + [f'{len(RUNS) - len(bad)} of {len(RUNS)} custom games show what they should']))
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
