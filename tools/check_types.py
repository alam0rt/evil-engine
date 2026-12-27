#!/usr/bin/env python3
"""Do all parts of the program mean the same by a function?

    tools/check_types.py PROGRAM

C and C++ say for themselves what they expect of a function in another file, and the linker does not compare it. Where one
means a number and the other a pointer, it goes well only as long as both have 4 bytes. PROGRAM has the debugging
information, which has every declaration that is used. This compares them with the function itself, and also variables.

Not reported, for they do no harm: a smaller number where a larger one is given, a result that is not taken, and pointers
to different things: the same class has another name in each file of the game.
"""
import re
import subprocess
import sys

ENTRY = re.compile(r' <(\w+)><(\w+)>: Abbrev Number: \d+ \(DW_TAG_(\w+)\)')
VALUE = re.compile(r'    <\w+> +DW_AT_(\w+) *: (?:\([^)]*\):? )*(.*)')        # each readelf has its own words in front of a value
WANTED = {'name', 'linkage_name', 'type', 'specification', 'abstract_origin', 'byte_size', 'declaration', 'prototyped', 'decl_line',
          'language', 'language_name', 'external'}
# In the game itself: a method of four parameters, of which its body names only the first two.
KNOWN = {'DeathSmoke_OnEvent'}
SAME = {'typedef', 'const_type', 'volatile_type', 'restrict_type', 'atomic_type'}


def entries(program):
    """Everything in the debugging information: place -> [depth, tag, values, unit, children, what it is in]."""
    out, open_, unit, now = {}, [], None, None
    with subprocess.Popen(['readelf', '--debug-dump=info', '-W', program], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, errors='replace') as p:
        for line in p.stdout:
            if line.startswith('    '):
                m = VALUE.match(line)
                if m and now and m[1] in WANTED:
                    now[2][m[1]] = m[2].strip()
                continue
            m = ENTRY.match(line)
            if not m:
                continue
            depth, at = int(m[1], 16), int(m[2], 16)
            now = out[at] = [depth, m[3], {}, None, [], None]
            if depth == 0:
                unit = now
            now[3] = unit
            del open_[depth:]
            if open_:
                open_[-1][4].append(now)
                now[5] = open_[-1]
            open_.append(now)
    return out


def refer(all_, entry, name):
    m = re.search(r'<0x(\w+)>', entry[2].get(name, ''))
    return m and all_.get(int(m[1], 16))


def number(text):
    return int((re.search(r'0x\w+|\d+', text or '0') or ['0'])[0], 0)


def kind(all_, entry):
    """What matters of the type of an entry: how it is given to a function, and how many bytes it has."""
    t = refer(all_, entry, 'type')
    while t and t[1] in SAME:
        t = refer(all_, t, 'type')
    if not t:
        return 'nothing', 0
    if t[1] in ('pointer_type', 'reference_type', 'rvalue_reference_type'):
        return 'pointer', 0
    if t[1] in ('base_type', 'enumeration_type'):
        name = t[2].get('name', '')
        if 'float' in name or 'double' in name:
            return name, 0
        # A long has 4 or 8 bytes, as the system likes.
        return 'long' if 'long' in name and 'long long' not in name else 'number', number(t[2].get('byte_size'))
    if t[1] == 'array_type':
        return 'array', 0
    return 'struct', number(t[2].get('byte_size'))


def fits(given, wanted):
    if given[0] != wanted[0]:
        return False
    return given[1] >= wanted[1] if given[0] == 'number' else given == wanted


def spell(k):
    return f'{k[1]}-byte number' if k[0] == 'number' else f'struct of {k[1]} bytes' if k[0] == 'struct' else k[0]


def compare(all_):
    made, used, places = {}, {}, {}
    for entry in all_.values():
        tag, v = entry[1], entry[2]
        if tag not in ('subprogram', 'variable'):
            continue
        first = refer(all_, entry, 'specification') or refer(all_, entry, 'abstract_origin') or entry
        first = refer(all_, first, 'specification') or first
        name = first[2].get('linkage_name') or first[2].get('name')
        if not name or not (first[2].get('external') or v.get('external')):
            continue
        # A name made by a C++ compiler has the types in it, and some compilers do not give those of constructors.
        if name.startswith('_Z') or (first[5][1] in ('structure_type', 'class_type') and 'linkage_name' not in first[2]):
            continue
        if 'declaration' in v and not number(first[2].get('decl_line')):     # the compiler's own, as memcpy: nobody wrote it
            continue
        where = f'{entry[3][2].get("name", "?")}:{number(first[2].get("decl_line"))}'
        if tag == 'variable':
            says = [kind(all_, first)]
            if says[0][0] in ('array', 'struct', 'nothing'):
                continue
        else:
            language = entry[3][2].get('language') or entry[3][2].get('language_name', '')
            takes = [c for c in first[4] if c[1] == 'formal_parameter']
            # In C, f() says nothing about what it takes.
            silent = 'C++' not in language and 'prototyped' not in first[2] and 'prototyped' not in v and not takes
            says = [kind(all_, first)] + [kind(all_, c if 'type' in c[2] else refer(all_, c, 'abstract_origin') or c) for c in takes]
            says = (says, any(c[1] == 'unspecified_parameters' for c in first[4]), silent)
        if 'declaration' not in v:
            made[name], places[name] = says, where
        else:
            used.setdefault(name, {}).setdefault(repr(says), (says, where))
    # used: (what it gives back and takes, whether more may follow, whether it says nothing), or for a variable [its type]
    bad = []
    for name in sorted(set(made) & set(used) - KNOWN):
        for says, where in used[name].values():
            wrong, real = [], made[name]
            if isinstance(says, list) != isinstance(real, list):
                wrong = ['a function here, a variable there']
            elif isinstance(says, list):
                if says != real:
                    wrong = [f'{spell(says[0])}, and is a {spell(real[0])}']
            else:
                if says[0][0][0] != 'nothing' and not fits(real[0][0], says[0][0]):
                    wrong.append(f'expects a {spell(says[0][0])}, and gets a {spell(real[0][0])}')
                if not says[2] and not real[2]:
                    if len(says[0]) != len(real[0]) or bool(says[1]) != bool(real[1]):
                        wrong.append(f'gives {len(says[0]) - 1} things, and it takes {len(real[0]) - 1}')
                    wrong += [f'gives a {spell(a)} as number {i}, and it takes a {spell(b)}'
                              for i, (a, b) in enumerate(zip(says[0][1:], real[0][1:]), 1) if not fits(a, b)]
            bad += [f'{name}: {where} {w} ({places[name]})' for w in wrong]
    return bad, len(set(made) & set(used))


def check(program):
    """What is wrong, and how many functions and variables were compared."""
    return compare(entries(program))


if __name__ == '__main__':
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    found, compared = check(sys.argv[1])
    print(f'{compared} functions and variables compared')
    sys.exit('\n'.join(found) or 0)
