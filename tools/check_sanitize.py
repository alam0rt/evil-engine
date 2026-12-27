#!/usr/bin/env python3
"""Play the other checks with a build that has gcc's sanitizers (make check-sanitize), and fail for any report.

    tools/check_sanitize.py build-sanitize/skullmonkeys --out DIR [--jobs N] [--only replays,files,stages,maps,random] [--first N] [--runs N]

SKULLMONKEYS_BLB names the game's data. For each run of the program DIR has run.N, the settings to start it with
again, and output.N, with the reports in it. To try one again, start DIR/skullmonkeys, which has the limits that such
a program needs. What is found and what not: port/README.md.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# NVIDIA's 32-bit driver calls mmap64 with a stack that is not aligned to 16 bytes, and ASan's ends the program for
# that (seen in level 17). So Mesa's is used where there is one, for 64 bits as well.
MESA = ['/run/opengl-driver{}/share/glvnd/egl_vendor.d/50_mesa.json', '/usr/share/glvnd/egl_vendor.d/50_mesa.json']


def library_folders(port, mesa):
    """The sanitizer calls dlopen in the place of SDL and the others, so the folders that are written
    in those (RUNPATH, as on Nix) would not count. Those of the graphics driver come first: SDL may bring
    older libraries than it needs. But each of them may bring a C library, and all need the newest."""
    listed = subprocess.run([port], env={**os.environ, 'LD_TRACE_LOADED_OBJECTS': '1'}, capture_output=True, text=True, timeout=20).stdout
    if 'libasan' not in listed or 'libubsan' not in listed:
        sys.exit(f'{port} is not built with PORT_SANITIZE=address,undefined')
    libs, folders = re.findall(r'=> (/\S+)', listed), []
    if mesa:
        with open(mesa) as f:
            driver = json.load(f)['ICD']['library_path']
        if driver.startswith('/'):
            libs.insert(0, driver)
    for lib in libs:
        said = subprocess.run(['readelf', '-d', lib], capture_output=True, text=True, check=True).stdout
        for folder in ':'.join(re.findall(r'R(?:UN)?PATH.*\[(.*)\]', said)).split(':'):
            if folder.startswith('/') and folder not in folders:
                folders.append(folder)
                libs += glob.glob(f'{folder}/libSDL3.so.0')     # SDL2 may be a shell around it
    for name, version in ('libstdc++.so.6', rb'GLIBCXX_3\.4\.(\d+)'), ('libc.so.6', rb'GLIBC_2\.(\d+)'):
        having = [f for f in folders if os.path.exists(f'{f}/{name}')]
        if having:
            newest = max(having, key=lambda f: newest_version(f'{f}/{name}', version))
            folders.remove(newest)
            folders.insert(0, newest)
    return folders


def newest_version(library, pattern):
    with open(library, 'rb') as f:
        return max((int(v) for v in re.findall(pattern, f.read())), default=0)


def launcher(port, out):
    """What the checks start: the program with the options, and its output in files, so that no report is
    missed whatever a check does with it. It goes on after a report, to show the others too.

    With random addresses ASan sometimes does not find room when it starts, and prints without end. A shell or a
    check that collects that takes all of the memory. So: the addresses are not random, all output goes to a file
    first, no file can get larger than 20 MB (the program is ended then), and nothing runs for ever."""
    options = f'halt_on_error=0:print_stacktrace=1'
    with open(port, 'rb') as f:
        folder = '-32' if f.read(5)[4] == 1 else ''
    mesa = next((m for m in (m.format(folder) for m in MESA) if os.path.exists(m)), None)
    folders = ':'.join(library_folders(port, mesa))
    with open(f'{out}/skullmonkeys', 'w') as f:
        f.write(f"""#!/bin/sh
