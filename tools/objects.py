"""Build saturn/objects: machine-made object code on the SH-2, timed from recorded states and checked against the host.

Needs JANUS_ROOT, `make captures`, build/m68c.seeds and build/hit from docs/porting.md. Everything it writes is private.
"""
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from disc import build, chevoz, mednafen
from scene import swap

STATES, RECORD = 4, 65540
FORMAT = '>4I' + '6I' * STATES
OUT = Path('build/objects')


def main():
    capture, first, step = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    OUT.mkdir(parents=True, exist_ok=True)
    rom = Path('local/ju.32x').read_bytes()
    hits = [l.split() for l in Path(f'build/hit/{capture}.txt').read_text().splitlines()]
    (OUT/'only').write_text(''.join(f'{a}\n' for k, a in hits if k == 'F'))
    subprocess.run(['uv', 'run', '-q', '--offline', '--no-project', '--with', 'capstone', '--python', '3.12', 'python', 'tools/m68c.py', 'local/ju.32x', OUT/'code.c',
                    *Path('build/m68c.seeds').read_text().split()], env=dict(os.environ, ONLY=str(OUT/'only')), check=True, stdout=subprocess.DEVNULL)
    if os.environ.get('HAND'):          # HAND=894788 takes saturn/objects/box.c in place of the machine-made routine
        with (OUT/'code.c').open('a') as f: f.write(f'#include "{Path("saturn/objects/box.c").resolve()}"\n')
    pages = sorted({int(a, 16) - 0x880000 >> 11 for k, a in hits if k == 'D'})
    with open(f'build/m-{capture}/mid.bin', 'rb') as f:
        states = []
        for n in range(STATES):
            f.seek((first + n * step) * RECORD)
            states.append(swap(f.read(RECORD)[4:]))
    (OUT/'states.bin').write_bytes(b''.join(states))
    (OUT/'pages.bin').write_bytes(b''.join(rom[p << 11 if p < 0x100 else (p << 11) + 0x180000:][:2048] for p in pages))
    table = '\n'.join(f'.long pages + {pages.index(p) * 2048}' if p in pages else '.long 0' for p in range(0x300))
    here = OUT.resolve()
    (OUT/'data.S').write_text(f'.section .rodata\n.align 4\n.global _states, _game_page, states, game_page\n_states:\nstates: .incbin "{here}/states.bin"\npages: .incbin "{here}/pages.bin"\n'
                              f'_game_page:\ngame_page:\n{table}\n')
    subprocess.run(['cc', '-O2', '-Itools', '-w', OUT/'code.c', 'tools/m68c_check.c', '-o', OUT/'check'], check=True)
    want = subprocess.run([OUT/'check', 'local/ju.32x', f'build/m-{capture}/mid.bin', f'build/m-{capture}/ram.bin', '0', str(first), str(step), str(STATES)],
                          capture_output=True, text=True).stdout.splitlines()
    want = [int(l.split()[1], 16) for l in want if l.startswith('crc ')]
    print(f'{len(hits)} marks, {len(pages)} pages of game data')
    for region in ('ntsc', 'pal'):
        d = build('objects', region, CODE=OUT/'code.c', DATA=OUT/'data.S')
        for name in (['Chevoz ntsc'] if region == 'ntsc' else []) + ([] if '--chevoz' in sys.argv else [f'Mednafen {region}']):
            data = chevoz(d, 'objects', 1500) if name.startswith('Chevoz') else mednafen(d, 'objects', region, FORMAT, 25)
            magic, pal, done, missing, *v = struct.unpack_from(FORMAT, data)
            if magic != 0x4B434F42 or not done or missing: raise SystemExit(f'{name}: failed, magic {magic:x} done {done} missing {missing:x}')
            runs = [v[6 * i:6 * i + 6] for i in range(STATES)]
            print(f'{name}: {sum(r[0] == w for r, w in zip(runs, want))}/{STATES} states equal the host, us per pass {[r[1] for r in runs]}, first list {[r[2] for r in runs]}, worst split {max(runs, key=lambda r: r[1])[2:]}')
            if len(want) != STATES or [r[0] for r in runs] != want: raise SystemExit('memory differs from the host')


if __name__ == '__main__':
    main()
