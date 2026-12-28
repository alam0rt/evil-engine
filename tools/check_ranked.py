#!/usr/bin/env python3
"""Check the ranked leaderboard with a real evil-server on this computer: the game sends the runs that it has kept, the server's
checker plays them again, and only what is true and finished gets a place.

    tools/check_ranked.py PORT --net EVIL_NET --server EVIL_SERVER --run FILE [--out DIR]

FILE is a run in which a stage was finished, from the folder `replays` of the game. A second player sends the same
stage with one step of it changed. SKULLMONKEYS_BLB is the game's data.
"""
import argparse
import os
import re
import signal
import subprocess
import sys
import tempfile
import time
import urllib.request

from check_replays import ROOT


def play(port, net, server, home, name, sends, steps, *keys, **more):
    os.makedirs(f'{home}/replays', exist_ok=True)
    with open(f'{home}/new.ini', 'w') as f:
        f.write(f'wide = 0\nranked = {int(sends)}\n')
    with open(f'{home}/network.txt', 'w') as f:
        f.write(f'name {name}\nserver {server}\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'XDG_'))}
    env.update(HOME=home, XDG_DATA_HOME=home, XDG_CONFIG_HOME=home, PORT_CONFIG=f'{home}/new.ini', PORT_NETWORK=home, PORT_REPLAYS=f'{home}/replays',
               PORT_NET=net, SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_MENU='1', PORT_MAX_FRAMES=str(steps), **more)
    if keys:
        env['PORT_AUTOINPUT'] = ','.join(keys)
    with open(f'{home}/log', 'w') as f:
        code = subprocess.run(['timeout', '100', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT).returncode
    with open(f'{home}/log', errors='replace') as f:
        log = f.read()
    return code, re.findall(r'ranked: (.*)', log), log


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    for name in ('net', 'server', 'run'):
        p.add_argument(f'--{name}', required=True)
    p.add_argument('--out')
    a = p.parse_args()
    if not os.environ.get('SKULLMONKEYS_BLB'):
        sys.exit('SKULLMONKEYS_BLB is not set')
    port, net, program = map(os.path.abspath, (a.port, a.net, a.server))
    out = a.out or tempfile.mkdtemp(prefix='check_ranked.')
    os.makedirs(out, exist_ok=True)
    with open(a.run) as f:
        run = f.read()
    level, stage = re.search(r'^stage (\d+) (\d+)$', run, re.M).groups()
    rules = re.search(r'^rules (\S+)$', run, re.M)[1]
    file = f'{level}-{stage}-{rules}.replay'
    # The buttons of a moment left out: quicker, and not true.
    steps = int(re.search(r'^steps (\d+)$', run, re.M)[1])
    long = max(re.finditer(r'^k (\d+) (\S+ \S+)$', run, re.M), key=lambda m: int(m[1]))
    lie = run.replace(long[0], f'k {int(long[1]) - 1} {long[2]}', 1).replace(f'steps {steps}', f'steps {steps - 1}', 1)
    if steps % 50 == 0:
        lie = lie[::-1].replace(re.findall(r'^s .*\n', lie, re.M)[-1][::-1], '', 1)[::-1]
    lie = re.sub(r'^[gp] .*\n', '', lie, flags=re.M)
    # Of another version it could come out otherwise without being a lie.
    version = subprocess.run([port, '--version'], capture_output=True, text=True, check=True).stdout.strip()
    lie = re.sub(r'^made .*$', f'made {version}', lie, flags=re.M)
    for name, text in (('ann', run), ('joe', lie), ('shy', run)):
        os.makedirs(f'{out}/{name}/replays', exist_ok=True)
        with open(f'{out}/{name}/replays/{file}', 'w') as f:
            f.write(text)
        with open(f'{out}/{name}/replays/2-1-test.replay', 'w') as f:
            f.write(text)

    bad = []

    def expect(what, found, wanted):
        ok = found == wanted
        print(f'{what}: {"ok" if ok else f"{found} and not {wanted}"}', flush=True)
        if not ok:
            bad.append(what)
    data = f'{out}/server.db'
    serve = subprocess.Popen([program, '--data', data, 'serve', '--listen', '127.0.0.1:0'], stdout=subprocess.PIPE, text=True)
    try:
        at = 'http://' + serve.stdout.readline().split()[-1]

        def ask(path):
            with urllib.request.urlopen(at + path) as answer:
                return answer.read().decode()

        def board():
            return [(int(w[1]), int(w[2]), w[3], w[6]) for w in (line.split(' ', 6) for line in ask(f'/v1/board/{level}/{stage}/{rules}').splitlines()[1:])]
        code, said, log = play(port, net, at, f'{out}/shy', 'SHY', False, 250)
        expect('nothing is sent without leave', (code, said, 'evil-net started' in log), (0, [], False))
        expect('everybody is called Klaymen at first', play(port, net, at, f'{out}/shy', 'KLAYMEN', True, 250)[:2], (0, []))
        expect('a kept run is sent, and a test is not', play(port, net, at, f'{out}/ann', "ANN'S", True, 400)[:2], (0, [f'{file}: sent']))
        expect('and only once', play(port, net, at, f'{out}/ann', "ANN'S", True, 300)[:2], (0, []))
        expect('a name belongs to one player', play(port, net, at, f'{out}/joe', 'ANNS', True, 300)[1], [f'{file}: stop: somebody else has this name'])
        expect('another is sent', play(port, net, at, f'{out}/joe', 'JOE', True, 400)[1], [f'{file}: sent'])
        expect('neither has a place yet', board(), [(0, steps - 1, 'waiting', 'JOE'), (0, steps, 'waiting', 'ANNS')])
        env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
        done = subprocess.run([program, '--data', data, 'check', port, '--disc', os.environ['SKULLMONKEYS_BLB'], '--folder', f'{out}/check'],
                              env=env, capture_output=True, text=True)
        expect('the checker', (done.returncode, sorted(re.findall(r'^\w{64} (\w+)$', done.stdout, re.M))), (0, ['False', 'True']))
        expect('only the true one has a place', board(), [(1, steps, 'true', 'ANNS')])
        expect('all stages', ask(f'/v1/ranked/{rules}'), 'ranked 1\nplayer 1 100 1 ANNS\n')
        page = ask(f'/stage/{level}/{stage}/{rules}')
        expect('the web page', ('/player/ANNS' in page, 'JOE' in page, 'script' in page), (True, False, False))
        serve.send_signal(signal.SIGTERM)
        serve.wait(10)
        time.sleep(0.2)
        expect('without a server it is kept for later', [w.split(':')[1].strip() for w in play(port, net, at, f'{out}/shy', 'SHY', True, 400)[1]], ['later'])
    finally:
        serve.kill()
    print(f'{len(bad)} mistakes')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
