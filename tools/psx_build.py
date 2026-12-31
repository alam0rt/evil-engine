"""Builds the PlayStation's program with mods in it. See check_psx.py.

The game's code is patched with the mods' changes and compiled with the compiler that gives the
original byte for byte. Then it is linked again, and everything behind a changed file moves. The game
refers to things by name, so that is no matter to it; Sony's libraries have some fixed addresses, which
are moved along (Moved). The game takes the memory behind the program as its heap, so that much less is left.

Everything of the original (objects, linker script, compiler) comes from a built breaking-the-mold.
"""
import os
import re
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(ROOT, 'mods'), os.path.join(ROOT, 'tools')]
import mods as M  # noqa: E402

START, END = 0x80010000, 0x800AE3E0     # of the original with its variables; the heap is behind it
END_NAME = 'D_800AE3E0'
CROSS = 'mipsel-unknown-linux-gnu-'


own_weak = {}                           # {build's folder: names that may be missing}


class Fails(Exception):
    pass


def call(args, **more):
    done = subprocess.run(args, capture_output=True, text=True, stdin=None if 'input' in more else subprocess.DEVNULL, **more)
    if done.returncode:
        raise Fails(done.stderr or done.stdout)
    return done.stdout


class Lab:
    def __init__(self, path):
        self.path = os.path.abspath(path)
        for need in ('build/SLES_010.90.map', 'build/SLES_010.90.elf', 'SLES_010.90.ld', 'tools/gcc-2.7.2-psx/cc1plus', 'tools/maspsx/maspsx.py'):
            if not os.path.exists(self / need):
                raise SystemExit(f'{self / need} is missing: run make there first')
        self.objects = sorted(set(re.findall(r'^\s+(build/\S+\.o)\(', self.read('SLES_010.90.ld'), re.M)))
        self.places = places(self.read('build/SLES_010.90.map'))
        self.pinned = {}
        for file in ('undefined_syms_auto.txt', 'undefined_syms.txt', 'undefined_funcs_auto.txt'):
            for name, at in re.findall(r'^\s*(\w+)\s*=\s*(0x\w+);', self.read(file), re.M):
                self.pinned[name] = int(at, 16)
        self.symbols = symbols(self / 'build/SLES_010.90.elf')

    def __truediv__(self, name):
        return os.path.join(self.path, name)

    def read(self, name):
        with open(self / name) as f:
            return f.read()


def places(text):
    """{(object, section): (address, size)} from a linker's map"""
    found = {}
    for section, at, size, name in re.findall(r'^ (\.\w+)\s+0x([0-9a-f]+)\s+0x([0-9a-f]+) (\S+\.o)$', text, re.M):
        if int(size, 16) and START <= int(at, 16):
            found[name, section] = int(at, 16), int(size, 16)
    return found


def symbols(elf):
    return {n: int(a, 16) for a, n in re.findall(r'^([0-9a-f]+) \w (\S+)$', call([CROSS + 'nm', elf]), re.M)}


class Moved:
    """Where an address of the original program is in the new one, and back."""
    def __init__(self, old, new, end):
        self.parts = sorted((at, size, new[key][0]) for key, (at, size) in old.items() if key in new)
        self.end = end - END                     # how far the variables without a name, and the heap, have moved

    def new(self, address, most=1 << 30):
        for at, size, to in self.parts:
            if at <= address < at + size:
                return to + address - at
        return address + self.end if address >= self.parts[-1][0] else address

    def same(self, value):
        """A word of the program's memory, so that it can be compared with the original's: an address of the
        program as there, and of the heap only that it is one. What is allocated from the top is elsewhere."""
        if self.heap <= value < 0x80200000:
            return 'heap'
        return self.old(value) if START <= value < self.heap else value

    def old(self, address):
        for at, size, to in self.parts:
            if to <= address < to + size:
                return at + address - to
        return address - self.end if address >= END + self.end - 0x9000 else address


def compile_unit(lab, out, unit, folder, includes):
    """folder/unit.cc -> out/unit.o, as the lab's Makefile does it"""
    base = f'{out}/{unit}'
    call(['cpp', '-x', 'c++', '-P', *(f'-I{i}' for i in includes), f'-I{lab / "include"}', f'-I{lab / "psyq"}', f'-I{ROOT}/port/include',
          '-D_LANGUAGE_C', '-DEVIL_PSX=1', f'{folder}/{unit}.cc', '-o', base + '.ii'])
    flags = '-O3 -G8 -fno-builtin -mno-abicalls -mcpu=3000'.split()
    call([lab / 'tools/gcc-2.7.2-psx/cc1plus', '-quiet', *flags, base + '.ii', '-o', base + '.cc1.s'])
    text = call([sys.executable, lab / 'tools/maspsx/maspsx.py', '--aspsx-version=2.79', '-G8', '--expand-div', base + '.cc1.s'])
    with open(base + '.maspsx.s', 'w') as f:
        f.write(text)
    text = call([sys.executable, os.path.join(lab.path, 'tools/cxx_rename.py'), unit, base + '.maspsx.s'])
    call([CROSS + 'as', *'-EL -march=r3000 -mtune=r3000 -no-pad-sections -G0 -O1'.split(), f'-I{lab / "include"}', '-o', base + '.o'], input=text)
    # The old compiler shows every file a static variable whose struct has no name.
    with open(f'{folder}/{unit}.cc') as f:
        hidden = re.findall(r'^static struct \{.*?^\} (\w+)', f.read(), re.M | re.S)
    if hidden:
        call([CROSS + 'objcopy', *(f'--localize-symbol={n}' for n in hidden), base + '.o'])


