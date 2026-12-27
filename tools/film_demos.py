#!/usr/bin/env python3
"""Films the demos of the original game: those the menu plays when nobody touches it.

    SKULLMONKEYS_BLB=GAME.BLB SKULLMONKEYS_DISC=IMAGE tools/film_demos.py build/skullmonkeys OUT [--look all|psx] [--jobs 2]

all  every effect, the wide picture and smooth motion, 100 pictures a second. It is still the same game: that is checked.
psx  Klassic: what the console shows, 320x256 in its own colours, each pixel made four times as large, 50 pictures a second.

Each step of the game gets its pictures and its own part of the sound, so it does not matter how fast this goes.
Needs ffmpeg with libx264.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

DEMOS = {2: 'science-center', 3: 'monkey-shrines', 6: 'hard-boiler', 8: 'hot-dogs', 10: 'elevated-structure',
         11: 'death-garden', 12: 'ynt-mines', 13: 'ynt-weeds'}
LOOKS = {
    'all': (100, {'PORT_DEMO': '2', 'PORT_VIEW': '568', 'PORT_SMOOTH': '2', 'PORT_LAKE': '247', 'PORT_CLEAN': '31', 'PORT_WATER': '3',
                  'PORT_VAPOUR': '1', 'PORT_SOUND': '11'}),
    'psx': (50, {'PORT_DEMO': '1', 'PORT_VIEW': '320', 'PORT_CLASSIC': '1', 'PORT_EXACT': '1'}),
}
SCALE = 4


def play(port, level, look, folder, steps, more):
    """[(x, y) of Klaymen in each step of the demo], and all that the program said"""
    with open(f'{folder}/ini', 'w') as f:
        f.write(f'window_scale = {SCALE if look == 'all' else 1}\nfire_smoke = 1\n')
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(LOOKS[look][1], SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL=str(level), PORT_STAGE='1',
               PORT_MAX_FRAMES=str(steps), PORT_TRACE_PLAYER='1', PORT_CONFIG=f'{folder}/ini', HOME=folder, XDG_DATA_HOME=folder,
               XDG_CONFIG_HOME=folder, **more)
    done = subprocess.run([port], env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, errors='replace', timeout=900)
    if done.returncode:
        raise SystemExit(f'level {level}: the program ended with {done.returncode}\n{done.stdout[-600:]}{done.stderr[-600:]}')
    said = (done.stdout + done.stderr).split('order: level MENU')[0]        # there it goes back to
    return [m.groups() for m in re.finditer(r'plr f=\d+ x=(-?\d+) y=(-?\d+)', said)], said


def film(port, level, look, out, ffmpeg):
    with tempfile.TemporaryDirectory() as folder:
        way, _ = play(port, level, 'psx', folder, 6000, {})
        steps, rate = len(way), LOOKS[look][0]
        fifo, sound, path = f'{folder}/pictures', f'{folder}/sound.wav', f'{out}/{look}-{level:02}-{DEMOS[level]}.mp4'
        os.mkfifo(fifo)
        code = subprocess.Popen([ffmpeg, '-loglevel', 'error', '-y', '-f', 'image2pipe', '-c:v', 'ppm', '-framerate', str(rate), '-i', fifo,
                                 '-vf', f'scale=iw*{1 if look == "all" else SCALE}:-1:flags=neighbor',
                                 '-c:v', 'libx264', '-preset', 'veryfast', '-crf', '17', '-pix_fmt', 'yuv420p', '-threads', '3', f'{folder}/film.mp4'],
                                stdin=subprocess.DEVNULL)
        hold = os.open(fifo, os.O_WRONLY)               # until all pictures are in, for each is a file of its own
        shown, said = play(port, level, look, folder, steps, {'PORT_CAPTURE': fifo, 'PORT_CAPTURE_EVERY': '1', 'PORT_AUDIO_DUMP': sound})
        os.close(hold)
        if code.wait():
            raise SystemExit('ffmpeg failed')
        if shown != way[:len(shown)] or len(shown) < steps - 2:
            raise SystemExit(f'level {level}: it is not the same game')
        pictures = said.count('gpu: captured frame')
        subprocess.run([ffmpeg, '-loglevel', 'error', '-y', '-i', f'{folder}/film.mp4', '-i', sound, '-c:v', 'copy', '-c:a', 'aac', '-b:a', '192k',
                        '-movflags', '+faststart', path], stdin=subprocess.DEVNULL, check=True)
    return f'{os.path.basename(path)}: {steps} steps, {pictures} pictures, {pictures / rate:.1f} s of film for {steps / 50:.1f} s, {os.path.getsize(path) >> 20} MB'


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port')
    p.add_argument('out')
    p.add_argument('--look', choices=LOOKS, action='append')
    p.add_argument('--level', type=int, choices=DEMOS, action='append')
    p.add_argument('--jobs', type=int, default=2)
    p.add_argument('--ffmpeg', default='ffmpeg')
    args = p.parse_args()
    os.makedirs(args.out, exist_ok=True)
    out = os.path.abspath(args.out)
    with ThreadPoolExecutor(args.jobs) as pool:
        for line in pool.map(lambda a: film(os.path.abspath(args.port), a[1], a[0], out, args.ffmpeg),
                             [(look, level) for look in args.look or LOOKS for level in args.level or DEMOS]):
            print(line, flush=True)


if __name__ == '__main__':
    main()
