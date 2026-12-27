#!/usr/bin/env python3
"""Checks that need no copy of the game; the others are in README.md.

    tools/check_build.py PORT [--release] [--symbols FILE]

The small tests in C; and that the program starts, opens a window and says that there is no game,
also where sound cannot be started; that a crash is in the log file; and that C and C++ declare
the same functions alike (tools/check_types.py).
--release: also that it needs only libraries every system has, and can use the
usual ways to picture and sound.
--symbols: where the names of its functions are, if PORT has none.
"""
import argparse
import ctypes
import os
import re
import resource
import signal
import struct
import subprocess
import sys
import tempfile
import time
import zipfile
import zlib

import check_types
import crash_names

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FORMATS = 'mods/own-files/tests/formats_test.c'
FILES = 'port/tests/files_test.c'
WIND = 'mods/vapour/tests/wind_test.c'
FIRE = 'mods/vapour/tests/fire_test.c'
FOG = 'mods/vapour/tests/fog_test.c'
TESTS = {'port/tests/pad_taps_test.c': 'port/include', FILES: 'port/include', 'mods/better-enemies/tests/turning_test.c': 'mods/better-enemies/include',
         'port/tests/log_file_test.c': 'port/include', 'mods/vapour/tests/flow_test.c': 'mods/vapour/pc',
         WIND: 'mods/vapour/pc port/include', FIRE: 'mods/vapour/pc port/include', FOG: 'mods/vapour/pc port/include', FORMATS: 'mods/own-files/include mods/evil-engine/include'}
OURS = {'rand', 'srand', 'csin', 'ccos', 'csqrt', 'catan'}        # the game's; the C library has others of these names
SYSTEM = {'libc.so.6', 'libm.so.6', 'libdl.so.2', 'libpthread.so.0', 'librt.so.1', 'ld-linux.so.2'}
FINDS = ['libX11.so', 'libwayland-client.so', 'libasound.so', 'libpulse', 'libudev.so']


def limits():
    """With random addresses a program with ASan sometimes prints without end instead of starting: none of
    those, and no file larger than 20 MB."""
    ctypes.CDLL(None).personality(0x0040000)
    resource.setrlimit(resource.RLIMIT_FSIZE, (20 << 20, 20 << 20))


def run_test(program, args, log):
    """Into a file first, so that nobody has to collect more than that."""
    with open(log, 'w+', errors='replace') as f:
        try:
            code = subprocess.run([program, *args], stdin=subprocess.DEVNULL, stdout=f, stderr=f, timeout=60, preexec_fn=limits).returncode
        except subprocess.TimeoutExpired:
            code = 'never'
        f.seek(0)
        print(f.read(20000), end='', flush=True)
    return code


