"""Standalone mode disc. Set JANUS_ROOT. Pass --test for controller captures and region checks."""
import argparse
import json
import struct
import subprocess
from pathlib import Path

from disc import build, mednafen, tools


def capture(folder):
    # Saturn pad one, active low. Each capture accepts only events before its end.
    events = []
    for i, button in enumerate([32, 8, 4, 1, 32, 4, 128, 128, 128, 1]):
        for delay, value in ((0, 255 - button), (12, 255)):
            events.append(dict(frame=970 + i * 40 + delay, set=dict(peripheral1='pad', pad1a=value)))
    for name, end in [('menu', 950), ('sky', 1040), ('flat', 1080), ('museum', 1320), ('back', 1360)]:
        route = folder / (name + '.json')
        route.write_text(json.dumps([e for e in events if e['frame'] < end]))
        options = ['--input', route] if end > 970 else []
        subprocess.run(['chevoz_headless', folder / 'showcase.cue', str(end),
                        Path.home() / '.mednafen/firmware/sega_101.bin', '--cart', 'none',
                        '--png', folder / (name + '.png'), *options], check=True, env=tools()[1])
    if (folder / 'sky.png').read_bytes() == (folder / 'flat.png').read_bytes():
        raise ValueError('Expected the gradient and flat captures to differ')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--test', action='store_true')
    args = parser.parse_args()
    folder = build('showcase', 'any')
    if args.test:
        capture(folder)
        for region in ('ntsc', 'pal'):
            data = mednafen(build('showcase', region), 'showcase', region, '>5I', 20)
            magic, ticks, mode, screen, page = struct.unpack('>5I', data)
            if magic != 0x534B5931 or ticks == 0 or (mode, screen, page) != (0, 0, 0):
                raise ValueError((region, data))
            print(region, ticks, 'menu updates')
