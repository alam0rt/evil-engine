#!/usr/bin/env python3
"""Check watching another player (mods/network): what is shown has to be the same game, however the lines come. Of two stages that
come before the first could be shown only the second is.

    tools/check_network.py PORT [--net EVIL_NET] [--out DIR]

First without a network. The port records some stages; then this script stands in for evil-net and gives them to a second port as
another player's: all at once, drop by drop, with gaps in which it has to wait, two stages one after the other, one that is left
in the middle, and with a pause and a leave by the one who watches. The check sums in the runs tell if it was the same game.
Two more runs say that the player had what nobody can have; the game only has to stay whole.
With --net two ports play and watch through two real evil-net programs, on this computer only, and give each other a map and a run:
the map has to be the same file afterwards, and only once although it is taken twice; the run has to play as it did.
SKULLMONKEYS_BLB is the game's data.
"""
import argparse
import os
import random
import re
import subprocess
import sys
import tempfile
import time
from concurrent.futures import ThreadPoolExecutor

from check_replays import ROOT, buttons

STAGES = {'a': (2, 1, 1000, 21), 'b': (6, 1, 700, 22), 'c': (7, 1, 800, 23)}
NAMES = {2: 'SCIE', 6: 'BOIL', 7: 'SNOW'}
GO = 'ready 0;lobby 1 THE PIT;member 0 1 2 1 v ANN;member 1 0 0 0 v BOB;WATCH'
# What the stand-in does. +x: a whole run; x5: so many steps at a time; !: only half of it; ?x and #x: with odd things in the pockets.
PLANS = {
    'at once':        ([GO, '+a', '+b', 'unwatched'], 'b', ''),
    'drop by drop':   ([GO, 'a5', '+c', 'unwatched'], 'ac', ''),
    'with gaps':      ([GO, 'a200', 'b150', 'unwatched'], 'ab', ''),
    'left in it':     ([GO, 'a300!', '+b', 'alone'], 'b', ''),
    'it is over':     ([GO, 'c100', 'alone'], 'c', ''),
    'a pause':        ([GO, '+c', 'unwatched'], 'c', '500-503:800,560-563:800'),
    'leaving':        ([GO, 'c5'], '', '500-503:800,560-563:1000,580-583:1000,620-623:40,680-683:40'),
    'all of it':      ([GO, '?a5', '?b', 'unwatched'], '', ''),
    'odd things':     ([GO, '#a5', '#c', 'unwatched'], '', ''),
}


def environment(home, **more):
    env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'XDG_')) or k == 'SKULLMONKEYS_BLB'}
    os.makedirs(home, exist_ok=True)
    with open(f'{home}/new.ini', 'w') as f:
        f.write(f'wide = 0\nspectate = {int(more.pop("spectate", 0))}\n')
    env.update(HOME=home, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home, PORT_CONFIG=f'{home}/new.ini', SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1',
               PORT_NETWORK=home, **more)
    return env


