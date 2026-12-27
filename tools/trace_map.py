#!/usr/bin/env python3
"""Where a build of the port has what the PlayStation has elsewhere, for PORT_TRACE_MAP (port/spec/port_trace.c).

    tools/trace_map.py PORT > MAP

A line for each function and variable of symbol_addrs.txt that is in the program: its address on the PlayStation, how
long it is there, and how far it is from g_GameStateBase in the program. Only for this very build, and not without its
symbols.
"""
import bisect
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MEMORY = range(0x80010000, 0x80200000)
LONGEST, UNKNOWN = 0x2000, 0x400


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    with open(os.path.join(ROOT, 'symbol_addrs.txt')) as f:
        places = {name: int(address, 16) for name, address in re.findall(r'^(\w+)\s*=\s*(0x[0-9A-Fa-f]+)', f.read(), re.M)}
    order = sorted(set(places.values()))
    table = subprocess.run(['nm', sys.argv[1]], capture_output=True, text=True, check=True).stdout
    here = {}
    for address, name in re.findall(r'^([0-9a-f]+) [A-Za-z] (\w+)$', table, re.M):
        here.setdefault(name, set()).add(int(address, 16))
    here = {name: min(found) for name, found in here.items() if len(found) == 1}     # static ones can be there twice
    if 'g_GameStateBase' not in here:
        sys.exit(f'{sys.argv[1]} has no symbols')
    for name, address in sorted(here.items()):
        at, size = places.get(name), UNKNOWN
        if at is not None:
            after = bisect.bisect_right(order, at)
            if after < len(order):
                size = min(order[after] - at, LONGEST)
        elif m := re.fullmatch(r'(?:D|B|jpt|jtbl)_([0-9A-Fa-f]{8})', name):
            at = int(m[1], 16)              # tables that only have their address for a name
        if at is not None and at in MEMORY:
            print(f'{at:08x} {size:x} {address - here["g_GameStateBase"]}')


if __name__ == '__main__':
    main()
