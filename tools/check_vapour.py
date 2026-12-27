#!/usr/bin/env python3
"""Does no layer go missing where there is vapour (mods/vapour)?

    tools/check_vapour.py PORT [--jobs N] [--out DIR]

Turns it on in levels of different kinds, in both styles, and without any light: each picture has to be the same as
without it. With light each has to be another one, or it was not there. Grains have to be there, and
the same each time, what is only shown (HUD, phantoms, a ghost) must not move the air, and the game
itself has to be the same in every byte with and without all this, also where something burns. And in Soar Head,
which hides its strips of clouds, the pictures without light have to differ, or this check would not notice. SKULLMONKEYS_BLB names the game's data.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

import check_phantoms

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOAR = (18, 1)
PLACES = [(2, 1), (3, 1), (6, 1), (7, 1), (13, 1), (17, 1), (18, 2), SOAR]
WORLD = [(2, 1), (6, 1), (13, 1), SOAR]
BURNS = [(6, 4), (9, 1), (18, 2), (20, 2)]       # fires are near for some of the way: vents, hot shots, bowls, burning skulls
STEPS, EVERY = 400, 100
INPUT = '60-160:2000,100-115:40,200-330:2000,230-250:40,300-310:40'


def play(port, out, place, name, view, **settings):
    to = f'{out}/{place[0]}-{place[1]}-{name}'
    os.makedirs(to, exist_ok=True)
    with open(f'{to}/settings.ini', 'w') as f:
        f.write(f'mist_light = {0 if "dark" in name else 100}\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(HOME=to, XDG_DATA_HOME=to, SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_CONFIG=f'{to}/settings.ini',
               PORT_LEVEL=str(place[0]), PORT_STAGE=str(place[1]), PORT_AUTOINPUT=INPUT, PORT_MAX_FRAMES=str(STEPS),
               PORT_CAPTURE=f'{to}/%04ld.ppm', PORT_CAPTURE_EVERY=str(EVERY), PORT_VIEW=str(view), PORT_VAPOUR_EVERYWHERE='1',
               PORT_VAPOUR_TRY=f'panel=0,fires=0,light={0 if "dark" in name else 1},kind=1,wind=28,grains=' + ('2000' if 'grains' in name else '0'))
    env.update(settings)
    with open(f'{to}/log', 'w') as f:
        code = subprocess.run(['timeout', '100', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=f).returncode
    pictures = []
    for name in sorted(n for n in os.listdir(to) if n.endswith('.ppm')):
        with open(f'{to}/{name}', 'rb') as f:
            pictures.append(f.read())
        os.remove(f'{to}/{name}')
    if code or len(pictures) != STEPS // EVERY:
        raise RuntimeError(f'exit {code}, {len(pictures)} pictures, see {to}/log')
    return pictures


def there(picture):
    """Not while Klaymen is made of clay again: the game shows nothing of the level then, and there is no air."""
    return picture.count(0) < len(picture) * 0.7


def check(port, out, place):
    view = 568 if place[0] % 2 else 320         # the wide view in some
    try:
        without = play(port, out, place, 'without', view, PORT_VAPOUR='0')
        bad = [] if sum(map(there, without)) >= 2 else ['too few pictures show the level']
        for style, number in ('PC', '1'), ('PSX', '2'):
            dark = play(port, out, place, f'dark-{style}', view, PORT_VAPOUR=number)
            light = play(port, out, place, style, view, PORT_VAPOUR=number)
            other = [i for i, (a, b) in enumerate(zip(without, dark)) if a != b]
            if place == SOAR and not other:
                bad.append(f'{style}: the clouds are not hidden')
            if place != SOAR and other:
                bad.append(f'{style}: something is missing in picture {(other[0] + 1) * EVERY}')
            if any(a == b for a, b in zip(dark, light) if place == SOAR or there(a)):
                bad.append(f'{style}: there is no vapour')
        if place != SOAR:
            grains = [play(port, out, place, f'dark-grains-{i}', view, PORT_VAPOUR='1') for i in range(2)]
            if any(a == b for a, b in zip(without, grains[0]) if there(a)):
                bad.append('there are no grains')
            if grains[0] != grains[1]:
                bad.append('the grains are not the same each time')
    except RuntimeError as e:
        bad = [str(e)]
    return place, bad


def world_only(port, out, place):
    """What is only shown does not move the air: the whole HUD, phantoms with their stains and messages, and a ghost."""
    level = place[0]
    shown = {'nothing': {}, 'the HUD': {'PORT_VAPOUR_COUNTERS': '1'}, 'phantoms': {'PORT_PHANTOMS': f'{out}/marks'}, 'a ghost': {'PORT_GHOST': f'{out}/ghost.replay'}}
    os.mkdir(f'{out}/marks')

    def run(name, buttons=INPUT, **more):
        env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
        env.update(HOME=out, XDG_DATA_HOME=out, SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_CONFIG=f'{out}/{name}.ini',
                   PORT_LEVEL=str(level), PORT_STAGE=str(place[1]), PORT_AUTOINPUT=buttons, PORT_MAX_FRAMES=str(STEPS), PORT_VAPOUR='1',
                   PORT_VAPOUR_EVERYWHERE='1', PORT_VAPOUR_TRY='panel=0,wind=28,grains=2000,kind=1', PORT_VAPOUR_SUMS=f'{out}/{name}.sums',
                   PORT_CAPTURE=f'{out}/{name}-%04ld.ppm', PORT_CAPTURE_EVERY='40', **more)
        with open(f'{out}/{name}.log', 'w') as f:
            if code := subprocess.run(['timeout', '100', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=f).returncode:
                raise RuntimeError(f'{name}: exit {code}')
        with open(f'{out}/{name}.sums') as f:
            sums = f.read().split('\n')[:-1]
        pictures = []
        for i in range(40, STEPS + 1, 40):
            with open(f'{out}/{name}-{i:04d}.ppm', 'rb') as f:
                pictures.append(f.read())
        return sums, pictures

    try:
        run('way', PORT_RECORD=f'{out}/{level}-plain.replay')
        run('other', INPUT.replace('60-160:2000', '90-160:2000'), PORT_RECORD=f'{out}/ghost.replay')
        check_phantoms.crowd(out, level, f'{out}/marks')
        bad, (plain, seen) = [], run('nothing')
        if len(plain) < STEPS // 2 or len({l.split()[1] for l in plain}) < STEPS // 4:
            return place, ['the air stands still']
        for name, more in list(shown.items())[1:]:
            sums, pictures = run(name, **more)
            if pictures == seen:
                bad.append(f'{name}: not to be seen')
            step = next((a.split()[0] for a, b in zip(plain, sums) if a != b), None)
            if step or len(plain) != len(sums):
                bad.append(f'{name}: moves the air, from step {step} on')
    except (RuntimeError, OSError) as e:
        bad = [str(e)]
    return place, bad


def next_step(pipe):
    head = pipe.read(12)
    return pipe.read(int.from_bytes(head[8:12], 'little')) if head else b''


def not_links(a, b, hides):
    """Where the console's memory differs, but for the links of the two drawing lists to what is drawn here, which is not in
    it. They also stay behind in the lists of a stage that was left, each time. Where clouds are hidden a list leaves them out."""
    if a == b:
        return []
    words = [i for at in range(0, len(a), 4096) if a[at:at + 4096] != b[at:at + 4096] for i in range(at, at + 4096, 4) if a[i:i + 4] != b[i:i + 4]]
    links = [i for i in words if a[i + 3] == 0x80 and (hides or b[i + 3] not in (0, 0x80))]
    return [i for i in words if i not in links] if len(links) <= (4 if hides else 16) else words


def same_game(port, out, place):
    """Wind, mist and grains are for the eye: the game's memory, with its chance, is the same in every byte and step."""
    names, runs, logs, bad = ('0', '1'), [], [], ''
    for number in names:
        os.mkfifo(f'{out}/{number}')
        env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
        env.update(HOME=out, XDG_DATA_HOME=out, SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_CONFIG=f'{out}/none.ini',
                   PORT_LEVEL=str(place[0]), PORT_STAGE=str(place[1]), PORT_AUTOINPUT=INPUT + ',400-900:2000,450-470:40,600-620:40',
                   PORT_MAX_FRAMES='1000', PORT_TRACE_FIFO=f'{out}/{number}', PORT_TRACE_REGION='full', PORT_TRACE_RAW='1',
                   PORT_VAPOUR=number, PORT_VAPOUR_EVERYWHERE='1', PORT_VAPOUR_TRY='panel=0,wind=40,swirl=40',
                   PORT_VAPOUR_SUMS=f'{out}/sums{number}')
        logs.append(open(f'{out}/log{number}', 'w'))
        runs.append(subprocess.Popen(['timeout', '200', port], cwd=ROOT, env=env, stdin=subprocess.DEVNULL, stdout=logs[-1], stderr=logs[-1],
                                     preexec_fn=check_phantoms.fixed_places))
    with open(f'{out}/0', 'rb') as f, open(f'{out}/1', 'rb') as g:
        for step in range(1000):
            a, b = next_step(f), next_step(g)
            if not a or len(a) != len(b):
                bad = '' if step > 900 and not a and not b else f'it ended in step {step}'
                break
            if where := not_links(a, b, place == SOAR):
                bad = f'memory differs in step {step} at {0x80000000 + where[0]:x} and {len(where) - 1} more'
                break
    for r in runs:
        if bad:
            r.kill()
        r.wait()
    for log in logs:
        log.close()
    if place in BURNS and not bad:
        with open(f'{out}/sums1') as f:
            burnt = sum(line.split()[4] != '0' for line in f)
        if burnt < 50:
            bad = f'something burnt in only {burnt} steps'
    return place, bad


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port', type=os.path.abspath)
    ap.add_argument('--jobs', type=int, default=3)
    ap.add_argument('--out')
    ap.add_argument('--only-game', action='store_true', help='only whether the game itself is the same')
    args = ap.parse_args()
    failed = 0
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(args.jobs) as pool:
        for place, bad in pool.map(lambda p: check(args.port, os.path.abspath(args.out or tmp), p), [] if args.only_game else PLACES):
            print(f'level {place[0]}, stage {place[1]}: ' + ('; '.join(bad) or 'ok'), flush=True)
            failed |= bool(bad)
        for place, bad in pool.map(lambda p: world_only(args.port, tempfile.mkdtemp(dir=tmp), p), [] if args.only_game else WORLD):
            print(f'level {place[0]}, stage {place[1]}, what is only shown: ' + ('; '.join(bad) or 'ok'), flush=True)
            failed |= bool(bad)
        for place, bad in pool.map(lambda p: same_game(args.port, tempfile.mkdtemp(dir=tmp), p), sorted({*PLACES, *BURNS})):
            print(f'level {place[0]}, stage {place[1]}, the game itself: {bad or "ok"}', flush=True)
            failed |= bool(bad)
    sys.exit(failed)


if __name__ == '__main__':
    main()
