#!/usr/bin/env python3
"""Builds saturn/play, one act with the game's own code, live pads and sound, and checks it with made-up buttons in the emulators.

Usage: JANUS_ROOT=... uv run --no-project --with numpy python tools/play.py [passes [seed]]
Needs build/m68c_check, build/hit/play.txt (routines and data the act can reach), build/music, and for GROUPS_FROM recordings made
with SCENE=1700 python3 tools/tours.py act-01 ... act-05 (docs/engine.md). The playable disc is build/play-any, or -ntsc and -pal."""
import csv
import json
import os
import pickle
import struct
import subprocess
import sys
from pathlib import Path

import numpy as np
from audio import RATE, load
from bank import compare as match, effects, song
from disc import build, chevoz, mednafen
from engine import DISPLAY, RECORD, VIDEO, art, code, layout, lists, record
from pack import pack
from scene import Genesis, Mars, chunks, swap

OUT, ACT, SONG, START = Path('build/play'), 'act-01', '05', 0
GROUPS_FROM = [f'act-0{n}' for n in range(1, 6)]
FIELDS = '''magic pal done status passes crc worst_us worst_at fields unfinished outside lost lost_count unknown no_art loads starts sounds songs pads late'''.split()
FORMAT, SLOT = f'>{len(FIELDS)}I', 704 * 1024


def numbers(m, group):
    """Pictures in a group. Its table of pointers ends where the first picture starts, some entries are holes."""
    table, n, end = m.long(0x6003614 + 4 * group), 0, 1 << 32
    while table + 4 * n < end and n < 256:
        p = m.long(table + 4 * n)
        if p >> 24 in (2, 6):
            if p > table: end = min(end, p)
            yield group, n
        n += 1


def make():
    OUT.mkdir(parents=True, exist_ok=True)
    rom, here = Path('local/ju.32x').read_bytes(), Path('build')/ACT
    state = chunks((here/'scene.state').read_bytes())
    m = Mars(state, rom)
    groups = {g for g in range(114) if m.long(0x6003614 + 4 * g) >> 24 == 6}
    for name in GROUPS_FROM:
        for data in set(lists(Path('build')/name/'events.csv')): groups |= {s[0] for s in m.sprites(None, data)[0]}
    rows, (stay, pics) = art(m, DISPLAY | {p for g in groups for p in numbers(m, g)})
    video = swap(record(here/'video.bin', VIDEO, START))
    items = {'OPEN': swap(record(here/'ram.bin', RECORD, START)[4:]) + video + struct.pack('>256H', *m.palette),
             'ARTS': rows, 'LAYO': layout(m, Genesis(state), rows), 'STAY': stay, 'PICS': pics}
    sound = OUT/f'sound-{SONG}'             # takes minutes, so it is kept until tools/bank.py changes
    if not sound.exists() or sound.stat().st_mtime < Path('tools/bank.py').stat().st_mtime:
        with open('build/music/songs.csv') as f: row = next(r for r in csv.reader(f) if r[0] == SONG)
        sound.write_bytes(pickle.dumps((*song(row[0], *map(int, row[1:]))[:2], *effects()[:2])))
    items['WAVE'], items['NOTE'], items['FX_W'], items['FX_D'] = pickle.loads(sound.read_bytes())
    print(f'{len(rows) // 16} pictures of groups {sorted(groups)}; ' + ', '.join(f'{k} {len(v):,}' for k, v in items.items()), 'bytes')
    (OUT/'data.S').write_text('.section .rodata\n' + code(OUT, rom, 'play'))
    return items


def disc(items, region, log=None):
    media = OUT/'media'
    media.mkdir(exist_ok=True)
    (media/'PLAY.PAK').write_bytes(pack(list(items.items()) + ([('TEST', log)] if log else []), SLOT))
    return build('play', region, MEDIA=media, CODE=OUT/'code.c', DATA=OUT/'data.S')


def host(passes, seed):
    """Made-up buttons for both pads, and the CRC of the memory they lead to."""
    here = Path('build')/ACT
    print(subprocess.run(['build/m68c_check', 'local/ju.32x', here/'mid.bin', here/'ram.bin'], check=True, capture_output=True, text=True,
                         env=dict(os.environ, FREE=str(START), ROAM=f'{seed},{passes}', LOG=str(OUT/'log'))).stdout.strip().replace('\n', ', '))
    log = (OUT/'log').read_bytes()
    return struct.pack('>I', passes) + log[-4:] + log[:-4], int.from_bytes(log[-4:], 'big')


def report(name, data, passes, crc):
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, data)))
    good = r['magic'] == 0x4B43504C and r['done'] and not r['status'] and (r['passes'], r['crc']) == (passes, crc) and not r['lost_count'] and not r['unknown']
    print(f'{name}: {"equal to the host" if good else f"FAILED, wanted crc {crc:x}"}, ' + ', '.join(f'{k} {v:x}' if k in ('lost', 'songs', 'crc') else f'{k} {v}' for k, v in r.items() if k != 'magic'))
    return good


def heard():
    """The first seconds of the song against the original's. The effects of the run play over it."""
    got = np.array(load(OUT/'play.wav'), float).mean(0)
    loud = np.abs(got) > .01
    start = len(got) - 1 - np.argmax(np.convolve(~loud[::-1], np.ones(RATE), 'valid') == RATE)      # after the last quiet second, which is loading
    want = np.array(load(f'build/music/{SONG}.wav'), float).mean(0)
    score, bands, lag = match(got[start:][:8 * RATE], want[:8 * RATE])
    print(f'song {SONG}: match {score:.3f}, dB by band', *(f'{v:+.1f}' for v in bands), f'peak {np.abs(got[start:]).max():.2f}')
    return score > .8


def live(d):
    """Pad 1 runs right and jumps, pad 2 holds left, through the emulator's controllers."""
    pads, at = OUT/'pads.json', 2600
    steps = [(at, 0x7F, 0xBF), (at + 200, 0x7D, 0xBF), (at + 215, 0x7F, 0xBF), (at + 400, 0xFF, 0xFF)]
    pads.write_text(json.dumps([{'frame': f, 'set': {'peripheral1': 'pad', 'pad1a': a, 'peripheral2': 'pad', 'pad2a': b}} for f, a, b in steps]))
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, chevoz(d, 'play', at + 500, '--input', pads, '--png', OUT/'live.png'))))
    print(f'live pads: status {r["status"]}, {r["passes"]} passes, buttons seen {r["pads"]:04x}, lost {r["lost_count"]}, worst {r["worst_us"]} us')
    return not r['status'] and r['pads'] == 0x2804 and not r['lost_count']


def main():
    passes, seed = (int(a) for a in (sys.argv[1:] + ['3000', '1'][len(sys.argv) - 1:])[:2])
    items, good = make(), True
    log, crc = host(passes, seed)
    for region in ('ntsc', 'pal'):
        d = disc(items, region, log)
        if region == 'ntsc': good &= report('Chevoz ntsc', chevoz(d, 'play', 2400 + passes * 5 // 4, '--png', OUT/'end.png', '--audio', OUT/'play.wav'), passes, crc)
        good &= report(f'Mednafen {region}', mednafen(d, 'play', region, FORMAT, 60 + passes // 15), passes, crc)
    good &= heard()
    good &= live(disc(items, 'ntsc'))
    for region in ('pal', 'any'): disc(items, region)
    return not good


if __name__ == '__main__':
    sys.exit(main())