env | grep -E '^(PORT|SKULLMONKEYS)_' > "{out}/run.$$"
echo "arguments: $*" >> "{out}/run.$$"
export UBSAN_OPTIONS="{options}"
# Leaks are left out: the graphics driver has many.
export ASAN_OPTIONS="{options}:detect_leaks=0:detect_stack_use_after_return=1"
export LP_NUM_THREADS=1    # Mesa without a graphics card would take all processors
# PulseAudio shares more memory than a file may be large here, and that would end the program.
export SDL_AUDIODRIVER="${{SDL_AUDIODRIVER:-dummy}}"
{f"export __EGL_VENDOR_LIBRARY_FILENAMES='{mesa}'" if mesa else ''}
ulimit -c 0
ulimit -f {20 * 2048}      # dash counts in 512 bytes, bash too if it is sh
# --foreground: so that the check's own timeout ends the program too.
# The folders are only for the program: timeout and the others can need another C library.
timeout --foreground -k 10 600 setarch "$(uname -m)" -R env {f"LD_LIBRARY_PATH='{folders}' " if folders else ''}'{port}' "$@" > "{out}/output.$$" 2>&1
code=$?
cat "{out}/output.$$"
exit $code
""")
    os.chmod(f'{out}/skullmonkeys', 0o755)
    return f'{out}/skullmonkeys'


def findings(out):
    """Each place once, with one of the runs."""
    found = {}
    for file in sorted(glob.glob(f'{glob.escape(out)}/output.*')):
        with open(file, errors='replace') as f:
            lines = [l.strip().replace(ROOT + '/', '') for l in f]
        said = [l for l in lines if ': runtime error: ' in l or l.startswith('SUMMARY: ')]
        if not said:        # it did not come to the end of a report
            said = [l for l in lines if 'AddressSanitizer' in l][:1]
        for line in said:
            found.setdefault(line.split(': runtime error: ')[0], f'{line} ({os.path.basename(file)})')
    return list(found.values())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('port')
    ap.add_argument('--out', required=True)
    ap.add_argument('--jobs', type=int, default=min(6, os.cpu_count() or 1))
    ap.add_argument('--only', default='replays,files,stages,maps')
    ap.add_argument('--first', type=int, default=0, help='for random, which is only played if it is named: see play_random.py')
    ap.add_argument('--runs', type=int, default=98)
    args = ap.parse_args()
    out, only = os.path.abspath(args.out), args.only.split(',')
    os.makedirs(out, exist_ok=True)
    for old in glob.glob(f'{glob.escape(out)}/run.*') + glob.glob(f'{glob.escape(out)}/output.*'):
        if re.fullmatch(r'(run|output)\.\d+', os.path.basename(old)):     # only what this made before
            os.remove(old)
    program = launcher(os.path.abspath(args.port), out)
    checks = {'replays': ['check_replays.py', program, '--kinds', 'plain,mods,wide', '--patience', '10', '--jobs', str(args.jobs)],
              'files': ['check_files.py', program], 'stages': ['check_stages.py', program, os.environ['SKULLMONKEYS_BLB']],
              'maps': ['check_maps.py', program, '--levels', 'SCIE SNOW FINN', '--broken', '60', '--jobs', str(args.jobs)],
              'random': ['play_random.py', program, '--first', str(args.first), '--runs', str(args.runs), '--patience', '5',
                         '--jobs', str(args.jobs), '--out', f'{out}/random']}
    bad = []
    for name, (check, *rest) in checks.items():
        if name in only:
            print(f'{check}:', flush=True)
            # PYTHON_CPU_COUNT: those two take half of it.
            if subprocess.run([sys.executable, f'{ROOT}/tools/{check}', *rest], env={**os.environ, 'PYTHON_CPU_COUNT': str(args.jobs * 2)}).returncode:
                bad.append(f'{check} failed')
    runs = len(glob.glob(f'{glob.escape(out)}/run.*'))
    found = findings(out)
    print('\n'.join(bad + found + [f'{runs} runs, {len(found)} places reported']))
    sys.exit(bool(bad or found))


if __name__ == '__main__':
    main()
