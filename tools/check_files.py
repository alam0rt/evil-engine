#!/usr/bin/env python3
"""Do the player's own files (mods/own-files) show, and does the game stay the same?

    tools/check_files.py build/skullmonkeys [--out DIR] [--levels 2,6,...]

Everything is written out of the disc and played from there: the pictures have to be the same as from the disc. Then
files are changed, some of them while the game runs, spoilt, and put into a ZIP. SKULLMONKEYS_BLB names the game's data.
What is written here is from the disc: it stays in DIR.
"""
import argparse
import ctypes
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import zipfile
import zlib
from concurrent.futures import ThreadPoolExecutor

INPUT = '60-390:2000,' + ','.join(f'{f}-{f + 14}:40' for f in range(80, 390, 55)) + ',120:20,230:20'
STEPS = 400
KLAYMEN = re.compile(r'SPR_KLAY')
bad = []


def fixed_addresses():
    """GameState has some; so two runs can be compared."""
    ctypes.CDLL(None).personality(0x0040000)


def say(name, *problems):
    problems = [p for p in problems if p]
    print(f'{name}: {"; ".join(problems) or "ok"}', flush=True)
    if problems:
        bad.append(name)


def png_open(path):
    """What --export writes: one IDAT, no filters."""
    with open(path, 'rb') as f:
        data = f.read()
    w, h = struct.unpack('>II', data[16:24])
    n = struct.unpack('>I', data[33:37])[0]
    raw = zlib.decompress(data[41:41 + n])
    return w, h, bytearray(b''.join(raw[y * (w * 4 + 1) + 1:(y + 1) * (w * 4 + 1)] for y in range(h)))


def png_save(path, w, h, pixels):
    def chunk(name, data):
        return struct.pack('>I', len(data)) + name + data + struct.pack('>I', zlib.crc32(name + data))
    raw = b''.join(b'\0' + bytes(pixels[y * w * 4:(y + 1) * w * 4]) for y in range(h))
    with open(path + '.new', 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(raw)) + chunk(b'IEND', b''))
    os.replace(path + '.new', path)


def paint(path, colour):
    """All that is not clear in one colour."""
    w, h, p = png_open(path)
    for i in range(0, len(p), 4):
        if p[i + 3]:
            p[i:i + 4] = bytes((*colour, 255))
    png_save(path, w, h, p)


class Play:
    def __init__(self, program, out):
        self.program, self.out = os.path.abspath(program), out

    def start(self, name, level=2, files=None, **settings):
        to = f'{self.out}/{name}'
        shutil.rmtree(to, ignore_errors=True)
        os.makedirs(to)
        env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
        env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL=str(level), PORT_AUTOINPUT=INPUT,
                   PORT_MAX_FRAMES=str(STEPS), PORT_CAPTURE=f'{to}/%04ld.ppm', PORT_CAPTURE_EVERY='50', PORT_TRACE_SUMS=f'{to}/sums')
        if files:
            env['PORT_ASSETS'] = files
        env.update(settings)
        with open(f'{to}/log', 'w') as log:
            return subprocess.Popen(['timeout', '60', self.program], env={k: v for k, v in env.items() if v is not None},
                                    stdin=subprocess.DEVNULL, stdout=log, stderr=log, preexec_fn=fixed_addresses)

    def play(self, name, *args, **settings):
        code = self.start(name, *args, **settings).wait()
        return f'{name} ended with {code}' if code else None

    def log(self, name):
        with open(f'{self.out}/{name}/log', errors='replace') as f:
            return f.read()

    def pictures(self, name):
        out = {}
        for f in sorted(os.listdir(f'{self.out}/{name}')):
            if f.endswith('.ppm'):
                with open(f'{self.out}/{name}/{f}', 'rb') as g:
                    out[f] = g.read()
        return out

    def sums(self, name):
        with open(f'{self.out}/{name}/sums') as f:
            return [line.split() for line in f]

    def same_pictures(self, a, b):
        a, b = self.pictures(a), self.pictures(b)
        if not a or a.keys() != b.keys():
            return 'not as many pictures'
        return next((f'the picture {f[:-4]} differs' for f in a if a[f] != b[f]), None)

    def same_game(self, a, b, sounds=True):
        """Step, GameState, chance, notes and the memory of the sound chip. Without sounds: step, chance and
        all of the game's memory but GameState. That has the address and size of the level's sounds, as the notes have."""
        a, b = self.sums(a), self.sums(b)
        which = (lambda x: x[:5]) if sounds else (lambda x: x[:1] + x[2:3] + x[5:])
        if len(a) != len(b) or len(a) < STEPS - 5:
            return f'{len(a)} and {len(b)} steps'
        return next((f'another game from step {x[0]} on' for x, y in zip(a, b) if which(x) != which(y)), None)


