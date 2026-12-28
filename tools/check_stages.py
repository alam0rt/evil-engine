#!/usr/bin/env python3
"""Do maps from stage files look the same on every disc, and get what their level lacks?

    tools/check_stages.py build/skullmonkeys GAME.BLB [GAME.BLB ...] [--japanese GAME.BLB] [--out DIR]

The first disc is the author's. A file with changed tiles is saved with it and played on all of them. The Japanese disc
is only a source: a map that needs a sprite of it has to say so without it, and to be played with it in the library.
"""
import argparse
import ctypes
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

INPUT = '60-390:2000,' + ','.join(f'{f}-{f + 14}:40' for f in range(80, 390, 55))
JAPANESE = '204e0008'           # in the menu of that disc, and on no other
bad = []


def say(name, *problems):
    problems = [p for p in problems if p]
    print(f'{name}: {"; ".join(problems) or "ok"}', flush=True)
    if problems:
        bad.append(name)


def run(program, to, blb, stages=None, level=2, **settings):
    shutil.rmtree(to, ignore_errors=True)
    os.makedirs(to)
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL=str(level), PORT_AUTOINPUT=INPUT,
               PORT_MAX_FRAMES='400', PORT_CAPTURE=f'{to}/%04ld.ppm', PORT_CAPTURE_EVERY='50', SKULLMONKEYS_BLB=blb, **settings)
    if stages:
        env['PORT_STAGES'] = stages
    with open(f'{to}/log', 'w') as log:
        r = subprocess.run(['timeout', '100', program], env=env, stdin=subprocess.DEVNULL, stdout=log, stderr=log,
                           preexec_fn=lambda: ctypes.CDLL(None).personality(0x0040000))
    with open(f'{to}/log', errors='replace') as log:
        return r.returncode, log.read()


def pictures(folder):
    out = {}
    for f in sorted(os.listdir(folder)):
        if f.endswith('.ppm'):
            with open(f'{folder}/{f}', 'rb') as g:
                out[f] = g.read()[-640 * 480 * 3:]
    return out


def same(a, b):
    a, b = pictures(a), pictures(b)
    return None if a and a == b else 'the pictures differ' if a else 'no pictures'


def same_but_signs(a, b, plain_a, plain_b):
    """The signs in the first levels are in the disc's language: only where they are may the pictures differ."""
    a, b, plain_a, plain_b = map(pictures, (a, b, plain_a, plain_b))
    if not a or a.keys() != b.keys():
        return 'no pictures'
    for f in a:
        row = 640 * 3
        lines = [y for y in range(0, len(a[f]), row) if a[f][y:y + row] != b[f][y:y + row]]
        signs = [y for y in range(0, len(a[f]), row) if plain_a[f][y:y + row] != plain_b[f][y:y + row]]
        if lines and (not signs or lines[0] < signs[0] or lines[-1] > signs[-1]):
            return f'the picture {f[:-4]} differs'
        if lines:
            x, sign = ([i for y in rows for i in range(row) if p[f][y + i] != q[f][y + i]] for rows, p, q in ((lines, a, b), (signs, plain_a, plain_b)))
            if min(x) < min(sign) or max(x) > max(sign):
                return f'the picture {f[:-4]} differs'
    return None


