"""Compare PSX Effects with the equivalent manual settings and check the player's path."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile


def play(port, level, stage, preset, extras, mist):
    with tempfile.TemporaryDirectory() as folder:
        ini = Path(folder, 'settings.ini')
        picture = Path(folder, 'frame.ppm')
        ini.write_text(f'window_scale = 2\npsx_effects = {preset}\nfire_smoke = {extras}\n')
        env = {k: v for k, v in os.environ.items() if not k.startswith('PORT_')}
        env.update(HOME=folder, XDG_DATA_HOME=folder, SDL_VIDEODRIVER='offscreen', PORT_NO_AUDIO='1',
                   PORT_FAST='1', PORT_CONFIG=str(ini), PORT_LEVEL=str(level), PORT_STAGE=str(stage),
                   PORT_AUTOINPUT='60-150:2000,100-115:40', PORT_MAX_FRAMES='160', PORT_TRACE_PLAYER='1',
                   PORT_CAPTURE=str(picture), PORT_CAPTURE_FRAME='120', PORT_VAPOUR=str(mist),
                   PORT_DETAIL='0' if extras else '1', PORT_LAKE=str(511 * extras), PORT_WATER=str(3 * extras),
                   PORT_CLEAN=str(31 * extras), PORT_FILTER=str(2 * extras))
        done = subprocess.run([port], env=env, stdin=subprocess.DEVNULL, capture_output=True, timeout=60)
        # Code addresses vary between processes.
        path = [line.split(b" tick=")[0] for line in (done.stdout + done.stderr).splitlines() if b'plr f=' in line]
        if done.returncode or not path or not picture.exists():
            raise RuntimeError((done.stdout + done.stderr)[-800:])
        return picture.read_bytes(), path


def check(port, level, stage):
    reduced, path = play(port, level, stage, 1, 1, 1)
    manual, reference = play(port, level, stage, 0, 0, 2 if level == 18 else 0)
    full, normal = play(port, level, stage, 0, 1, 1)
    if path != reference or path != normal:
        raise SystemExit(f'{level}-{stage} player path changed')
    if reduced != manual or reduced == full:
        raise SystemExit(f'{level}-{stage} unexpected picture with PSX Effects')
    if level == 18 and reduced == play(port, level, stage, 0, 0, 0)[0]:
        raise SystemExit('Soar Head lost the mist grid')
    print(f'{level}-{stage} PSX Effects picture and player path ok')


if __name__ == '__main__':
    for place in [(16, 5), (18, 1), (20, 1)]:
        check(sys.argv[1], *place)
