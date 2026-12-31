#!/usr/bin/env python3
"""Local gallery previews from the PAL disc in PCSX-Redux. No publishing.

    python3 tools/psx_gallery.py LAB --disc IMAGE --scene soar

Capture only scenes with a console effect and a matching start. Each pair uses
the original game and the visual mods alone, with the same test level entry.
"""
import argparse
import json
import os
from pathlib import Path
import struct
import subprocess
import tempfile

import make_gallery as gallery
import psx_build as B
from check_psx import COUNTER, STATE

SCENES = {'soar': 'The shaded mist grid replaces the two scrolling strips of cloud.',
          'castle': 'A band of red mist moves across the floor.'}


def capture(args, lab, scene, folder, mods):
    moved = B.build(lab, mods, str(folder), scene['level'])
    start, end = scene['from'], scene['to']
    env = {**os.environ, 'PSX_AT': '', 'PSX_COUNTER': hex(moved.new(STATE) + COUNTER),
           'PSX_OUT': str(folder / 'positions'), 'PSX_SHOT': str(folder / 'frame'),
           'PSX_PICTURES': str(end + 800), 'PSX_FILM': f'{start}:{end}',
           'PSX_BUTTONS': '', 'PSX_POKE': '', 'PSX_SHOTS': '0'}
    with open(folder / 'log', 'w') as log:
        subprocess.run([args.emulator, '-no-ui', '-lua_stdout', '-stdout', '-fastboot', '-iso', args.disc,
                        '-loadexe', folder / 'game.exe', '-dofile', f'{B.ROOT}/tools/psx_run.lua', '-run'],
                       cwd=folder, env=env, stdout=log, stderr=log, check=True, timeout=120)
    positions = list(struct.iter_unpack('<Ihhhh', (folder / 'positions').read_bytes()))
    if [p[0] for p in positions] != list(range(start, end)):
        raise B.Fails(f'{scene["name"]}: missing or repeated steps')
    with open(folder / 'film', 'wb') as film:
        for step in range(start, end):
            frame = (folder / f'frame.{step}').read_bytes()
            if len(frame) != 320 * 256 * 2:
                raise B.Fails(f'expected PAL 320x256 at step {step}')
            film.write(frame)
    return positions


def make(args, lab, scene):
    if scene['part'] != 1 or scene.get('buttons') or 'start' in scene:
        raise B.Fails('this scene needs another starting point or input')
    name = scene['name']
    with tempfile.TemporaryDirectory(dir=args.out) as tmp:
        a, b = Path(tmp) / 'klassic', Path(tmp) / 'psx'
        stock = capture(args, lab, scene, a, [])
        modded = capture(args, lab, scene, b, B.M.resolve('psx', 'vapour'))
        for x, y in zip(stock, modded):
            if x != y:
                raise B.Fails(f'{name}: different player or camera positions {x} and {y}')
        inputs = []
        for folder in (a, b):
            source = ['-f', 'rawvideo', '-pixel_format', 'bgr555le', '-video_size', '320x256',
                      '-framerate', 50, '-i', folder / 'film']
            inputs += source
            gallery.ffmpeg(*source, '-vf', f"select=eq(n\\,{scene['still'] - scene['from']}),scale=960:768:flags=neighbor",
                           '-frames:v', 1, '-lossless', 1, args.out / f'{name}-{folder.name}.webp')
        if (args.out / f'{name}-klassic.webp').read_bytes() == (args.out / f'{name}-psx.webp').read_bytes():
            raise B.Fails(f'{name}: no visible effect')
        gallery.ffmpeg(*inputs, '-filter_complex', 'hstack,scale=1920:768:flags=neighbor,format=yuv420p',
                       '-c:v', 'libx264', '-crf', 16, '-movflags', '+faststart', args.out / f'{name}.mp4')
    print(f'{name}: {len(stock)} matching steps', flush=True)


def preview(out, scenes):
    page = """<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>PSX comparisons · Evil Engine</title>
<style>
body{font:17px/1.5 system-ui;background:#191719;color:#fff4de;margin:4vw auto;max-width:1120px;padding:0 16px}
h1,h2{line-height:1.1} h2{margin-top:2em}p{color:#d8cfc1}
div{display:grid;grid-template-columns:1fr 1fr;text-align:center}
a{color:#ffcd79}img,video{display:block;width:100%;margin:10px 0}
</style>
<h1>Evil Engine on PlayStation</h1>
<p>Local preview from PCSX-Redux · PAL · 50 Hz. Each clip pairs the same 250 steps.
Select a still to see it at full size.</p>"""
    for name, line in SCENES.items():
        if not (out / f'{name}.mp4').is_file():
            continue
        page += f'<h2>{scenes[name]["title"]}</h2><p>{line}</p><div>'
        for look, label in [('klassic', 'Klassic · stock PSX'), ('psx', 'PSX · Vapour')]:
            file = f'{name}-{look}.webp'
            page += f'<a href="{file}">{label}<img src="{file}" alt="{label}"></a>'
        page += f'</div><video controls muted loop playsinline preload="metadata" src="{name}.mp4"></video>'
    (out / 'index.html').write_text(page + '</html>')


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('lab')
    ap.add_argument('--disc', type=Path, required=True)
    ap.add_argument('--emulator', default='pcsx-redux')
    ap.add_argument('--scene', choices=SCENES, action='append')
    ap.add_argument('--out', type=Path, default=Path(B.ROOT) / 'build/psx-gallery')
    args = ap.parse_args()
    args.out = args.out.resolve()
    args.disc = args.disc.resolve(strict=True)
    args.out.mkdir(parents=True, exist_ok=True)
    gallery.FFMPEG = gallery.find_ffmpeg()
    lab = B.Lab(args.lab)
    scenes = {s['name']: s for s in json.loads(Path(gallery.HERE, 'scenes.json').read_text())}
    for name in args.scene or SCENES:
        make(args, lab, scenes[name])
        preview(args.out, scenes)


if __name__ == '__main__':
    main()
