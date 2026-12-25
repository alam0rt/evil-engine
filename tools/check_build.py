#!/usr/bin/env python3
"""Checks that need no copy of the game; the others are in README.md.

    tools/check_build.py PORT [--release]

The small tests in C; and that the program starts, opens a window and says that there is no game.
--release: also that it needs only libraries every system has, and can use the
usual ways to picture and sound.
"""
import os
import re
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TESTS = {'port/tests/pad_taps_test.c': 'port/include', 'mods/better-enemies/tests/turning_test.c': 'mods/better-enemies/include'}
SYSTEM = {'libc.so.6', 'libm.so.6', 'libGL.so.1', 'libdl.so.2', 'libpthread.so.0', 'librt.so.1', 'ld-linux.so.2',
          'libOpenGL.so.0', 'libGLX.so.0'}
FINDS = ['libX11.so', 'libwayland-client.so', 'libasound.so', 'libpulse', 'libudev.so']


def main():
    port, bad = os.path.abspath(sys.argv[1]), []
    with tempfile.TemporaryDirectory() as tmp:
        for test, include in TESTS.items():
            subprocess.run([os.environ.get('CC', 'gcc'), f'-I{ROOT}/{include}', f'{ROOT}/{test}', '-o', f'{tmp}/t'], check=True)
            if subprocess.run([f'{tmp}/t']).returncode:
                bad.append(test)
        env = {k: v for k, v in os.environ.items() if not k.startswith(('PORT_', 'SKULLMONKEYS_'))}
        env.update(SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_MAX_FRAMES='10', HOME=tmp, XDG_DATA_HOME=tmp)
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
        version = subprocess.run([port, '--version'], capture_output=True, text=True).stdout.strip()
        if not version or version == 'unknown':
            bad.append('no version')
    # What it has in common with the C library must not be seen by other libraries, see port/exports.map.
    listed = subprocess.run(['nm', '-D', '--defined-only', port], capture_output=True, text=True, check=True).stdout
    seen = {l.split()[-1].split('@')[0] for l in listed.splitlines()} - {'__bss_start', '_edata', '_end', '_IO_stdin_used'}
    bad += [f'other libraries can see {name}' for name in sorted(seen) if name[:2] != '__']
    if '--release' in sys.argv:
        needs = set(re.findall(r'NEEDED.*\[(.*)\]', subprocess.run(['readelf', '-d', port], capture_output=True, text=True).stdout))
        print('needs', *sorted(needs))
        bad += [f'needs {lib}' for lib in sorted(needs - SYSTEM)]
        data = open(port, 'rb').read()
        bad += [f'cannot use {lib}' for lib in FINDS if lib.encode() not in data]
    if bad:
        sys.exit('\n'.join(bad))


if __name__ == '__main__':
    main()
