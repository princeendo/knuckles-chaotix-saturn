"""Build a private Saturn comparison from three existing Chevoz captures."""
import argparse
import json
from pathlib import Path
import struct
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

from disc import build, mednafen, tools
from scene import png

VIEWS = ('stock', 'dusk', 'night')


def prepare(root, target):
    pictures = [png(root / f'botanic-1-{view}.png') for view in VIEWS]
    for image in pictures:
        if len(image) != 224 or any(len(row) != 320 for row in image):
            raise ValueError('Expected three 320 by 224 captures')
    # A single tile stream, indexed by the triple of colors at each position.
    indices, data = {}, []
    for y in range(0, 224, 8):
        for x in range(0, 320, 8):
            for v in range(y, y + 8):
                for u in range(x, x + 8):
                    colors = tuple(image[v][u] for image in pictures)
                    data.append(indices.setdefault(colors, len(indices) + 1))
    if len(indices) > 255:
        raise ValueError('Too many color combinations for an indexed plane')
    target.mkdir(parents=True, exist_ok=True)
    with (target / 'comparison.h').open('w') as out:
        out.write('static const uint16_t tiles[] = {\n')
        for i in range(0, len(data), 16):
            out.write(','.join(str(data[j] * 256 + data[j+1]) for j in range(i, i+16, 2)) + ',\n')
        out.write('};\nstatic const uint16_t palettes[3][%d] = {\n' % len(indices))
        for view in range(3):
            words = []
            for triple in indices:
                r, g, b = triple[view]
                if (r | g | b) & 7:
                    raise ValueError('Expected RGB555 Chevoz channels')
                words.append((r >> 3) | (g >> 3) << 5 | (b >> 3) << 10)
            out.write('{' + ','.join(map(str, words)) + '},\n')
        out.write('};\n')
    return pictures


def verify(folder, pictures):
    events = []
    # C, right, A, right, left, B. Capture every step after release.
    for i, (key, view) in enumerate([(0, None), (2, 0), (128, 1), (4, 2),
                                     (128, 0), (64, 2), (1, None)]):
        start = 970 + i * 40
        if key:
            for delay, value in ((0, 255 - key), (12, 255)):
                events.append(dict(frame=start+delay, set=dict(peripheral1='pad', pad1a=value)))
        route = folder / f'pad-{i}.json'
        route.write_text(json.dumps(events))
        shot = folder / f'step-{i}.png'
        subprocess.run(['chevoz_headless', folder / 'comparison.cue', str(start+35),
                        Path.home()/'.mednafen/firmware/sega_101.bin', '--cart', 'none',
                        '--png', shot, *(['--input', route] if events else [])],
                       env=tools()[1], check=True, stdout=subprocess.DEVNULL)
        if i == 0:
            menu = png(shot)
        expected = menu if view is None else pictures[view]
        if png(shot) != expected:
            raise ValueError(f'Unexpected screen at step {i}')
        print('matched', i, flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--test', action='store_true')
    args = parser.parse_args()
    media = Path('build/comparison-private')
    pictures = prepare(Path('local/studies'), media)
    folder = build('comparison', 'any', MEDIA=media)
    if args.test:
        verify(folder, pictures)
        for region in ('ntsc', 'pal'):
            d = build('comparison', region, MEDIA=media)
            magic, ticks, mode, screen, page = struct.unpack('>5I', mednafen(d, 'comparison', region, '>5I', 20))
            if magic != 0x534B5931 or not ticks or (mode, screen, page) != (0, 0, 0):
                raise ValueError(region)
            print(region, ticks, flush=True)
    with ZipFile('build/botanic-comparison.zip', 'w', ZIP_DEFLATED) as archive:
        for file in ('comparison.cue', 'comparison.iso'):
            archive.write(folder / file, file)
