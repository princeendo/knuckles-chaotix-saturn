"""Check the decoded state and the portable stage code against MAME, a second 32X emulator. Private output goes to build/mame-*.

Usage: mame.py, or mame.py tour [name ...] for recordings of tools/tours.py. Needs MAME, the 32X BIOS files in local/mame/32x as 32x_[gms]_bios.bin, and tools/stage.py --host run before it.
"""
import os
import struct
import subprocess
import sys
from pathlib import Path
from scene import swap

# Recording, last frame, passes of solo play to compare
RUNS = [('route', 2520, 1027), ('encounter', 7600, 900), ('moves', 3000, 1500), ('climb', 3000, 1500), ('wall', 3000, 1500)]
PASS = 65540

def record(name, end, route=None, first=1300, poke=(), cart='local/ju.32x'):
    d = Path(f'build/mame-{name}')
    d.mkdir(exist_ok=True)
    here = Path.cwd()
    # MAME 0.289's default resampler crashes when the game changes its sample rate. Type 1 does not.
    (d/'cfg').mkdir(exist_ok=True)
    (d/'cfg/default.cfg').write_text('<?xml version="1.0"?><mameconfig version="10"><system name="default"><mixer>'
                                     '<resampler type="1" hq_latency="0.005" hq_length="400" hq_phases="200" /></mixer></system></mameconfig>')
    with (d/'run.log').open('w') as log:
        subprocess.run(['mame', '32x', '-rompath', here/'local/mame', '-cart', here/cart, '-video', 'none', '-sound', 'none', '-nothrottle',
                        '-skip_gameinfo', '-cfg_directory', 'cfg', '-nvram_directory', 'nv', '-homepath', '.', '-autoboot_delay', '0',
                        '-autoboot_script', here/'tools/mame.lua'], cwd=d, check=True, stdout=log, stderr=log,
                       env=dict(os.environ, ROUTE=str(here/(route or f'tests/{name}.txt')), FROM=str(first), POKE=' '.join(poke), TO=str(end), SHIFT='0'))
    for part in ('mid', 'ram'):
        raw = (d/f'{part}.raw').read_bytes()
        (d/f'{part}.bin').write_bytes(b''.join(raw[i:i + 4] + swap(raw[i + 4:i + PASS]) for i in range(0, len(raw), PASS)))
        (d/f'{part}.raw').unlink()
    return raw

def tour(names):
    """The translated code must also equal the memory of MAME. The recordings are the same, the frames are not."""
    from tours import check, tours
    rom = bytearray(Path('local/ju.32x').read_bytes())
    known, cart, total = tours(bytes(rom)), Path('build/mode.32x'), {}
    assert rom[0x3278:0x327E] == bytes.fromhex('4ef900883712')
    rom[0x327A:0x327E] = (0x884C26).to_bytes(4, 'big')          # the title leads into the stage, as in tools/trace.sh
    rom[0x18E:0x190] = (sum(rom[512::2]) * 256 + sum(rom[513::2]) & 0xFFFF).to_bytes(2, 'big')     # checked at the start with real BIOS files
    cart.write_bytes(rom)
    for name in names or known:
        route, first, end, poke = known[name]()
        record(name, end, route, first, poke, cart)
        for half, passes, exact, missing in check(f'mame-{name}'):
            t = total.setdefault(half, [0, 0])
            t[0] += passes
            t[1] += exact
            print(f'{name} {half}: {exact} of {passes} exact, {missing} missing', flush=True)
    print('total', *(f'{h}: {e} of {p} exact' for h, (p, e) in total.items()), sep='\n')
    return any(p != e for p, e in total.values())


def main():
    if sys.argv[1:2] == ['tour']: sys.exit(tour(sys.argv[2:]))
    subprocess.run(['cc', '-O2', '-Wall', '-Wextra', 'tools/motion.c', 'saturn/slice/motion.c', 'saturn/slice/snapshot.c', 'saturn/common/pack.c',
                    '-o', 'build/motion-check'], check=True)
    word = lambda r, a: struct.unpack_from('>H', r, a & 0xFFFF)[0]
    bad = 0
    for name, end, count in RUNS:
        raw = record(name, end)
        passes = [raw[i + 4:i + PASS] for i in range(0, len(raw), PASS)]
        # Play starts when the title card has put Knuckles in place.
        first = next(i for i, r in enumerate(passes) if word(r, word(r, 0xE034) + 8) == 184 and word(r, 0xDFDE) == 0x58)
        count = min(count, len(passes) - first - 1)
        bad += subprocess.run(['build/stage-check', 'build/stage', f'build/mame-{name}', str(first), str(count)]).returncode != 0
    # Movement of both players, with partner and tether, from pass to pass
    folders = [f'build/mame-{name}' for name, *_ in RUNS if name != 'climb']     # it pauses, which tools/motion.c does not know
    bad += subprocess.run(['build/motion-check', 'build/tables-ju.bin', *folders]).returncode != 0
    if bad: raise SystemExit(f'{bad} recordings differ')

if __name__ == '__main__':
    main()
