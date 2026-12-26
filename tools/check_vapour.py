#!/usr/bin/env python3
"""Does no layer go missing where there is vapour (mods/vapour)?

    tools/check_vapour.py PORT [--jobs N] [--out DIR]

Turns it on in levels of different kinds, in both styles, and without any light: each picture has to be the same as
without it. With light each has to be another one, or it was not there. Grains have to be there, and
the same each time. And in Soar Head, which hides its strips of clouds,
the pictures without light have to differ, or this check would not notice. SKULLMONKEYS_BLB names the game's data.
"""
import argparse
import os
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOAR = (18, 1)
PLACES = [(2, 1), (3, 1), (6, 1), (7, 1), (13, 1), (17, 1), (18, 2), SOAR]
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
               PORT_VAPOUR_TRY='panel=0,wind=28,grains=' + ('2000' if 'grains' in name else '0'))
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


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port', type=os.path.abspath)
    ap.add_argument('--jobs', type=int, default=3)
    ap.add_argument('--out')
    args = ap.parse_args()
    failed = 0
    with tempfile.TemporaryDirectory() as tmp, ThreadPoolExecutor(args.jobs) as pool:
        for place, bad in pool.map(lambda p: check(args.port, os.path.abspath(args.out or tmp), p), PLACES):
            print(f'level {place[0]}, stage {place[1]}: ' + ('; '.join(bad) or 'ok'), flush=True)
            failed |= bool(bad)
    sys.exit(failed)


if __name__ == '__main__':
    main()