def named(folder, pattern):
    return [n for n in sorted(os.listdir(folder)) if pattern.search(n)]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('program')
    ap.add_argument('--out')
    ap.add_argument('--japanese', help='the GAME.BLB of that disc, to be read as a source')
    ap.add_argument('--levels', default='2,5,6,9,11,18,22')
    args = ap.parse_args()
    tmp = None if args.out else tempfile.TemporaryDirectory()
    out = os.path.abspath(args.out or tmp.name)
    p = Play(args.program, out)
    levels = [int(n) for n in args.levels.split(',')]

    # Written out and read again it is the same. Sounds lose a little each time, so they come later.
    disc = f'{out}/disc'
    shutil.rmtree(disc, ignore_errors=True)
    os.makedirs(disc)
    env = {**os.environ, 'SDL_VIDEODRIVER': 'offscreen'}
    code = subprocess.run(['timeout', '60', p.program, '--export', f'{disc}/assets'], env=env, stdin=subprocess.DEVNULL, capture_output=True).returncode
    count = {k: len(os.listdir(f'{disc}/assets/{k}')) for k in ('sprites', 'sounds', 'tiles')}
    say(f'export, {count["sprites"]} sprites, {count["sounds"]} sounds, {count["tiles"]} stages', code and f'ended with {code}', count['sprites'] < 300 and 'too few')
    os.rename(f'{disc}/assets/sounds', f'{disc}/sounds')

    def folder(name, *take):
        """An assets folder with copies of some of the disc's files."""
        to = f'{out}/{name}-files'
        shutil.rmtree(to, ignore_errors=True)
        for what in take:
            source = f'{disc}/{what}' if what.startswith('sounds') else f'{disc}/assets/{what}'
            (shutil.copytree if os.path.isdir(source) else lambda a, b: (os.makedirs(os.path.dirname(b), exist_ok=True), shutil.copy(a, b)))(source, f'{to}/assets/{what}')
        return to

    klaymen = [f'sprites/{n}' for n in named(f'{disc}/assets/sprites', KLAYMEN)]
    red = folder('red', *klaymen)
    for path, _, files in os.walk(red):
        for f in files:
            paint(f'{path}/{f}', (255, 0, 0))
    sheet = 'tiles/' + named(f'{disc}/assets/tiles', re.compile('^SCIE-1 '))[0]
    green = folder('tiles', sheet)
    w, h, pixels = png_open(f'{green}/assets/{sheet}')
    for i in range(0, len(pixels), 4):
        if pixels[i + 3]:
            pixels[i], pixels[i + 1] = pixels[i + 1], pixels[i]
    png_save(f'{green}/assets/{sheet}', w, h, pixels)
    sounds = folder('sounds', 'sounds')
    seen = [k for k in klaymen if re.search('_(FALL|RUN_NORMAL|RUN_FAST|DUCK_IDLE)$', k)]      # in that level
    spoilt = folder('spoilt', *seen)
    names = [f'{spoilt}/assets/{k}' for k in seen]
    png_save(f'{names[0]}/00.png', 3, 3, bytes(36))
    with open(f'{names[1]}/00.png', 'r+b') as f:
        f.truncate(60)
    open(f'{names[2]}/00.png', 'w').close()
    shutil.copy(f'{names[3]}/00.png', f'{names[3]}/999.png')
    os.makedirs(f'{spoilt}/assets/sprites/12 not a number')
    os.makedirs(f'{spoilt}/assets/tiles')
    png_save(f'{spoilt}/assets/tiles/SCIE-1.png', 256, 16, bytes(256 * 64))
    with open(f'{out}/off.ini', 'w') as f:
        f.write('own_files = 0\n')
    # Two mods with the same sprites: the later name counts, and the player's own over both.
    both = f'{out}/both-files'
    shutil.rmtree(both, ignore_errors=True)
    shutil.copytree(f'{red}/assets', f'{both}/mods/b red')
    for n in klaymen:
        shutil.copytree(f'{disc}/assets/{n}', f'{both}/mods/a disc/{n}')

    todo = [(f'plain-{n}', n, None, {}) for n in levels] + [(f'disc-{n}', n, disc, {}) for n in levels]
    todo += [('red', 2, red, {}), ('tiles', 2, green, {}), ('sounds', 2, sounds, {}), ('spoilt', 2, spoilt, {}), ('both', 2, both, {}),
             ('off', 2, red, {'PORT_CONFIG': f'{out}/off.ini'})]
    with ThreadPoolExecutor(os.cpu_count() // 2 or 1) as pool:
        ended = dict(zip((t[0] for t in todo), pool.map(lambda t: p.play(t[0], t[1], t[2], **t[3]), todo)))
    for n in levels:
        say(f'level {n} from files', ended[f'plain-{n}'], ended[f'disc-{n}'], p.same_pictures(f'plain-{n}', f'disc-{n}'), p.same_game(f'plain-{n}', f'disc-{n}'))
    for name, what in (('red', 'sprites painted'), ('tiles', 'tiles painted')):
        say(what, ended[name], not p.same_pictures('plain-2', name) and 'nothing is to be seen of it', p.same_game('plain-2', name))
    say('sounds from files', ended['sounds'], p.same_pictures('plain-2', 'sounds'), p.same_game('plain-2', 'sounds', False),
        not p.same_game('plain-2', 'sounds') and 'the sounds in memory are still those of the disc')
    log = p.log('spoilt')
    say('files with mistakes', ended['spoilt'], p.same_pictures('plain-2', 'spoilt'), p.same_game('plain-2', 'spoilt'),
        *(want not in log and f'nothing is said of "{want}"' for want in ('is 3 by 3, and has to be', 'is damaged', 'is not a PNG', 'eight digits', 'is 256 by 16, and has to be')))
    say('two mods', ended['both'], p.same_pictures('red', 'both'), p.same_game('plain-2', 'both'), 'the one of b red is used' not in p.log('both') and 'nothing is said of it')
    say('switched off', ended['off'], p.same_pictures('plain-2', 'off'), p.same_game('plain-2', 'off'))

    # Saved while the game runs, half a file at first: from then on it looks as if it had been so from the start.
    live = folder('live', *klaymen)
    game = p.start('live', 2, live, PORT_FAST=None)
    time.sleep(2.5)
    first = f'{live}/assets/{klaymen[0]}/00.png'
    with open(first, 'r+b') as f:
        f.truncate(100)
    time.sleep(0.5)
    for n in klaymen:
        for f in os.listdir(f'{live}/assets/{n}'):
            shutil.copy(f'{red}/assets/{n}/{f}', f'{live}/assets/{n}/{f}')
    code = game.wait()
    a, b, c = p.pictures('plain-2'), p.pictures('live'), p.pictures('red')
    say('saved while it runs', code and f'ended with {code}', p.same_game('plain-2', 'live'), b['0050.ppm'] != a['0050.ppm'] and 'too soon',
        b['0350.ppm'] != c['0350.ppm'] and 'the picture 0350 differs from the painted one', 'was read again' not in p.log('live') and 'not read again')

    # A mod in one file, dropped on the window.
    packs, there = f'{out}/packs', f'{out}/dropped-files'
    for d in (packs, there):
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
    with zipfile.ZipFile(f'{packs}/red one.zip', 'w', zipfile.ZIP_DEFLATED) as z:
        for path, _, files in os.walk(f'{red}/assets'):
            for f in files:
                z.write(f'{path}/{f}', 'some folder/' + os.path.relpath(f'{path}/{f}', f'{red}/assets'))
        z.writestr('some folder/run me.exe', 'x')
    with zipfile.ZipFile(f'{packs}/up.zip', 'w') as z:
        z.writestr('sprites/../../../up.png', 'x')
    problem = [p.play(f'drop-{i}', 2, there, PORT_MAX_FRAMES='20', PORT_DROP=f'{packs}/{n}.zip') for i, n in enumerate(('red one', 'up', 'red one'))]
    got = [os.path.relpath(f'{path}/{f}', there) for path, _, files in os.walk(there) for f in files]
    problem.append(p.play('dropped', 2, there))
    say('a mod in a ZIP', *problem, p.same_pictures('red', 'dropped'), any(not g.startswith('mods/red one/sprites/') for g in got) and 'something else was unpacked',
        os.path.exists(f'{out}/up.png') and 'it wrote outside', 'not allowed' not in p.log('drop-1') and 'a bad name is not refused',
        'there is a mod of that name' not in p.log('drop-2') and 'it was unpacked over the first')

    # The Japanese disc cannot be played yet, but all that is on it can be read.
    if args.japanese:
        home = f'{out}/home'
        shutil.rmtree(home, ignore_errors=True)
        os.makedirs(home)
        open(f'{home}/skullmonkeys.ini', 'w').close()
        there = {'PORT_CONFIG': f'{home}/skullmonkeys.ini', 'XDG_DATA_HOME': home}
        problem = p.play('import', 2, None, PORT_MAX_FRAMES='20', PORT_DROP=os.path.abspath(args.japanese), **there)
        number = next((f[:16] for f in os.listdir(f'{home}/skullmonkeys/library') if f.endswith('.txt')), 'none')
        code = subprocess.run(['timeout', '100', p.program, '--export', f'{out}/japanese', '--from', number], env={**env, **there}, stdin=subprocess.DEVNULL, capture_output=True).returncode
        got = {k: set(os.listdir(f'{out}/japanese/{k}')) for k in ('sprites', 'sounds', 'tiles')}
        ours = {k: set(os.listdir(f'{disc}/assets/{k}')) for k in ('sprites', 'tiles')} | {'sounds': set(os.listdir(f'{disc}/sounds'))}
        same = [n for n in got['tiles'] & ours['tiles'] if not n.startswith('MENU')]
        other = sum(png_open(f'{out}/japanese/tiles/{n}') != png_open(f'{disc}/assets/tiles/{n}') for n in same)
        say(f'the Japanese disc, {len(got["sprites"])} sprites, {len(got["sounds"])} sounds, {len(got["tiles"])} stages', problem, code and f'ended with {code}',
            len(got['tiles']) != 105 and 'there are 105 stages', not any(n.startswith('204E0008') for n in got['sprites']) and 'a sprite of its menu is not there',
            len(ours['sounds'] - got['sounds']) > 40 and 'sounds are missing', len(same) < 90 and f'only {len(same)} sheets have the same number',
            other and f'{other} sheets with the same number differ')
    sys.exit(bool(bad))


if __name__ == '__main__':
    main()