def write(folder, name, *lines):
    os.makedirs(folder, exist_ok=True)
    with open(f'{folder}/{name}.txt', 'w') as f:
        f.write('\n'.join((f'stage {name.replace("-", " ")}', *lines)) + '\n')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('program')
    ap.add_argument('discs', nargs='+')
    ap.add_argument('--japanese')
    ap.add_argument('--out')
    args = ap.parse_args()
    tmp = None if args.out else tempfile.TemporaryDirectory()
    out, program, discs = os.path.abspath(args.out or tmp.name), os.path.abspath(args.program), [os.path.abspath(d) for d in args.discs]
    shutil.rmtree(out, ignore_errors=True)

    # Rows of tiles right at the start of two stages, by the numbers of the author's disc, as files were until now.
    rows = [f'tiles {layer} 0 {y} : ' + ' '.join(f'{(layer * 131 + y * 40 + x) % 1300 + 1:x}' for x in range(60)) for layer in range(3) for y in range(8, 20, 2)]
    write(f'{out}/old', 'SCIE-1', *rows)
    write(f'{out}/old', 'PHRO-1', *(f'tiles 1 0 {y} : ' + ' '.join(f'{(y * 40 + x) % 1600 + 1:x}' for x in range(60)) for y in range(8, 20, 2)))
    os.makedirs(f'{out}/new')
    code, log = run(program, f'{out}/save', discs[0], f'{out}/old', PORT_RESAVE=f'{out}/new')
    with open(f'{out}/new/SCIE-1.txt') as f:
        text = f.read()
    say('saved', code and f'ended with {code}', not re.search(r'^tile \w+ [0-9a-f]{8}$', text, re.M) and 'the tiles have no check sums')

    jobs = {f'{kind}{level}-{i}': (blb, stages, level) for level in (1, 2) for i, blb in enumerate(discs)
            for kind, stages in (('plain', f'{out}/none'), ('new', f'{out}/new'))}
    jobs |= {f'old{level}': (discs[0], f'{out}/old', level) for level in (1, 2)}
    with ThreadPoolExecutor(os.cpu_count() // 2 or 1) as pool:
        ended = dict(zip(jobs, pool.map(lambda n: run(program, f'{out}/{n}', *jobs[n]), jobs)))
    for level in (1, 2):
        say(f'level {level}, a file as it was before', not same(f'{out}/old{level}', f'{out}/plain{level}-0') and 'nothing is to be seen of it',
            same(f'{out}/old{level}', f'{out}/new{level}-0'))
        for i, blb in enumerate(discs):
            code, log = ended[f'new{level}-{i}']
            say(f'level {level}, {os.path.basename(blb)}', code and f'ended with {code}', 'not on this disc' in log and 'tiles are missing',
                'not understood' in log and 'lines are not understood',
                same_but_signs(f'{out}/new{level}-0', f'{out}/new{level}-{i}', f'{out}/plain{level}-0', f'{out}/plain{level}-{i}'))

    # A file of a later version: the stage as it is on the disc, and the file is let alone.
    write(f'{out}/later', 'SCIE-1', 'format 2', *rows)
    os.makedirs(f'{out}/later-saved')
    code, log = run(program, f'{out}/later-run', discs[0], f'{out}/later')
    run(program, f'{out}/save3', discs[0], f'{out}/later', PORT_RESAVE=f'{out}/later-saved')
    say('a file of a later version', code and f'ended with {code}', 'newer version' not in log and 'it does not say so', not text.count('\nformat 1\n') and 'saved files have no format',
        os.listdir(f'{out}/later-saved') and 'it is saved as an older one', same(f'{out}/later-run', f'{out}/plain2-0'))

    # A thing that this level does not have: the list of what it needs is written by itself.
    thing = 'add : 26 2  300 300  0  292 291 308 315  0 0 0 0'
    write(f'{out}/thing', 'SCIE-1', thing)
    os.makedirs(f'{out}/needs')
    run(program, f'{out}/save2', discs[0], f'{out}/thing', PORT_RESAVE=f'{out}/needs')
    with open(f'{out}/needs/SCIE-1.txt') as f:
        needs = re.findall(r'^need sprite (\w{8}) \w{8}', f.read(), re.M)
    with ThreadPoolExecutor(3) as pool:
        a, b = (pool.submit(run, program, f'{out}/{n}-run', discs[0], f'{out}/{n}') for n in ('thing', 'needs'))
        ended = a.result(), b.result()
        last = run(program, f'{out}/needs-last', discs[-1], f'{out}/needs')
    say('a thing of another level', *(e[0] and f'ended with {e[0]}' for e in (*ended, last)), 'a9228088' not in needs and 'its sprite is not listed',
        not same(f'{out}/thing-run', f'{out}/needs-run') and 'it is not to be seen', same_but_signs(f'{out}/needs-run', f'{out}/needs-last', f'{out}/plain2-0', f'{out}/plain2-{len(discs) - 1}'))

    # A mod that is only files can have maps, and the player's own go before them.
    shutil.copytree(f'{out}/new', f'{out}/files/mods/some map/stages')
    code, log = run(program, f'{out}/mod', discs[0], None, PORT_ASSETS=f'{out}/files')
    say('a map in a mod', code and f'ended with {code}', same(f'{out}/mod', f'{out}/new2-0'))
    write(f'{out}/own', 'SCIE-1', rows[0])
    run(program, f'{out}/own-run', discs[0], f'{out}/own')
    run(program, f'{out}/mod-own', discs[0], f'{out}/own', PORT_ASSETS=f'{out}/files')
    say('the own map before it', same(f'{out}/mod-own', f'{out}/own-run'))

    if args.japanese:
        home = f'{out}/home'
        os.makedirs(home)
        with open(f'{home}/skullmonkeys.ini', 'w') as f:
            f.write('own_files = 0\n')
        there = {'PORT_CONFIG': f'{home}/skullmonkeys.ini', 'XDG_DATA_HOME': home}
        write(f'{out}/far', 'SCIE-1', f'need sprite {JAPANESE} 00000000 SLPS-01501', *rows)
        code, log = run(program, f'{out}/far-without', discs[0], f'{out}/far', **there)
        say('without the Japanese disc', code and f'ended with {code}', 'SLPS-01501' not in log and 'it does not say which disc is missing',
            same(f'{out}/far-without', f'{out}/plain2-0'))
        code, log = run(program, f'{out}/import', discs[0], None, PORT_DROP=os.path.abspath(args.japanese), **there)
        os.makedirs(f'{out}/far-sum')
        run(program, f'{out}/save3', discs[0], f'{out}/far', PORT_RESAVE=f'{out}/far-sum', **there)
        code, log = run(program, f'{out}/far-with', discs[0], f'{out}/far-sum', **there)
        with open(f'{out}/far-sum/SCIE-1.txt') as f:
            text = f.read()
        say('with it in the library', code and f'ended with {code}', 'NEEDS A DISC' in log and 'it is not found',
            not re.search(f'need sprite {JAPANESE} (?!00000000)\\w{{8}} ', text) and 'it has no check sum',
            not same(f'{out}/far-with', f'{out}/plain2-0') and 'nothing is to be seen of the map')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
