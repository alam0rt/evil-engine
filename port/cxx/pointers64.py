"""For a 64-bit build: what translate.py wrote, with 4-byte pointers in the game's memory.

A field, or a member of an array, that is a pointer becomes Ptr<T> (psx_abi.hh). A `T **` is a place in the game's memory
where there is one, so it becomes `Ptr<T> *`. Pointers in registers and on the stack stay as they are. What this does not
understand is an error here or of the compiler.
"""
import re

BODY = re.compile(r'\b(?:struct|union)\s*(\w+)?\s*(?::\s*(?:public\s+)?\w+\s*)?\{')
FIELD = re.compile(r'\s*((?:const\s+|struct\s+)*(?:unsigned\s+|signed\s+)?\w+)\s*(\**[^;]*)$', re.S)
FUNCTIONS = {'ReadFn'}                                  # names of types that are a pointer to a plain function
# Where the game keeps a pointer in a number, or counts with one: (file, C++ text, new text, how often). The compiler stops at
# any that is missing here (-Werror=int-to-pointer-cast, and no -fpermissive), and at constants (port_number).
CASTS = [
    ('clayball.cc', 'result = (s32)e;', 'result = PsxAddress(e);', 2),
    ('drawable.cc', '((DrOffset *)((i) * 12 + (u32)this + a))', '((DrOffset *)((i) * 12 + (u8 *)this + a))', 1),
    # SwitchMap() writes one of the game's pointers here.
    ('effects.cc', '    void *mesh;\n', '    Ptr<void> mesh;\n', 1),
    ('gamestate.cc', 'MEMORY_END - (s32)start', 'MEMORY_END - (s32)PsxAddress(start)', 1),
    ('gamestate.cc', '(PolyGT4 *)p->tag', '(PolyGT4 *)port_pointer(p->tag)', 1),
    # These are numbers of tiles, not pointers.
    ('level_data.hh', 'void **movingTiles;', 'u32 *movingTiles;', 1),
    ('level_data.hh', 'void *MovingTile(', 'u32 MovingTile(', 1),
    ('level_data.cc', 'void *LevelData::MovingTile(', 'u32 LevelData::MovingTile(', 1),
    ('level_data.cc', 'movingTiles = (void **)data', 'movingTiles = (u32 *)data', 1),
    ('pad.cc', '(void *)RECORDING_BUFFER', 'port_pointer(RECORDING_BUFFER)', 1),
    ('player.cc', '(Platform *)HitAtPoint(8, EV_FIND_PLATFORM, 0)', '(Platform *)port_pointer(HitAtPoint(8, EV_FIND_PLATFORM, 0))', 1),
    ('player.cc', '(Platform *)g_pGameState->SendAt(px, WorldY(), 8, EV_FIND_PLATFORM, 0, this)',
     '(Platform *)port_pointer(g_pGameState->SendAt(px, WorldY(), 8, EV_FIND_PLATFORM, 0, this))', 1),
    ('screen.cc', '(u8 *)((ProgEnd() + 15) & ~15)', '(u8 *)port_pointer((ProgEnd() + 15) & ~15)', 1),
    ('shots.cc', '(Entity *)HitBox(4, EV_SHOT, 0)', '(Entity *)port_pointer(HitBox(4, EV_SHOT, 0))', 1),
    ('shots.cc', '(Entity *)HitBox(0x20, EV_TAKE, 0)', '(Entity *)port_pointer(HitBox(0x20, EV_TAKE, 0))', 1),
    ('sprite_ref.cc', '(Animation *)(i * sizeof(Animation) + (u32)list)', 'list + i', 1),
    # 0, 1 or a shape.
    ('world.hh', 'Drawable *removingShape;', 'u32 removingShape;', 1),
    ('world.cc', '(Drawable *)arg', 'arg', 1),
    ('world.cc', 'if (removingShape != (Drawable *)1) RemoveDrawing(removingShape);',
     'if (removingShape != 1) RemoveDrawing((Drawable *)port_pointer(removingShape));', 1),
    ('world.cc', '(SpawnDef *)(i * sizeof(SpawnDef) + (u32)from)', 'from + i', 1),
]
CONSTANT = re.compile(r'\((?:const )?\w+ \*+\)\s*\(?\s*-?(?!0(?:x0+)?\b)(?:0x[0-9A-Fa-f]+|\d+)\b')
STUB = re.compile(r'__asm__\("\.text\\n(\w+): (\w+): subl.*?call (\w+)\\n[^\n]*')


