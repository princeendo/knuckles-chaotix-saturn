"""Check the optional comparison disc's timed playback in Chevoz NTSC."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess

from comparison import VIEWS, png, tools


def capture(case):
    name, end, buttons = case
    dest = Path('build/comparison-any')
    base = dest / ('fade-' + name)
    route = []
    for frame, button in [(970, 2), (1010, 2), *buttons]:
        for offset, value in ((0, 255-button), (12, 255)):
            route.append(dict(frame=frame+offset, set=dict(peripheral1='pad', pad1a=value)))
    base.with_suffix('.json').write_text(json.dumps(route))
    subprocess.run(['chevoz_headless', dest/'comparison.cue', str(end),
                    Path.home()/'.mednafen/firmware/sega_101.bin', '--cart', 'none',
                    '--input', base.with_suffix('.json'), '--png', base.with_suffix('.png'),
                    '--vdp2-reads', base.with_suffix('.txt')], check=True, env=tools()[1],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if any(int(line.split()[0]) > 960 for line in base.with_suffix('.txt').read_text().splitlines()):
        raise ValueError('Missed video reads during ' + name)
    print('Captured', name, flush=True)
    return name, png(base.with_suffix('.png'))


def midpoint(actual, start, finish):
    # Allow a few fields for input, display sync and rounding to five bits.
    for row, first, last in zip(actual, start, finish):
        for pixel, a, b in zip(row, first, last):
            if a == b and pixel != a:
                raise ValueError('Static artwork changed')
            if any(abs(2*z-x-y) > 24 for x, y, z in zip(a, b, pixel)):
                raise ValueError('Unexpected midpoint')


if __name__ == '__main__':
    cases = [('first', 1195, []), ('sunset', 1430, []), ('second', 1675, []),
             ('night', 1900, []), ('pause', 1210, [(1140, 2)]),
             ('held', 1350, [(1140, 2)]), ('resume', 1620, [(1140, 2), (1320, 2)]),
             ('manual', 1230, [(1180, 128)])]
    with ThreadPoolExecutor(3) as pool:
        shots = dict(pool.map(capture, cases))
    day, dusk, night = [png(Path('local/studies') / f'botanic-1-{s}.png') for s in VIEWS]
    midpoint(shots['first'], day, dusk)
    midpoint(shots['second'], dusk, night)
    assert shots['sunset'] == shots['resume'] == shots['manual'] == dusk
    assert shots['night'] == night
    assert shots['pause'] == shots['held'] and shots['pause'] not in (day, dusk, night)
    print('Timed playback, pause, resume and manual override passed')
