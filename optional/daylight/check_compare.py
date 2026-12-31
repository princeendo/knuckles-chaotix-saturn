"""Compare live switches with the three private standalone discs in Chevoz."""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import subprocess

lab = Path('build/daylight-compare')
versions = {'X': 'daylight', 'Y': 'daylight-both', 'Z': 'daylight-actors'}


def capture(case):
    key, reference = case
    folder = versions[key] if reference else lab.name
    name = key + ('-reference' if reference else '')
    inputs = [{'frame': 2130, 'set': {'peripheral1': 'pad', 'pad1a': 255}}]

    def tap(frame, mask):
        for at, value in ((frame, 255 ^ mask), (frame+8, 255)):
            inputs.append({'frame': at, 'set': {'pad1b': value}})

    for at in (2150, 2170, 2190):
        tap(at, 128)  # hold Night
    inputs.append({'frame': 2600, 'set': {'peripheral1': 'pad', 'pad1a': 127,
                                          'peripheral2': 'pad', 'pad2a': 191}})
    if not reference:
        for i, button in enumerate('XYZ'[:'XYZ'.index(key)+1]):
            tap(2640 + i*50, {'X': 64, 'Y': 32, 'Z': 16}[button])
    inputs.append({'frame': 2800, 'set': {'pad1a': 125}})
    pads = lab/f'{name}.json'
    pads.write_text(json.dumps(inputs))
    with (lab/f'{name}.log').open('w') as log:
        subprocess.run(['chevoz_headless', Path('build')/folder/'build/play-any/play.cue',
                        '2812', Path.home()/'.mednafen/firmware/sega_101.bin', '--cart', 'none',
                        '--input', pads, '--png', lab/f'{name}.png', '--dump', lab/name],
                       check=True, stdout=log, stderr=log)


if __name__ == '__main__':
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(capture, [(k, ref) for ref in (False, True) for k in versions]))
    seen = set()
    for key in versions:
        png = (lab/f'{key}.png').read_bytes()
        if png != (lab/f'{key}-reference.png').read_bytes():
            raise ValueError(f'{key} differs from the standalone disc')
        seen.add(png)
    if len(seen) != 3:
        raise ValueError('lighting versions did not yield distinct frames')
    print('X, Y and Z each matched a distinct standalone frame')