def fields(text, blank, close, apply):
    code, edits, seen = blank(text), [], set()
    for m in BODY.finditer(code):
        a, b = m.end(), close(code, m.end() - 1)
        body, depth = list(code[a:b]), 0
        for i, c in enumerate(body):                    # leave out what is in brackets
            depth += c == '{'
            if depth and c != '\n':
                body[i] = ' '
            if c == '}':
                depth -= 1
                if not depth:
                    body[i] = ';'
        at = a
        for part in ''.join(body).split(';'):
            start, at = at, at + len(part) + 1
            if re.search(r'\(|\b(typedef|static|operator)\b', part) or not (f := FIELD.match(part)):
                continue
            if '*' not in f[2] and f[1] not in FUNCTIONS:
                continue
            out = []
            for one in f[2].split(','):
                x = re.fullmatch(r'\s*(\**)\s*(\w+)\s*((?:\[[^\]]*\])*)\s*', one)
                if not x:
                    raise ValueError(f'field {part.strip()!r}')
                kind = f'PtrFn<{f[1]}>' if f[1] in FUNCTIONS else f[1]
                for _ in x[1]:
                    kind = f'Ptr<{kind}>'
                out.append(f'{kind} {x[2]}{x[3]}')
            where = start + len(part) - len(part.lstrip()), start + len(part)
            if where not in seen:
                seen.add(where)
                edits.append((*where, '; '.join(out)))
    return apply(text, edits)


def stub(m):
    """A destructor of another file: the compiler's name for it, for its name in the project."""
    return ''.join(f'extern "C" void {m[3]}(void *, int); extern "C" void Psx{kind}_{m[3]}(void *self) asm("{name}"); '
                   f'extern "C" void Psx{kind}_{m[3]}(void *self) {{ {m[3]}(self, 0); }} ' for kind, name in (('D1', m[1]), ('D2', m[2])))


def rewrite(name, text, blank, close, apply):
    for file, old, new, count in CASTS:
        if file == name:
            if (found := text.count(old)) != count:
                raise ValueError(f'pointers64.py: {old!r} is there {found} times, not {count}')
            text = text.replace(old, new)
    if m := CONSTANT.search(blank(text)):
        raise ValueError(f'pointers64.py: {m[0]!r} makes a pointer of a constant: see CASTS')
    text = fields(text, blank, close, apply)
    for pattern, to in (
            (r'operator\s+new\s*\(u32\b', 'operator new(PsxSize'),
            (r'operator\s+delete\s*\(void \*(\w*), u32\b', r'operator delete(void *\1, PsxSize'),
            (r'\bmemmove\b', 'GameMemmove'),               # its own one, with a signed size, which the port's C is not to get
            (r'(?m)(void \*(?:memcpy|memset|malloc)\((?:[^()]*, )?)[su]32\b(?=(?: \w+)?\))', r'\1PsxSize'),       # as the C library has them
            (r'\((s32|u32)\)\s*this\b', r'(\1)PsxAddress(this)'),
            (r'\bvoid \*vptr;', 'Ptr<void> vptr;'),
            (r'\b(\w+) \* ?\*(?= ?\w|\)|>)', r'Ptr<\1> *'),
            (r'(?m)^(?!.*\b(?:extern|asm)\b)(\s*(?:static\s+)?)(\w+) \*(\w+)(\[\w*\])(?=;| = )', r'\1Ptr<\2> \3\4'),
            (r'(_ZN\w+?(?:nw|dl)E(?:Pv)?)j\b', r'\1m')):    # size_t in the compiler's names
        text = re.sub(pattern, to, text)
    return STUB.sub(stub, text)