# For tests, in the original and with mods alike: no films (the emulator cannot be relied on to play them),
# and the first level or, for the demo, the menu, which starts it after a moment instead of 36 seconds.
def for_test(level):
    return [('gamestate.cc', r'(?<=\n        u8 mode;\n)', f'        if (level.step == 0xFF) level.SeekLevel({level}, 0, 0);\n'),
            ('menu.cc', r'(?<=\+\+idleFrames > )1800\b', '30')]


def sources(names, out, level=None):
    """The game's files that these mods change, written to out/src; and those that are theirs."""
    folder, src = f'{out}/src', os.path.join(ROOT, 'src/cxx')
    os.makedirs(folder, exist_ok=True)
    files = {n: open(f'{src}/{n}').read() for n in os.listdir(src)}
    changed = set()
    for name in names:
        listed, headers = M.patches(name, 'psx')
        touched = set()
        for file, old, new, count in listed:
            if files[file].count(old) != count:
                raise Fails(f'{name}: its change to {file} does not fit')
            files[file] = files[file].replace(old, new)
            touched.add(file)
        for file in touched:
            changed.add(file)
            files[file] = ''.join(f'#include "{h}"\n' for h in headers) + files[file]
    for file, place, text in for_test(level) if level is not None else []:
        files[file], n = re.subn(place, text, files[file])
        if n != 1:
            raise Fails(f'the test does not fit {file}')
        changed.add(file)
    if any(f.endswith('.hh') for f in changed):
        changed |= {f for f in files if f.endswith('.cc')}
    for name, text in files.items():
        with open(f'{folder}/{name}', 'w') as f:
            f.write(text)
    if 'title-menu' in names:
        with open(f'{folder}/psx_mods.hh', 'w') as f:
            f.write('static const char *const psxMods[] = {\n')
            for name in names:
                f.write(f'    "{name.upper().replace("-", " ")}",\n')
            f.write('    0 };\n')
            if 'vapour' in names:
                f.write(f'#define PSX_VAPOUR {names.index("vapour")}\nextern int vapourOff;\n')
    own, weak, events = {}, set(), []
    mods = M.load()
    for name in names:
        for file, path in M.psx_sources(name, mods[name]).items():
            own[file[:-3]] = os.path.dirname(path)
            with open(path) as f:
                text = f.read()
            weak |= set(re.findall(r'(\w+)\([^()]*\) __attribute__\(\(weak\)\)', text))
            events += re.findall(r'^(?:extern "C" )?void (evil_\w+_event)\(const EvilEvent \*', text, re.M)
    if names:
        with open(f'{folder}/evil_events.cc', 'w') as f:
            f.write('struct EvilEvent;\nextern "C" {\n' + ''.join(f'void {e}(const EvilEvent *);\n' for e in events)
                    + 'extern void (*const g_evilEvents[])(const EvilEvent *) = { ' + ''.join(f'{e}, ' for e in events) + '0 };\n}\n')
        own['evil_events'] = folder
    own_weak[out] = weak
    return folder, sorted(f[:-3] for f in changed if f.endswith('.cc')), own


