#!/usr/bin/env python3
"""Compares how a stage loads, shows its title card and starts, in the translated main loop of the game and in the original.

Usage: python3 tools/starts.py [zone-and-act ...] [end] [demos]    e.g. 01 52; everything without arguments. Needs what tools/tours.py needs.
"end" compares the end of zone 0 act 1, its results and the start of the World Entrance after it. Made-up buttons play the act on the host up to
shortly before its end, and that memory is put into the original (needs build/act-01).
"demos" compares the five demos and the SEGA screens before them from power on, without a button pressed. The title between them is not compared.
Routines that are missing are added to build/m68c.seeds, the code is translated again, and the stage is tried once more.
Not compared: the first part of a title card, whose length depends on how fast the original loads."""
import os
import re
import subprocess
import sys

from cover import SEEDS, translate
from tours import RECORD, ROM, ROOT, entry, record
from scene import swap

CARD = 0x8B1CAC                 # the interrupt routine of the title card's second part


def recorded(zone, act):
    """The recording from the title card's second part on."""
    name = f'start-{zone}{act}'
    out = ROOT/'build'/name/'card.bin'
    if not out.exists():
        record(name, 'tests/start.txt', 300, 1100, entry(zone, act) + ['200-899:ffe039=10', '200-899:ffe03b=08'])
        data = (out.parent/'ram.bin').read_bytes()
        first = next(i for i in range(0, len(data), RECORD) if int.from_bytes(swap(data[i + 4:i + RECORD])[0xC032:0xC036], 'big') == CARD)
        out.write_bytes(data[first:])
        for f in ('ram.bin', 'mid.bin', 'video.bin'): (out.parent/f).unlink(missing_ok=True)
    return out


def ended():
    """Seed 0 reaches the end of the act at pass 4,422. The results begin after pass 4,250."""
    out, act = ROOT/'build/end-01/card.bin', ROOT/'build/act-01'
    if not out.exists():
        state, at = ROOT/'build/end.state', 1200
        subprocess.run(['build/m68c_check', ROM, act/'mid.bin', act/'ram.bin'], cwd=ROOT, env=dict(os.environ, FREE='0', ROAM='0,4250', SAVE=str(state)),
                       check=True, stdout=subprocess.DEVNULL)
        new, data = state.read_bytes(), (act/'ram.bin').read_bytes()
        old = next(swap(data[i + 4:i + RECORD]) for i in range(0, len(data), RECORD) if int.from_bytes(data[i:i + 4], 'little') == at - 1)
        keep = {0xFFD1, 0xC13C, 0xC13D, 0xC14C, 0xC14D}         # frame flag and pads
        poke = [f'{at}:ff{i:x}={new[i]:x}' for i in range(0x200, 65536) if new[i] != old[i] and i not in keep]
        record('end-01', 'tests/start.txt', at + 4, 3600, entry(0, 1) + ['200-899:ffe039=10', '200-899:ffe03b=08'] + poke)
        (out.parent/'ram.bin').rename(out)
        for f in ('mid.bin', 'video.bin'): (out.parent/f).unlink(missing_ok=True)
    return out


def demos():
    """Whole passes of the SEGA screen, of a title card's second part and of a stage."""
    out = ROOT/'build/demos/card.bin'
    if not out.exists():
        subprocess.run(['sh', 'tools/trace.sh', 'ju', 'tests/stand.txt', 'demos', '23000'], cwd=ROOT, env=dict(os.environ, DUMP='10,23000'), check=True, stdout=subprocess.DEVNULL)
        data = (out.parent/'ram.bin').read_bytes()
        def wanted(r):
            mode, handler = r[0xDFDE:0xDFE0], int.from_bytes(r[0xC032:0xC036], 'big')
            return mode == b'\0\0' if handler == 0x8836D2 else handler in (CARD, 0x884D58)
        out.write_bytes(b''.join(data[i:i + RECORD] for i in range(0, len(data), RECORD) if wanted(swap(data[i + 4:i + RECORD]))))
        for f in [out.parent/'ram.bin', *out.parent.glob('*.rgb')]: f.unlink()
    return out


def check(zone, act, recording, mode=0x18):
    while True:
        r = subprocess.run(['build/m68c_check', ROM, os.devnull, recording], cwd=ROOT, env=dict(os.environ, BOOT=f'{mode:x},{zone},{act}'),
                           capture_output=True, text=True, errors='replace')
        have = {s.lower() for s in SEEDS.read_text().split()}
        new = sorted(set(re.findall(r'^missing ([0-9a-f]+)$', r.stdout, re.M)) - have)
        if not new: return r.returncode, r.stdout.strip().splitlines()[-3:]
        print('not translated yet:', *new, flush=True)
        SEEDS.write_text(' '.join([*SEEDS.read_text().split(), *new]))
        translate()
        subprocess.run(['cc', '-O1', '-Itools', '-w', 'build/objects.c', 'tools/m68c_check.c', '-o', 'build/m68c_check'], check=True)


def main():
    bad = 0
    for name in sys.argv[1:] or [f'{z}{a}' for z in range(6) for a in range(1, 5 if z == 5 else 6)] + ['end', 'demos']:
        zone, act = (0, 1) if name == 'end' else (7, 5) if name == 'demos' else map(int, name)
        code, last = check(zone, act, ended() if name == 'end' else demos() if name == 'demos' else recorded(zone, act), 0 if name == 'demos' else 0x18)
        bad += code != 0
        print(f'{name}:', *(last if code else last[-1:]), sep='  ', flush=True)
    return bad != 0


if __name__ == '__main__':
    sys.exit(main())