def files_for_formats(tmp):
    """Pictures and archives as other programs write them, and what is to come of each."""
    w, h, red, args = 7, 5, (255, 0, 0), []

    def png(name, kind, depth, line, *more, filters=(0, 1, 2, 3, 4)):
        def chunk(name, data):
            return struct.pack('>I', len(data)) + name + data + struct.pack('>I', zlib.crc32(name + data))
        rows, before, step = b'', bytes(len(line(0))), max(1, {0: 1, 2: 3, 3: 1, 4: 2, 6: 4}[kind] * depth // 8)
        for y in range(h):
            now, f = line(y), filters[y % len(filters)]
            out = bytearray()
            for i, v in enumerate(now):
                a, b, c = now[i - step] if i >= step else 0, before[i], before[i - step] if i >= step else 0
                p = a + b - c
                near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - c), 2, c))[2]
                out.append((v - (0, a, b, (a + b) // 2, near)[f]) & 255)
            rows += bytes([f]) + bytes(out)
            before = now
        with open(f'{tmp}/{name}.png', 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, depth, kind, 0, 0, 0)) + b''.join(chunk(*m) for m in more)
                    + chunk(b'IDAT', zlib.compress(rows, 9)) + chunk(b'IEND', b''))
        args.extend((f'{tmp}/{name}.png', 'png'))

    first = [(x, y) == (0, 0) for y in range(h) for x in range(w)]
    png('rgba', 6, 8, lambda y: b''.join(bytes((*red, 0 if first[y * w + x] else 255)) for x in range(w)))
    png('rgba16', 6, 16, lambda y: b''.join(struct.pack('>4H', 65535, 0, 0, 0 if first[y * w + x] else 65535) for x in range(w)))
    png('rgb', 2, 8, lambda y: b''.join(bytes((1, 2, 3) if first[y * w + x] else red) for x in range(w)), (b'tRNS', bytes((0, 1, 0, 2, 0, 3))))
    png('palette', 3, 8, lambda y: bytes(0 if first[y * w + x] else 1 for x in range(w)), (b'PLTE', bytes(3) + bytes(red)), (b'tRNS', b'\0'))
    png('palette4', 3, 4, lambda y: bytes((0 if first[y * w + x] else 1) << 4 | 1 for x in range(0, w, 2)), (b'PLTE', bytes(3) + bytes(red)), (b'tRNS', b'\0'), filters=(0,))
    for name, files, want in (('good', {'sprites/12345678/00.png': bytes(5), 'mod.txt': b'0123456789' * 10000}, 'zip'),
                              ('up', {'a.png': b'1', '../../b.png': b'2'}, 'bad'), ('deep', {'a/b/c/d/e.png': b'1'}, 'bad'), ('none', {}, 'bad')):
        with zipfile.ZipFile(f'{tmp}/{name}.zip', 'w', zipfile.ZIP_DEFLATED) as z:
            for file, data in files.items():
                z.writestr(file, data)
        args += [f'{tmp}/{name}.zip', want]
    with zipfile.ZipFile(f'{tmp}/huge.zip', 'w', zipfile.ZIP_DEFLATED) as z:       # 300 MB out of nothing
        with z.open('a.png', 'w') as f:
            for _ in range(300):
                f.write(bytes(1 << 20))
    args += [f'{tmp}/huge.zip', 'bad']
    with open(f'{tmp}/tone.wav', 'wb') as f:
        f.write(b'RIFF' + struct.pack('<I', 236) + b'WAVEfmt ' + struct.pack('<IHHIIHH', 16, 1, 2, 44100, 176400, 4, 16) + b'data' + struct.pack('<I', 200) + bytes(200))
    return args + [f'{tmp}/tone.wav', 'any']


def crash(port, symbols, tmp):
    """As a player starts it, and it waits for a disc: a crash is in the log file with the functions it was in, the
    program still ends by that signal, and the next start keeps the file."""
    env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'SKULLMONKEYS_')) and k not in ('DISPLAY', 'WAYLAND_DISPLAY')}
    env.update(SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='none', HOME=tmp, XDG_DATA_HOME=tmp)
    folder, text = f'{tmp}/skullmonkeys', ''
    for number in (signal.SIGSEGV, signal.SIGABRT):
        with subprocess.Popen([port], cwd=tmp, env=env, stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                              preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_CORE, (0, 0))) as p:
            try:
                for _ in range(200):
                    time.sleep(0.1)
                    if p.poll() is not None:
                        break
                    if os.path.exists(f'{folder}/skullmonkeys.log'):
                        with open(f'{folder}/skullmonkeys.log') as f:
                            if 'there is no copy of the game' in f.read():
                                break
                p.send_signal(number)
                code = p.wait(20)
            except subprocess.TimeoutExpired:
                code = 'never'
            finally:
                p.kill()
        if code != -number:
            return [f'crash: ends with {code} and not by signal {number}']
        with open(f'{folder}/skullmonkeys.log') as f:
            text = f.read()
        entry = text[text.find('CRASH: '):]
        try:
            names = '\n'.join(crash_names.named(entry, symbols))
        except ValueError as e:
            return [f'crash: {e}']
        print(names)
        if f'CRASH: signal {int(number)} ' not in entry or ', build ' not in entry or not re.search(r'  main\b', names) or not entry.endswith('  end\n'):
            return ['crash: the log file does not say where it was']
        if tmp in text:
            return ['the log file has the home folder in it']
    with open(f'{folder}/skullmonkeys.old.log') as f:
        return [] if 'CRASH: signal 11 ' in f.read() else ['the log file of the crash before is lost']


