"""Build and run saturn/bench for NTSC and PAL. --chevoz skips the Mednafen windows."""
import os
import struct
import subprocess
import sys
from pathlib import Path
from check_state import high_ram, symbol
from mednafen import run

KINDS = ['VDP1 sprites', 'VDP1 sprites + 2.5x zoom', 'VDP1 sprites + zoom + 45 deg', 'VDP1 168 flat quads',
         'SH-2 sprites', 'SH-2 2.5x zoom', 'SH-2 zoom + 45 deg', 'SH-2 168 flat quads',
         'SH-2 copy 320x224 to VDP2', 'SH-2 line scroll, 2 planes']
FORMAT = '>3I%dI' % len(KINDS)

def parse(data):
    magic, pal, done, *us = struct.unpack(FORMAT, data[:struct.calcsize(FORMAT)])
    if magic != 0x4B434245 or not done:
        raise ValueError('benchmark did not finish a pass')
    return pal, us

def main():
    janus = Path(os.environ['JANUS_ROOT'])
    env = dict(os.environ, PATH=f'{janus}/bin:' + os.environ['PATH'])
    firmware = Path.home()/'.mednafen/firmware'
    table = []
    for name, area, bios in (('ntsc', 'JTU', 'sega_101.bin'), ('pal', 'E', 'mpr-17933.bin')):
        out = Path('build/bench-' + name)
        subprocess.run(['cmake', '-S', 'saturn/bench', '-B', out, '-G', 'Ninja', '-DCMAKE_BUILD_TYPE=Release', '-Wno-dev', f'-DAREAS={area}',
                        '--toolchain', janus/'share/janus/cmake/sh2eb-elf.cmake'], env=env, check=True, stdout=subprocess.DEVNULL)
        subprocess.run(['cmake', '--build', out], env=env, check=True, stdout=subprocess.DEVNULL)
        with (out/'symbols.txt').open('w') as f:
            subprocess.run(['sh2eb-elf-nm', out/'bench.elf'], env=env, check=True, stdout=f)
        # chevoz_headless 0.1.0 ran every disc name and area code tried as NTSC, so PAL is Mednafen only.
        if name == 'ntsc':
            with (out/'chevoz.log').open('w') as f:
                subprocess.run(['chevoz_headless', out/'bench.cue', '1500', firmware/bios, '--cart', 'none', '--dump', out/'dump'],
                               env=env, check=True, stdout=f, stderr=f)
            table.append((f'Chevoz {name}', parse((out/'dump/vdp2-vram.bin').read_bytes()[0x7F000:])))
        if '--chevoz' not in sys.argv:
            region = ['-ss.region_autodetect', '0', '-ss.region_default', 'eu' if name == 'pal' else 'jp']
            ram = high_ram(run(str(out/'bench.cue'), options=region))
            at = symbol('result', out/'symbols.txt')
            words = struct.unpack_from('<%dH' % (struct.calcsize(FORMAT)//2), ram, at)
            table.append((f'Mednafen {name}', parse(struct.pack('>%dH' % len(words), *words))))
    for name, (pal, _) in table:
        if pal != name.endswith('pal'):
            raise SystemExit(f'{name}: wrong TV standard')
    print('Worst microseconds of 4 runs |', ' | '.join(n for n, _ in table))
    for i, kind in enumerate(KINDS):
        print(kind, '|', ' | '.join(str(us[i]) for _, (_, us) in table))

if __name__ == '__main__':
    main()
