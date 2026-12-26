#!/usr/bin/env python3
"""The crash in a player's log file, with the names of the functions.

    tools/crash_names.py skullmonkeys.log SYMBOLS

SYMBOLS: skullmonkeys.debug of that release, or a program that was not stripped. port/README.md says where they are.
"""
import re
import subprocess
import sys


def build_of(symbols):
    notes = subprocess.run(['readelf', '-n', symbols], capture_output=True, text=True, check=True).stdout
    found = re.search(r'Build ID: ([0-9a-f]+)', notes)
    return found and found[1]


def named(log, symbols):
    """The lines of each crash in the text of a log file, with names behind the places in the program."""
    out, have = [], build_of(symbols)
    for entry in re.findall(r'^CRASH: .*\n(?:  .*\n?)*', log, re.M):
        build = re.search(r', build ([0-9a-f]+)$', entry.split('\n')[0])
        if build and build[1] != have:
            raise ValueError(f'the crash was in build {build[1]}, and these are the symbols of {have}')
        if not build:
            out.append('(the log file does not name the build: the names are only right if these are its symbols)')
        for line in entry.splitlines():
            place = re.search(r' skullmonkeys\+(0x[0-9a-f]+)$', line)
            if place:
                # -i: a function that the compiler put into its caller has a line of its own.
                names = subprocess.run(['addr2line', '-fipsCe', symbols, place[1]], capture_output=True, text=True, check=True).stdout
                names = [re.sub(r' at \?*:[?0]$| \(discriminator \d+\)', '', n.strip()) for n in names.splitlines()]
                if names[-1].startswith('??') and not subprocess.run(['nm', symbols], capture_output=True).stdout:
                    raise ValueError(f'{symbols} has no symbols')
                line = f'{line:<34}  ' + ('\n' + ' ' * 36).join(names)
            out.append(line)
    return out


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with open(sys.argv[1], errors='replace') as f:
        try:
            lines = named(f.read(), sys.argv[2])
        except (ValueError, subprocess.CalledProcessError) as e:
            sys.exit(str(e))
    print('\n'.join(lines) or 'no crash in this file')


if __name__ == '__main__':
    main()
