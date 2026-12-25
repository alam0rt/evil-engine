#!/usr/bin/env python3
"""Writes mods/own-files/pc/asset_names.c, the names of the sprites and sounds, from the headers that have them."""
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
names = {}
for header in ('include/Game/asset_ids.h', 'src/cxx/asset_names.hh'):
    with open(f'{ROOT}/{header}') as f:
        for name, number in re.findall(r'^#define ((?:SPR|FX)_\w+)\s+(0x[0-9a-fA-F]+)u?\b', f.read(), re.M):
            names.setdefault(int(number, 16), name)
with open(f'{ROOT}/mods/own-files/pc/asset_names.c', 'w') as f:
    f.write('/* Written by tools/asset_names.py. In the order of the numbers. */\n#include "own_files.h"\n\n'
            'static const struct { unsigned id; const char *name; } k_names[] = {\n')
    f.writelines(f'    {{ 0x{i:08X}u, "{names[i]}" }},\n' for i in sorted(names))
    f.write('''};

const char *own_asset_name(unsigned id) {
    int low = 0, high = (int)(sizeof(k_names) / sizeof(k_names[0])) - 1;
    while (low <= high) {
        int mid = (low + high) / 2;
        if (k_names[mid].id == id) return k_names[mid].name;
        if (k_names[mid].id < id) low = mid + 1;
        else high = mid - 1;
    }
    return 0;
}
''')
