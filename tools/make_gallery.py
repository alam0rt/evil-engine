#!/usr/bin/env python3
"""Makes the page that shows Klassic and everything on beside each other, https://alam0rt.github.io/evil-engine/

    SKULLMONKEYS_BLB=GAME.BLB tools/make_gallery.py build/skullmonkeys            everything, into build/gallery
    ... --scene castle --scene garden       only these again; the rest of build/gallery stays
    ... --page                              only the page and the animation, from the pictures that are there
    ... --publish                           then puts build/gallery on the branch gh-pages, which is what GitHub shows

What there is to see is in tools/gallery/scenes.json, the page is tools/gallery/index.html.

Each scene is played twice with the same buttons: in Klassic, 4:3, and with every effect in a wide window. It is the same game:
where Klaymen is in each step has to be the same, or it stops. For that, what changes how he moves or how the camera
follows him is off in both. Nothing is shown at half its size: a pixel of the game is 4x4 in both.

For each scene: NAME-klassic.webp and NAME-all.webp, one moment; NAME.mp4, both films one above the other, so that they
cannot get out of step. And swipe.gif, from the scenes with a "gif" in them. Needs ffmpeg with libx264 and libwebp; without it in the PATH, nix gets it.
"""
import argparse
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HERE = f'{ROOT}/tools/gallery'
SCALE, W, H, RATE = 4, 480, 240, 50             # W: what of the level is seen; Klassic has 320 of them
SAME = {'PORT_VIEW': str(W), 'PORT_CAMERA': '0', 'PORT_FEEL': '0', 'PORT_SEED': '1'}
LOOKS = {'klassic': {'PORT_CLASSIC': '1'},
         'all': {'PORT_LAKE': '1023', 'PORT_CLEAN': '31', 'PORT_WATER': '3', 'PORT_VAPOUR': '1', 'PORT_DETAIL': '0', 'PORT_LIGHT': '2'}}
GIF_W, GIF_RATE = 800, 12


def ffmpeg(*args, **more):
    return subprocess.run([FFMPEG, '-hide_banner', '-loglevel', 'error', '-y', *map(str, args)], stdin=subprocess.DEVNULL, check=True, **more)


def find_ffmpeg():
    found = shutil.which('ffmpeg')
    if found or not shutil.which('nix'):
        return found or sys.exit('ffmpeg is missing')
    done = subprocess.run(['nix', 'build', '--no-link', '--print-out-paths', 'nixpkgs#ffmpeg-headless^bin'], capture_output=True, text=True)
    return f'{done.stdout.split()[0]}/bin/ffmpeg' if done.returncode == 0 else sys.exit(done.stderr)


def film(port, scene, look, folder):
    """folder/LOOK.mkv has the steps of the scene, each as it is; gives back where Klaymen and the camera are in them"""
    os.makedirs(folder, exist_ok=True)
    with open(f'{folder}/ini', 'w') as f:
        f.write(f'window_scale = {SCALE}\nfire_smoke = 1\n')
    fifo, first, last = f'{folder}/pictures', scene['from'], scene['to']
    os.mkfifo(fifo)
    env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
    env.update(SAME, **LOOKS[look], SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1', PORT_FAST='1', PORT_LEVEL=str(scene['level']),
               PORT_STAGE=str(scene['part']), PORT_MAX_FRAMES=str(last + 3), PORT_TRACE_PLAYER='1', PORT_CONFIG=f'{folder}/ini', HOME=folder,
               XDG_DATA_HOME=folder, XDG_CONFIG_HOME=folder, PORT_CAPTURE=fifo, PORT_CAPTURE_EVERY='1')
    if 'start' in scene:
        env['PORT_START_AT'] = str(scene['start'])
    if scene.get('buttons'):
        env['PORT_AUTOINPUT'] = scene['buttons']
    code = subprocess.Popen([FFMPEG, '-loglevel', 'error', '-y', '-f', 'image2pipe', '-c:v', 'ppm', '-framerate', str(RATE), '-i', fifo,
                             '-vf', f'trim=start_frame={first},setpts=PTS-STARTPTS', '-c:v', 'libx264rgb', '-qp', '0', '-preset', 'ultrafast',
                             '-threads', '3', f'{folder}/{look}.mkv'], stdin=subprocess.DEVNULL)
    # ffmpeg has to read all of them: once it stops, the program waits for ever. The last few are cut off afterwards.
    hold = os.open(fifo, os.O_WRONLY)               # until all pictures are in, for each is a file of its own
    done = subprocess.run([port], env=env, cwd=folder, stdin=subprocess.DEVNULL, capture_output=True, text=True, errors='replace', timeout=600)
    os.close(hold)
    said = done.stdout + done.stderr
    if code.wait() or done.returncode:
        sys.exit(f'{scene["name"]}, {look}: the program ended with {done.returncode}, ffmpeg with {code.returncode}\n{said[-900:]}')
    way, at = [], None
    for line in said.splitlines():
        if m := re.search(r'plr f=\d+ x=(-?\d+) y=(-?\d+).* cam=(-?\d+),(-?\d+)', line):
            at = tuple(map(int, m.groups()))
        elif 'captured frame' in line:
            way.append(at)
    return way[first:last]


