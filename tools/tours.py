#!/usr/bin/env python3
"""Records every zone, act 1 to 5, and the boss fights with one shared route, and compares the translated code with each pass.

Usage: python3 tools/tours.py [name ...]    needs local/ju.32x, make replay, and build/m68c_check (docs/porting.md)

Stages and boss fights are reached by forced entries, not by play. In a boss fight the players are first held at the
boss's start object. Results are printed, recordings stay in build/ (about 13 GB for all).
SCENE=frame also saves the picture and state of that frame, for tools/engine.py --still."""
import os
import re
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parent))
from contents import objects, stages
from scene import swap

ROOT, ROM = Path(__file__).parents[1], 'local/ju.32x'
RECORD, BOSS = 65540, 0x274
UNUSED = ('owners.csv', 'trace.csv', 'draw.csv', 'events.csv', 'vdp.csv', 'mode.32x')


def entry(zone, act):
    return [f'200-599:ffdff3={zone}', f'200-599:ffdff5={act}', '200-599:ffdff7=0']


def record(name, route, first, end, poke):
    env = dict(os.environ, MODE='884c26', MID='1', VIDEO='1', DUMP=f'{first},{end}', POKE=' '.join(poke))
    subprocess.run(['sh', 'tools/trace.sh', 'ju', route, name, str(end)], cwd=ROOT, env=env, check=True, stdout=subprocess.DEVNULL)
    for f in set(UNUSED) - ({'events.csv'} if 'SCENE' in os.environ else set()): (ROOT / 'build' / name / f).unlink(missing_ok=True)


def hold(players, x, y, first, last):
    """Pokes that keep both players still at one place, the second 24 dots behind."""
    return [f'{first}-{last}:ff{p + field + i:x}={byte:x}' for p, dx in zip(players, (0, -24))
            for field, word in ((8, x + dx), (12, y), (0x18, 0), (0x1C, 0), (0x2C, 0))
            for i, byte in enumerate(word.to_bytes(2, 'big'))]


def players(zone):
    """Addresses of the two player objects. They differ by stage."""
    record('tour-find', 'tests/stand.txt', 1000, 1010, entry(zone, 5))
    ram = swap((ROOT / 'build/tour-find/ram.bin').read_bytes()[4:RECORD])
    return [int.from_bytes(ram[a:a + 2], 'big') for a in (0xE034, 0xE036)]


def tours(rom):
    """name -> what record() needs, as a function because a boss fight must look up the players first."""
    out = {}
    who = ['200-899:ffe039=10', '200-899:ffe03b=08']
    for zone in range(6):
        for act in range(1, 5 if zone == 5 else 6):
            out[f'act-{zone}{act}'] = lambda z=zone, a=act: ('tests/tour.txt', 1100, 2900, entry(z, a) + who)
    for zone, act, lists in stages(rom):
        if act != 5 or zone > 4: continue
        for n, (x, y, *_) in enumerate(o for o in objects(rom, lists[0]) if o[2] == BOSS):
            start = ['1440-1442:ffc21d=20'] if zone else []
            out[f'boss-{zone}{n}'] = lambda z=zone, x=x, y=y, s=start: (
                'tests/tour.txt', 1500, 4500, entry(z, 5) + hold(players(z), x, y - 8, 820, 1499) + s)
    # Through the ring at 320, 1856 with 60 rings into the bonus stage, until it is over
    out['bonus-01'] = lambda: ('tests/tour.txt', 930, 3200, entry(0, 1) + who + ['820-939:ffe008=0', '820-939:ffe009=3c'] + hold((0xAD48, 0xAE08), 320, 1856, 940, 990))
    out['boss-72'] = lambda: ('tests/tour.txt', 1100, 4100, entry(7, 2))
    return out


def check(name):
    """Passes, exact passes and routines missing: for the object half and the player half, each pass from recorded memory, then
    for whole passes that run on alone from the first one with only the pads. Alone, video memory is compared too if it was recorded."""
    if name == 'bonus-01':                      # goes there by itself, and takes the memory over at its first pass
        r = subprocess.run(['build/m68c_check', ROM, os.devnull, os.devnull], cwd=ROOT, capture_output=True, text=True,
                           env=dict(os.environ, BONUS=f'build/{name}/ram.bin', BOOT='18,0,1', PAIR='10,8', KEEP='-1', GOAL='33088,1856', ROAM='1,3000'))
        m, lost = re.search(r'bonus stage: (\d+) of (\d+)', r.stdout), re.search(r'(\d+) missing', r.stdout)
        yield 'bonus', int(m[2]), int(m[1]), int(lost[1])
        return
    video = ROOT / 'build' / name / 'video.bin'
    alone = {'FREE': '0', **({'VIDEO': str(video)} if video.exists() else {})}
    for half, env in (('objects', {}), ('players', {'PLAYERS': '1'}), ('alone', alone)):
        r = subprocess.run(['build/m68c_check', ROM, f'build/{name}/mid.bin', f'build/{name}/ram.bin'],
                           cwd=ROOT, env=dict(os.environ, **env), capture_output=True, text=True, errors='replace')
        m = re.search(r'(\d+) passes, (\d+) exact in all memory, (\d+) missing', r.stdout)
        if half == 'alone' and (a := re.search(r'(\d+) passes(?: alone)?, (?:all exact|then (?:the video|\d+ bytes differ, (\d+) missing))', r.stdout)):
            yield half, whole, int(a[1]), int(a[2] or 0)
            continue
        if not m: sys.exit(f'{name} {half}: {r.stdout[-300:]}')
        passes, exact, missing = map(int, m.groups())
        if half == 'objects': whole = passes
        yield half, passes, exact, missing


def main():
    known = tours((ROOT / ROM).read_bytes())
    total = {}
    for name in sys.argv[1:] or known:
        record(name, *known[name]())
        for half, passes, exact, missing in check(name):
            t = total.setdefault(half, [0, 0, 0])
            for i, v in enumerate((passes, exact, missing)): t[i] += v
            print(f'{name} {half}: {exact} of {passes} exact, {missing} missing', flush=True)
    print('total', *(f'{h}: {e} of {p} exact, {m} missing' for h, (p, e, m) in total.items()), sep='\n')
    return any(p != e or m for p, e, m in total.values())


if __name__ == '__main__':
    sys.exit(main())