def link(lab, out, replaced, own, gp, moved, own_bss):
    """One pass; what it gives has to be put in again until nothing changes."""
    script = lab.read('SLES_010.90.ld')
    script = re.sub(r'_gp = 0x\w+;', f'_gp = {gp:#x};', script)
    for unit in replaced:
        script = script.replace(f'build/src/{unit}.o(', f'{out}/{unit}.o(')
    for section in ('.rodata', '.text', '.data', '.sdata', '.sbss'):
        found = list(re.finditer(rf'^.*\.o\({re.escape(section)}\);\n', script, re.M))
        # Sony's start clears everything from main.o's last small variable on, so theirs go before that file.
        last = next(m.start() for m in found if '/main.o' in m[0]) if section == '.sdata' else found[-1].end()
        script = script[:last] + ''.join(f'        {out}/{u}.o({section});\n' for u in own) + script[last:]
    end = moved.end + END if moved else END
    start = end - own_bss
    script = script.replace('    /DISCARD/', f'    .own {start:#x} (NOLOAD) : SUBALIGN(8)\n    {{\n        own_START = .;\n'
                            + ''.join(f'        {out}/{u}.o(.bss);\n' for u in own) + '        own_END = ALIGN(16);\n    }\n\n    /DISCARD/')
    base = Moved(lab.places, moved.where, start) if moved else None
    pins = ''.join(f'{n} = {(end if n == END_NAME else base.new(a) if base and START <= a < END else a):#x};\n' for n, a in lab.pinned.items())
    with open(f'{out}/link.ld', 'w') as f:
        f.write(script + '\n' + pins + ''.join(f'PROVIDE({n} = evil_nothing);\n' for n in sorted(own_weak[out])))
    objects = [f'{out}/{o[10:]}' if o[10:-2] in replaced and o.startswith('build/src/') else o for o in lab.objects]
    # The first pass only measures: the small variables may still be too far from where the pointer to them was.
    measure = [] if moved else ['--noinhibit-exec']
    call([CROSS + 'ld', '-nostdlib', *measure, '-T', f'{out}/link.ld', '-Map', f'{out}/game.map', '-o', f'{out}/game.elf', *objects,
          *(f'{out}/{u}.o' for u in own)], cwd=lab.path)


def build(lab, names, out, level=None, pad=0):
    """The program with these mods, as out/game.exe; and Moved. `level`: to be tested, see for_test.
    `pad`: that many bytes more in each part, to test that it can be moved."""
    os.makedirs(out, exist_ok=True)
    folder, replaced, own = sources(names, out, level)
    includes = [folder] + [f'{ROOT}/mods/{n}/include' for n in names]
    if pad:
        with open(f'{folder}/pad.cc', 'w') as f:
            f.write(f'extern "C" {{ int pad_code() {{ return 1; }} char pad_bss[{pad}]; char pad_data[{pad}] = {{ 1 }}; extern const char pad_const[{pad}] = {{ 1 }}; }}\n')
        own['pad'] = folder
    bad = []
    for unit, where in [(u, folder) for u in replaced] + list(own.items()):
        try:
            compile_unit(lab, out, unit, where, includes)
        except Fails as e:
            bad.append((unit, str(e)))
    if bad:
        raise Fails('\n'.join(f'{u}.cc does not compile:\n{e}' for u, e in bad))
    gp, moved, bss = 0x800A5954, None, 0
    for _ in range(6):
        link(lab, out, replaced, own, gp, moved, bss)
        text = open(f'{out}/game.map').read()
        where = {(re.sub(rf'^{re.escape(out)}/', 'build/src/', n) if n.startswith(out) and n[len(out) + 1:-2] in replaced else n, s): v
                 for (n, s), v in places(text).items()}
        names_now = symbols(f'{out}/game.elf')
        for (n, part), (at, size) in where.items():
            if part in ('.data', '.sdata') and n.startswith(out) and at + size > names_now['g_pCurrentInputState']:
                raise Fails(f'{n}: its {part} would be cleared at the start')
        bss = names_now['own_END'] - names_now['own_START']
        grown = names_now['main_BSS_START'] - lab.symbols['main_BSS_START']
        first = min(at for (n, s), (at, _) in lab.places.items() if s == '.sdata' and at >= 0x800A5954)
        key = next(k for k, v in lab.places.items() if v[0] == first)
        now = Moved(lab.places, where, END + (grown + 15 & ~15) + bss)
        now.where = where
        state = (where[key][0], now.end, bss)
        if moved and state == last:
            break
        gp, moved, last = where[key][0], now, state
    else:
        raise Fails('the linker does not come to an end')
    heap = Moved(lab.places, where, END + moved.end - bss)
    call([CROSS + 'objcopy', '-O', 'binary', '-j', '.header', '-j', '.main', f'{out}/game.elf', f'{out}/game.exe'])
    data = bytearray(open(f'{out}/game.exe', 'rb').read())
    data += bytes(-len(data) % 2048)
    # Addresses that Sony's data has as plain numbers.
    for file, unit in ((lab / 'asm/data/8E680.data.s', 'build/asm/data/8E680.data.o'), (lab / 'asm/data/8E9E0.data.s', 'build/asm/data/8E9E0.data.o')):
        for at, value in re.findall(r'/\* \w+ (\w{8}) \w+ \*/ \.word 0x(800[1-9A]\w{4})\b', open(file).read()):
            place = heap.new(int(at, 16)) - START + 0x800
            assert struct.unpack_from('<I', data, place)[0] == int(value, 16), f'{at} is not where it should be'
            struct.pack_into('<I', data, place, heap.new(int(value, 16)))
    struct.pack_into('<I', data, 0x10, names_now['start'])
    struct.pack_into('<I', data, 0x1C, len(data) - 0x800)
    with open(f'{out}/game.exe', 'wb') as f:
        f.write(data)
    heap.symbols, heap.grown = names_now, moved.end
    heap.end = moved.end - bss
    heap.heap = moved.end
    return heap