def scene_make(port, scene, out):
    name = scene['name']
    with tempfile.TemporaryDirectory(dir=out, prefix='.work-') as folder:
        with ThreadPoolExecutor(2) as pool:
            ways = list(pool.map(lambda look: film(port, scene, look, f'{folder}/{look}'), LOOKS))
        differ = [i for i, (a, b) in enumerate(zip(*ways)) if a is None or b is None or a[:2] != b[:2]]
        steps = scene['to'] - scene['from']
        if differ or {len(w) for w in ways} != {steps}:
            sys.exit(f'{name}: not the same game, from step {scene["from"] + (differ or [0])[0]}: {[w[(differ or [0])[0]:][:3] for w in ways]}')
        # At the end of a level the wide camera stops earlier, and then nothing is where it is in the other picture: start further in.
        if any(a[2:] != b[2:] for a, b in zip(*ways)):
            sys.exit(f'{name}: the cameras differ, {ways[0][0][2:]} and {ways[1][0][2:]}. Give it another "start"')
        films = [f'{folder}/{look}/{look}.mkv' for look in LOOKS]
        for look, path in zip(LOOKS, films):
            ffmpeg('-ss', (scene['still'] - scene['from']) / RATE, '-i', path, '-frames:v', 1, '-c:v', 'libwebp', '-quality', 90, f'{out}/{name}-{look}.webp')
        ffmpeg('-i', films[0], '-i', films[1], '-filter_complex', '[0][1]vstack,format=yuv420p', '-c:v', 'libx264', '-preset', 'slow', '-crf', 22,
               '-g', RATE, '-frames:v', steps, '-movflags', '+faststart', f'{out}/{name}.mp4')
    return f'{name}: {steps} steps, the same in both; {os.path.getsize(f"{out}/{name}.mp4") / 1e6:.1f} MB'


def gif_make(scenes, out):
    """The line goes from right to left, waits, and the next scene comes. In two goes: which colours, and the pictures."""
    shown = sorted((s for s in scenes if 'gif' in s), key=lambda s: s['gif'])
    seconds, w, h = 3.6, GIF_W, GIF_W * H // W
    parts, joined = [], ''
    for i, s in enumerate(shown):
        parts += ['-t', str(seconds), '-i', f'{out}/{s["name"]}.mp4']
        line = f'(W*(1-0.5*(1-cos(PI*clip((T-0.5)/2.0,0,1)))))'
        joined += (f'[{i}]fps={GIF_RATE},setpts=PTS-STARTPTS,split[a{i}][b{i}];[a{i}]crop=iw:ih/2:0:0,scale={w}:{h}:flags=area[k{i}];'
                   f'[b{i}]crop=iw:ih/2:0:ih/2,scale={w}:{h}:flags=area[e{i}];'
                   f"[k{i}][e{i}]blend=all_expr='if(lt(abs(X-{line}),1.5),255,if(lt(X,{line}),A,B))',format=rgb24[s{i}];")
    # blend works on what the pictures have in them, so it has to be red, green and blue
    joined = joined.replace('flags=area[', 'flags=area,format=gbrp[')
    joined += ''.join(f'[s{i}]' for i in range(len(shown))) + f'concat=n={len(shown)}:v=1[all];'
    joined += '[all]split[p][q];[p]palettegen=max_colors=256:stats_mode=full[c];[q][c]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle'
    ffmpeg(*parts, '-filter_complex', joined, '-loop', 0, f'{out}/swipe.gif')
    return f'swipe.gif: {len(shown)} scenes, {os.path.getsize(f"{out}/swipe.gif") / 1e6:.1f} MB'