def main():
    args = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    args.add_argument('port', type=os.path.abspath)
    args.add_argument('--release', action='store_true')
    args.add_argument('--symbols', type=os.path.abspath)
    args = args.parse_args()
    port, bad = args.port, []
    with tempfile.TemporaryDirectory() as tmp:
        for test, include in TESTS.items():
            strict = ['-g', '-O1', '-fsanitize=address,undefined', '-fno-sanitize-recover=all'] if test in (FORMATS, FILES) else []
            if test in (WIND, FIRE, FOG):                # as in the game, see port/CMakeLists.txt: where a grain is depends on how it is rounded
                strict = ['-O2', '-msse2', '-mfpmath=sse', '-ffp-contract=off']
            subprocess.run([os.environ.get('CC', 'gcc'), *strict, *(f'-I{ROOT}/{i}' for i in include.split()), f'{ROOT}/{test}', '-o', f'{tmp}/t', '-lm'], check=True)
            if run_test(f'{tmp}/t', files_for_formats(tmp) if test == FORMATS else [], f'{tmp}/said'):
                bad.append(test)
        env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'SKULLMONKEYS_'))}
        env.update(SDL_VIDEODRIVER='offscreen', SDL_AUDIODRIVER='none', PORT_MAX_FRAMES='10', HOME=tmp, XDG_DATA_HOME=tmp)
        with open(f'{tmp}/log', 'w+') as f:
            try:
                code = subprocess.run([port], cwd=tmp, env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=f, timeout=30).returncode
            except subprocess.TimeoutExpired:
                code = 'never'
            f.seek(0)
            log = f.read()
        print(log)
        if code != 1 or 'context up' not in log or 'there is no copy of the game' not in log:
            bad.append(f'start without a game: exit {code}')
        if os.path.exists(f'{tmp}/skullmonkeys/skullmonkeys.log'):
            bad.append('a test wrote a log file')
        # As a player starts it, but without a desktop: it has to give up, and not wait for one with a message box.
        env = {k: v for k, v in env.items() if k not in ('DISPLAY', 'WAYLAND_DISPLAY', 'PORT_MAX_FRAMES')}
        env['SDL_VIDEODRIVER'] = 'x11'
        try:
            r = subprocess.run([port], cwd=tmp, env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, timeout=30)
            if r.returncode != 1 or 'SDL_Init failed' not in r.stderr:
                bad.append(f'start without a desktop: exit {r.returncode}\n{r.stderr}')
        except subprocess.TimeoutExpired:
            bad.append('start without a desktop: never ends')
        version = subprocess.run([port, '--version'], capture_output=True, text=True).stdout.strip()
        if not version or version == 'unknown':
            bad.append('no version')
        bad += crash(port, args.symbols or port, tmp)
    wrong, compared = check_types.check(args.symbols or port)
    print(compared, 'functions and variables compared')
    bad += wrong if compared > 500 else ['the program has no debugging information to compare declarations']
    # What it has in common with the C library must not be seen by other libraries, see port/exports.map.
    listed = subprocess.run(['nm', '-D', '--defined-only', port], capture_output=True, text=True, check=True).stdout
    seen = {l.split()[-1].split('@')[0] for l in listed.splitlines()} - {'__bss_start', '_edata', '_end', '_IO_stdin_used'}
    bad += [f'other libraries can see {name}' for name in sorted(seen) if name[:2] != '__']
    taken = {l.split()[-1].split('@')[0] for l in subprocess.run(['nm', '-D', '-u', port], capture_output=True, text=True, check=True).stdout.splitlines()}
    bad += [f'{name} is missing: the C library\'s would be called' for name in sorted(taken & OURS)]
    if args.release:
        needs = set(re.findall(r'NEEDED.*\[(.*)\]', subprocess.run(['readelf', '-d', port], capture_output=True, text=True).stdout))
        print('needs', *sorted(needs))
        bad += [f'needs {lib}' for lib in sorted(needs - SYSTEM)]
        data = open(port, 'rb').read()
        bad += [f'cannot use {lib}' for lib in FINDS if lib.encode() not in data]
    if bad:
        sys.exit('\n'.join(bad))


if __name__ == '__main__':
    main()
