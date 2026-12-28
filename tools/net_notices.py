#!/usr/bin/env python3
"""The notices of the libraries that are in evil-net, for the package: who made them, and under which licence.

    tools/net_notices.py FILE [--target TARGET]

It takes what Cargo.lock says is in the program (not what only builds or tests it) and the files that each library brings along.
It fails if one has a licence that is not in ALLOWED: that one has to be looked at first.
"""
import argparse
import json
import os
import re
import subprocess
import sys

NET = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'net')
ALLOWED = {'MIT', 'MIT-0', 'Apache-2.0', 'BSD-2-Clause', 'BSD-3-Clause', 'ISC', 'Zlib', 'BSL-1.0', 'CC0-1.0', 'Unlicense', 'Unicode-3.0', 'CDLA-Permissive-2.0'}
FILES = ('license', 'licence', 'copying', 'copyright', 'notice', 'unlicense')
# What the compiler itself puts into every program.
ALWAYS = """Rust's standard library, https://github.com/rust-lang/rust: MIT OR Apache-2.0
  Copyright (c) The Rust Project Contributors
musl, https://musl.libc.org: MIT
  Copyright (c) 2005-2020 Rich Felker, et al."""


def allowed(licence):
    """Of `A OR B` one is enough, of `A AND B` it takes both."""
    text = licence.replace('/', ' OR ').replace(' WITH LLVM-exception', '')
    words = re.findall(r'\(|\)|[^\s()]+', text)
    said = ' '.join({'OR': 'or', 'AND': 'and', '(': '(', ')': ')'}.get(w, str(w in ALLOWED)) for w in words)
    try:
        return bool(words) and eval(said)       # nothing but True, False, or, and, ( ) can be in it
    except SyntaxError:
        return False


def libraries(target):
    def cargo(*words):
        return subprocess.run(['cargo', *words, '--locked'], cwd=NET, check=True, stdout=subprocess.PIPE, text=True).stdout
    # metadata alone would add what only the other programs in net/ ask of the same libraries.
    used = set(re.findall(r'^(\S+) v(\S+)', cargo('tree', '-p', 'evil-net', '-e', 'normal', '--target', target, '--prefix', 'none', '--format', '{p}'), re.M))
    told = json.loads(cargo('metadata', '--format-version', '1', '--filter-platform', target))
    found = [p for p in told['packages'] if (p['name'], p['version']) in used]
    if len(found) < len(used):
        sys.exit('not all of the libraries are known')
    return sorted((p for p in found if p['source']), key=lambda p: (p['name'], p['version']))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('file')
    ap.add_argument('--target', default='x86_64-unknown-linux-musl')
    a = ap.parse_args()
    texts, listed, bad = {}, [], []
    for p in libraries(a.target):
        name, folder = f'{p["name"]} {p["version"]}', os.path.dirname(p['manifest_path'])
        if not allowed(p['license'] or ''):
            bad.append(f'{name}: {p["license"]}')
        numbers = []
        for file in sorted(os.listdir(folder)):
            path = os.path.join(folder, file)
            if file.lower().startswith(FILES) and os.path.isfile(path):
                with open(path, encoding='utf-8', errors='replace') as f:
                    text = f.read().replace('\r\n', '\n').strip('\n')
                numbers.append(texts.setdefault(text, len(texts) + 1))
        who = ', '.join(re.sub(r' *<[^>]*>', '', w) for w in p['authors'])
        listed.append(f'{name}, {p["repository"] or p["homepage"] or "https://crates.io/crates/" + p["name"]}: {p["license"]}\n'
                      + (f'  by {who}\n' if who else '') + ('  texts ' + ', '.join(map(str, numbers)) if numbers else '  has only the name of its licence with it'))
    if bad:
        sys.exit('not looked at yet, see ALLOWED:\n' + '\n'.join(bad))
    whole = [t for t in texts if 'Apache License' in t and 'TERMS AND CONDITIONS' in t], [t for t in texts if 'Permission is hereby granted, free of charge' in t]
    if not listed or not all(whole):
        sys.exit('there is nothing to say, or the texts of the usual licences are missing')
    with open(a.file, 'w', encoding='utf-8') as f:
        f.write('evil-net has these libraries in it. Their licences ask for these notices to go along with it.\n'
                f'Where only the name of a licence is given, its words are in text {texts[whole[1][0]]} (MIT) and {texts[whole[0][0]]} (Apache-2.0).\n\n'
                + ALWAYS + '\n' + '\n'.join(listed) + '\n')
        for text, number in texts.items():
            f.write(f'\n\n======== text {number} ========\n\n{text}\n')
    print(f'{len(listed)} libraries, {len(texts)} texts')


if __name__ == '__main__':
    main()
