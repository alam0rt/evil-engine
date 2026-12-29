#!/usr/bin/env python3
"""Check what speedrun timers are told (mods/splits), as LiveSplit and as a program that reads the game's memory.

    tools/check_splits.py PORT [--out DIR]
    tools/check_splits.py --watch PID          the numbers of a game that is running, once a second

A new game is begun from the menu and its first stages are finished with a debugger. This listens as LiveSplit does,
and reads the block of mods/splits/include/splits.h from outside meanwhile. Needs gdb; SKULLMONKEYS_BLB is the game's data.
"""
import argparse
import os
import re
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
from concurrent.futures import ThreadPoolExecutor

from check_replays import ROOT

MARK = b'SKULLMONKEYS-RUN'
NAMES = ['size', 'state', 'kind', 'games', 'level', 'stage', 'stageSteps', 'gameSteps', 'stagesDone', 'deaths', 'loaded']


def find(pid):
    """Where the block is in that process: in memory that can be written and belongs to the program."""
    with open(f'/proc/{pid}/maps') as maps, open(f'/proc/{pid}/mem', 'rb', 0) as mem:
        for line in maps:
            m = re.match(r'(\w+)-(\w+) rw\S+ \S+ \S+ \S+\s+(/\S*skullmonkeys\S*)$', line)
            if m:
                start = int(m[1], 16)
                mem.seek(start)
                at = mem.read(int(m[2], 16) - start).find(MARK)
                if at >= 0:
                    return start + at
    return None


def read(pid, at):
    with open(f'/proc/{pid}/mem', 'rb', 0) as mem:
        mem.seek(at + len(MARK))
        return dict(zip(NAMES, struct.unpack(f'<{len(NAMES)}I', mem.read(4 * len(NAMES)))))


class LiveSplit:
    """Its server, as far as the game speaks with it."""
    def __init__(self):
        self.lines, self.s = [], socket.create_server(('127.0.0.1', 0))
        self.port = self.s.getsockname()[1]
        threading.Thread(target=self.listen, daemon=True).start()

    def listen(self):
        while True:
            c, _ = self.s.accept()
            for line in c.makefile(newline='\n'):
                self.lines.append(line.rstrip('\r\n'))


def play(port, out, name, split, server):
    home = f'{out}/{name}'
    os.makedirs(home, exist_ok=True)
    live = LiveSplit() if server else None
    with open(f'{home}/new.ini', 'w') as f:
        f.write(f'livesplit = {split}\n')
    with open(f'{home}/gdb', 'w') as f:
        f.write('set pagination off\nset confirm off\nset breakpoint pending on\nbreak evil_stage if left == 0\ndisable 1\ntbreak evil_game\nrun\nenable 1\ncontinue\n')
        for following in (2, 3, 99, 99):    # he plays a little, then the stage leads to that part; 99 = the next level. The last is the page with the results
            f.write(f"disable 1\ntbreak port_view_update\nignore $bpnum 400\ncontinue\n"
                    f"set *(unsigned char *)((char *)&g_GameStateBase + 0x148) = {following}\nenable 1\ncontinue\n")
        f.write('disable 1\ntbreak port_view_update\nignore $bpnum 400\ncontinue\ncall (void)evil_game(EVIL_GAME_FINISHED, 1000, 0)\ncontinue\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'XDG_'))}
    env.update(HOME=home, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home, PORT_CONFIG=f'{home}/new.ini', SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1',
               PORT_LOG_EVENTS='1', PORT_MAX_FRAMES='4000', PORT_MENU='1', PORT_LIVESPLIT=str(live.port if live else 1),
               PORT_AUTOINPUT='200-202:40,240-242:1000,260-262:1000,280-282:1000,320-322:40')   # New Game, up to START
    with open(f'{home}/log', 'w') as f:
        gdb = subprocess.Popen(['timeout', '100', 'gdb', '-nx', '-batch', '-x', f'{home}/gdb', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=f)
    seen, pid, at = [], None, None
    while gdb.poll() is None:
        try:
            if not pid:
                pid = next((int(p) for p in os.listdir('/proc') if p.isdigit() and os.path.realpath(f'/proc/{p}/exe') == port and f'PORT_CONFIG={home}/'.encode() in open(f'/proc/{p}/environ', 'rb').read()), None)
            elif not at:
                at = find(pid)
            else:
                now = read(pid, at)
                if not seen or now != seen[-1]:
                    seen.append(now)
        except OSError:
            pid = at = None
        time.sleep(0.005 if at else 0.05)
    with open(f'{home}/log', errors='replace') as f:
        log = f.read()
    return seen, live.lines if live else None, log


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port', nargs='?')
    p.add_argument('--out')
    p.add_argument('--watch', type=int)
    a = p.parse_args()
    if a.watch:
        at = find(a.watch) or sys.exit('the mark is not there')
        while True:
            print(read(a.watch, at), flush=True)
            time.sleep(1)
    if not a.port or not os.environ.get('SKULLMONKEYS_BLB'):
        p.error('PORT and SKULLMONKEYS_BLB are needed')
    out, port = a.out or tempfile.mkdtemp(prefix='check_splits.'), os.path.realpath(a.port)
    bad = 0
    with ThreadPoolExecutor(4) as pool:
        tries = [('stage', 1, 3), ('level', 2, 2), ('off', 0, 0), ('nobody', 1, None)]
        for (name, _, splits), run in zip(tries, pool.map(lambda t: play(port, out, t[0], t[1], t[2] is not None), tries)):
            wrong = judge(splits, *run)
            print(f'{name}: {"; ".join(wrong) or "ok"}', flush=True)
            bad += bool(wrong)
    sys.exit(bool(bad))


def judge(splits, seen, lines, log):
    """What is wrong, in words."""
    wrong, last = [], seen[-1] if seen else {}
    want = dict(size=60, state=3, kind=2, games=1, level=3, stage=1, stagesDone=3, deaths=0, loaded=0)
    if {k: last.get(k) for k in want} != want:
        wrong.append(f'the block ends as {last}, not {want}')
    if not {1, 2} <= {b['state'] for b in seen}:
        wrong.append('no playing or no time between stages was seen')
    if any(b['state'] == 2 and a['state'] == 2 and a['gameSteps'] != b['gameSteps'] for a, b in zip(seen, seen[1:]) if a['games']):
        wrong.append('time passes between the stages')
    if splits is None:
        if 'LIVESPLIT DOES NOT ANSWER' not in log:
            wrong.append('it does not say that nobody answers')
        return wrong
    orders = [x for x in lines if not x.startswith('setgametime ')]
    if orders != (['reset', 'starttimer', 'alwayspausegametime'] + ['split'] * splits if splits else []):
        wrong.append(f'LiveSplit was told {orders}')
    times = [sum(float(t) * 60 ** i for i, t in enumerate(reversed(x.split()[1].split(':')))) for x in lines if x.startswith('setgametime ')]
    if times != sorted(times) or splits and (times[0] != 0 or round(times[-1] * 50) != last.get('gameSteps')):
        wrong.append(f'the times go from {times[:1]} to {times[-1:]}, and the game has {last.get("gameSteps")} steps')
    return wrong


if __name__ == '__main__':
    main()