def play(port, env, log, patience=150):
    with open(log, 'w') as f:
        code = subprocess.run(['timeout', str(patience), port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT).returncode
    with open(log, errors='replace') as f:
        return code, f.read()


def record(port, out, name):
    level, stage, steps, seed = STAGES[name]
    env = environment(f'{out}/{name}', PORT_FAST='1', PORT_LEVEL=str(level), PORT_STAGE=str(stage), PORT_RECORD=f'{out}/{name}.replay',
                      PORT_AUTOINPUT=buttons(seed, steps, False), PORT_MAX_FRAMES=str(steps))
    play(port, env, f'{out}/{name}.log')
    with open(f'{out}/{name}.replay') as f:
        return f.read()


def lines(run):
    """The start of a run, and then its buttons and sums as they come while it is played: (step, line)."""
    start, after, at = [], [], 0
    sums = [line for line in run.split('\n') if line.startswith('s ')]
    for line in run.split('\n')[1:]:
        what = line.split(' ')[0]
        if what in ('made', 'stage', 'kind', 'seed', 'player', 'buttons', 'view', 'set'):
            start.append(line)
        elif what == 'k':
            n, held, pressed = line.split(' ')[1:]
            for _ in range(int(n)):
                at += 1
                after.append((at, f'k 1 {held} {pressed}'))
                if at % 50 == 0:
                    after.append((at, sums[at // 50 - 1]))
    return start, after


def stand_in(folder, plan):
    """This script as evil-net."""
    def say(line):
        sys.stdout.write(line + '\n')
        sys.stdout.flush()

    def a_run(name, each, leaves, odd=''):
        with open(f'{folder}/{name}.replay') as f:
            start, after = lines(f.read())
        if odd:
            has = 'ff' * 64 if odd == '?' else random.Random(name).randbytes(64).hex()
            start = ['player ' + has if line.startswith('player') else line for line in start]
            after = [(at, line) for at, line in after if line[0] == 'k']
        say('begin')
        for line in start:
            say('run ' + line)
        if leaves:
            after = after[:len(after) // 2]
        for i in range(0, len(after), each or len(after)):
            sys.stdout.write(''.join(f'run {line}\n' for _, line in after[i:i + (each or len(after))]))
            sys.stdout.flush()
            if each:
                time.sleep(0.02 if each < 50 else 0.7)
        say('end')

    for what in PLANS[plan][0]:
        if what.endswith('WATCH'):
            for line in what.split(';')[:-1]:
                say(line)
            while not sys.stdin.readline().startswith('watch 0'):
                pass
        elif what[0] in '?#':
            a_run(what[1], int(what[2:] or 0), False, what[0])
        elif what[0] == '+':
            a_run(what[1], 0, False)
        elif what[1:].strip('!').isdigit():
            a_run(what[0], int(what[1:].strip('!')), what.endswith('!'))
        else:
            say(what)
    with open(f'{folder}/{plan.replace(" ", "-")}.heard', 'w') as f:
        f.writelines(sys.stdin)


def watch(port, out, plan):
    name = plan.replace(' ', '-')
    helper = f'{out}/{name}.sh'
    with open(helper, 'w') as f:
        f.write(f'#!/bin/sh\nexec {sys.executable} {os.path.abspath(__file__)} --stand-in "{out}" "{plan}"\n')
    os.chmod(helper, 0o755)
    _, seen, keys = PLANS[plan]
    env = environment(f'{out}/{name}', PORT_NET=helper, PORT_NET_TEST=f'watch:{out}/invite', PORT_MENU='1', PORT_AUTOINPUT=keys, PORT_MAX_FRAMES='2600')
    if not keys:
        env.pop('PORT_AUTOINPUT')
    code, log = play(port, env, f'{out}/{name}.log')
    told = re.findall(r'replay: level (\d+) stage \d+: the same in all (\d+) of (\d+) steps', log)
    bad = [] if not code else [f'exit {code}']
    bad += re.findall(r'replay: .*(?:another game|not the same).*', log)
    for run in seen:
        level, _, steps, _ = STAGES[run]
        if not any(int(t[0]) == level and t[1] == t[2] and int(t[1]) > steps - 100 for t in told):
            bad.append(f'level {level} was not seen to its end: {told}')
    if plan == 'leaving':
        with open(f'{out}/{name}.heard') as f:
            if 'unwatch' not in f.read().split():
                bad.append('evil-net was not told')
    if not seen:
        for level in {STAGES[c][0] for do in PLANS[plan][0][1:] for c in do[1 if do[0] in '?#' else 0] if c in STAGES}:
            if f'order: level {NAMES[level]}' not in log:
                bad.append(f'level {level} was not shown')
    if 'order: level MENU' not in log.split('replay: level')[-1]:
        bad.append('it does not go back to the menu')
    return plan, bad


def two(port, net, out):
    helper = f'{out}/evil-net'
    with open(helper, 'w') as f:
        f.write(f'#!/bin/sh\nexec {os.path.abspath(net)} "$@" --no-lan\n')
    os.chmod(helper, 0o755)
    with ThreadPoolExecutor(2) as pool:
        one = pool.submit(play, port, environment(f'{out}/one', spectate=1, PORT_NET=helper, PORT_NET_TEST=f'host:{out}/invite2', PORT_LEVEL='2',
                          PORT_AUTOINPUT=buttons(31, 1500, False), PORT_MAX_FRAMES='1500'), f'{out}/one.log')
        time.sleep(8)
        _, log = play(port, environment(f'{out}/two', PORT_NET=helper, PORT_NET_TEST=f'watch:{out}/invite2', PORT_MENU='1', PORT_MAX_FRAMES='1700'), f'{out}/two.log')
        one.result()
    told = re.findall(r'replay: level 2 stage 1: the same in all (\d+) of (\d+) steps', log)
    return 'two games', [] if told and int(told[0][0]) > 1300 else [f'it was not watched: {told}'] + re.findall(r'replay: .*', log)


def the_map(port, out):
    """A folder with one map, made by the program."""
    play(port, environment(f'{out}/maker', PORT_FAST='1', PORT_LEVEL='2', PORT_TEST_MAPS=f'{out}/maker', PORT_TEST_ONLY='SCIE', PORT_TEST_PART='1'), f'{out}/maker.log')
    os.makedirs(f'{out}/maps', exist_ok=True)
    os.replace(f'{out}/maker/SCIE-1-open.smm', f'{out}/maps/pit.smm')


def give(port, net, out, what):
    helper = f'{out}/evil-net-{what}'
    with open(helper, 'w') as f:
        f.write(f'#!/bin/sh\nexec {os.path.abspath(net)} "$@" --no-lan\n')
    os.chmod(helper, 0o755)
    invite, own, taken = f'{out}/invite-{what}', f'{out}/give-{what}', f'{out}/taken-{what}'
    os.makedirs(f'{own}/replays', exist_ok=True)
    os.makedirs(taken, exist_ok=True)
    if what == 'run':
        with open(f'{out}/a.replay') as f, open(f'{own}/replays/2-1-klassic.replay', 'w') as to:
            to.write(f.read().replace('\nrules test\n', '\nrules klassic\n'))         # those of a test go to nobody
    with ThreadPoolExecutor(1) as pool:
        host = pool.submit(play, port, environment(own, PORT_NET=helper, PORT_NET_TEST=f'{what}:{invite}', PORT_MAPS=f'{out}/maps' if what == 'map' else own,
                           PORT_REPLAYS=f'{own}/replays', PORT_MENU='1', PORT_MAX_FRAMES='2200'), f'{own}.log')
        if what == 'run':       # raced first, while the same stage is played, and then shown
            _, race = play(port, environment(f'{taken}-race', PORT_NET=helper, PORT_NET_TEST=f'race:{invite}', PORT_LEVEL='2', PORT_REPLAYS=f'{taken}-race',
                                             PORT_AUTOINPUT=buttons(21, 600, False), PORT_MAX_FRAMES='600'), f'{taken}-race.log')
        for turn in range(2 if what == 'map' else 1):
            code, log = play(port, environment(f'{taken}-{turn}', PORT_NET=helper, PORT_NET_TEST=f'take:{invite}', PORT_MAPS=taken, PORT_MENU='1',
                                               PORT_MAX_FRAMES='500' if what == 'map' else '1500'), f'{taken}-{turn}.log')
        host.result()
    if code:
        return f'a {what}', [f'exit {code}']
    if what == 'run':
        told = re.findall(r'replay: level 2 stage 1: the same in all (\d+) of (\d+) steps', log)
        if 'is to be raced in level 2 stage 1, from now on' not in race:
            return 'a run', ['it was not raced']
        return 'a run', [] if told and told[0][0] == told[0][1] else [f'it was not shown: {told}']
    got = [open(f'{taken}/{n}').read().split('\n')[1:] for n in os.listdir(taken) if n.endswith('.smm')]
    with open(f'{out}/maps/pit.smm') as f:
        same = [f.read().split('\n')[1:]] == got           # the first line is a remark
    return 'a map', [] if same else [f'{len(got)} came, not the same one']


def main():
    if sys.argv[1:2] == ['--stand-in']:
        return stand_in(*sys.argv[2:4])
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    p.add_argument('--net')
    p.add_argument('--out')
    p.add_argument('--jobs', type=int, default=4)
    a = p.parse_args()
    if not os.environ.get('SKULLMONKEYS_BLB'):
        sys.exit('SKULLMONKEYS_BLB is not set')
    out, port = a.out or tempfile.mkdtemp(prefix='check_network.'), os.path.abspath(a.port)
    os.makedirs(out, exist_ok=True)
    with open(f'{out}/invite', 'w') as f:
        f.write('nowhere\n')
    failed = 0
    with ThreadPoolExecutor(a.jobs) as pool:
        list(pool.map(lambda n: record(port, out, n), STAGES))
        tries = [pool.submit(watch, port, out, plan) for plan in PLANS]
        if a.net:
            tries.append(pool.submit(two, port, a.net, out))
            the_map(port, out)
            tries += [pool.submit(give, port, a.net, out, what) for what in ('map', 'run')]
        for t in tries:
            name, bad = t.result()
            print(f'{name}: {"ok" if not bad else "; ".join(bad)}', flush=True)
            failed += bool(bad)
    print(f'{len(tries) - failed} of {len(tries)} are as they should be')
    sys.exit(bool(failed))


if __name__ == '__main__':
    main()
