#!/usr/bin/env python3
"""Copy the game's own code from the repository where it is matched with the original.

    tools/sync_game.py LAB [COMMIT]     copy it from a clone of breaking-the-mold (default: master)
    tools/sync_game.py --check          is every copied file as it was copied?

The game's code is changed only there, because only there a check shows that it still gives the
original program byte for byte. These are plain copies; GAME_SOURCE names the commit they are from
and has the SHA-256 of each. What this repository changes in the game is in port/cxx/patches.py and
in the mods, and is laid over the copy while building.
"""
import hashlib
import io
import os
import subprocess
import sys
import tarfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIST = os.path.join(ROOT, 'GAME_SOURCE')
FOLDERS = ['src/cxx']           # nothing else may be in these
FILES = ['symbol_addrs.txt', 'tools/cxx_symbols.py', 'tools/cxx_symbols.txt', 'include/common.h', 'include/globals.h'] + [
    f'include/Game/{name}.h' for name in ('asset_ids', 'blbacc_records', 'entity', 'entity_types', 'game_state',
                                          'input_state', 'level_data_context', 'player_state')]


def present():
    found = [f for f in FILES if os.path.exists(os.path.join(ROOT, f))]
    for folder in FOLDERS:
        for path, _, names in os.walk(os.path.join(ROOT, folder)):
            found += [os.path.relpath(os.path.join(path, name), ROOT) for name in names]
    return {f: hashlib.sha256(open(os.path.join(ROOT, f), 'rb').read()).hexdigest() for f in found}


def check():
    listed = {}
    for line in open(LIST):
        words = line.split()
        if len(words) == 2 and len(words[0]) == 64:
            listed[words[1]] = words[0]
    now = present()
    bad = [f'{f}: ' + ('missing' if f not in now else 'not copied from the lab' if f not in listed else 'changed here')
           for f in sorted(set(listed) | set(now)) if listed.get(f) != now.get(f)]
    if bad:
        sys.exit('\n'.join(bad) + '\n\nChange the game\'s code in breaking-the-mold, then run tools/sync_game.py.')
    print(f'{len(listed)} files are as they were copied')


def copy(lab, commit):
    def git(*args):
        return subprocess.run(['git', '-C', lab, *args], check=True, capture_output=True).stdout
    commit = git('rev-parse', commit + '^{commit}').decode().strip()
    data = git('archive', commit, *FOLDERS, *FILES)
    for f in present():
        os.remove(os.path.join(ROOT, f))
    with tarfile.open(fileobj=io.BytesIO(data)) as tar:
        tar.extractall(ROOT, filter='data')
    with open(LIST, 'w') as f:
        f.write('# Copied by tools/sync_game.py. Do not change these files here.\n'
                f'repository https://github.com/alam0rt/breaking-the-mold\ncommit {commit}\n')
        f.writelines(f'{sha} {name}\n' for name, sha in sorted(present().items()))
    print(f'copied from {commit}')


if __name__ == '__main__':
    if sys.argv[1:] == ['--check']:
        check()
    elif len(sys.argv) in (2, 3) and sys.argv[1][0] != '-':
        copy(sys.argv[1], (sys.argv + ['master'])[2])
    else:
        sys.exit(__doc__)