def page_make(scenes, out):
    for s in scenes:
        for file in (f'{s["name"]}-klassic.webp', f'{s["name"]}-all.webp', f'{s["name"]}.mp4'):
            if not os.path.exists(f'{out}/{file}'):
                sys.exit(f'{out}/{file} is missing: run it for that scene')
    with open(f'{HERE}/index.html') as f:
        page = f.read()
    shown = [{k: s[k] for k in ('name', 'title', 'line', 'how')} for s in scenes]
    data = json.dumps(shown, ensure_ascii=False).replace('<', '\\u003c')
    if page.count('/*SCENES*/[]') != 1:
        sys.exit('index.html has no place for the scenes')
    with open(f'{out}/index.html', 'w') as f:
        f.write(page.replace('/*SCENES*/[]', data))
    shutil.copyfile(f'{HERE}/smbosses.gif', f'{out}/smbosses.gif')
    open(f'{out}/.nojekyll', 'w').close()


def publish(scenes, out):
    """One commit without a past: old films would stay in the repository for ever."""
    files = ['index.html', 'smbosses.gif', '.nojekyll', 'swipe.gif'] + [f'{s["name"]}{e}' for s in scenes for e in ('-klassic.webp', '-all.webp', '.mp4')]
    git = lambda *a, **k: subprocess.run(['git', *a], cwd=ROOT, check=True, capture_output=True, text=True, **k).stdout.strip()
    remote = git('ls-remote', 'origin', 'refs/heads/gh-pages').split()
    with tempfile.TemporaryDirectory() as folder:
        env = {**os.environ, 'GIT_INDEX_FILE': f'{folder}/index'}
        for file in files:
            blob = git('hash-object', '-w', f'{out}/{file}')
            git('update-index', '--add', '--cacheinfo', f'100644,{blob},{file}', env=env)
        commit = git('commit-tree', git('write-tree', env=env), '-m', f'Gallery, made by tools/make_gallery.py at {git("rev-parse", "--short", "HEAD")}')
    # Only over what was there a moment ago.
    git('push', f'--force-with-lease=refs/heads/gh-pages:{remote[0] if remote else ""}', 'origin', f'{commit}:refs/heads/gh-pages')
    return f'gh-pages is {commit[:7]}, {sum(os.path.getsize(f"{out}/{f}") for f in files) / 1e6:.0f} MB'


def main():
    global FFMPEG
    with open(f'{HERE}/scenes.json') as f:
        scenes = json.load(f)
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument('port', nargs='?', help='the program; not needed with --page')
    p.add_argument('--out', default=f'{ROOT}/build/gallery')
    p.add_argument('--scene', action='append', choices=[s['name'] for s in scenes])
    p.add_argument('--page', action='store_true')
    p.add_argument('--no-gif', action='store_true')
    p.add_argument('--publish', action='store_true')
    p.add_argument('--jobs', type=int, default=2, help='scenes at once, each plays the game twice')
    args = p.parse_args()
    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    FFMPEG = find_ffmpeg()
    if not args.page:
        if not args.port or 'SKULLMONKEYS_BLB' not in os.environ:
            sys.exit('which program? And SKULLMONKEYS_BLB has to say where the game is')
        port = os.path.abspath(args.port)
        with ThreadPoolExecutor(args.jobs) as pool:
            for line in pool.map(lambda s: scene_make(port, s, out), [s for s in scenes if not args.scene or s['name'] in args.scene]):
                print(line, flush=True)
    page_make(scenes, out)
    if not args.no_gif:
        print(gif_make(scenes, out), flush=True)
    print(f'{out}/index.html')
    if args.publish:
        print(publish(scenes, out))


if __name__ == '__main__':
    main()
