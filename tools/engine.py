#!/usr/bin/env python3
"""Builds saturn/engine, the translated game code on the SH-2, and compares many passes in a row with the host.

Usage: engine.py recording first-pass [--chevoz] [--still frame]    e.g. engine.py m-duo 260
--still draws up to that frame and compares the picture with scene.rgb, which the recording saved with SCENE=frame.
Needs JANUS_ROOT, build/m68c_check, build/m68c.seeds, build/hit (docs/porting.md) and a recording made with DUMP, MID and VIDEO.
Everything it writes is private."""
import os
import struct
import subprocess
import sys
from pathlib import Path

from disc import build, chevoz, mednafen
from scene import BEHIND, FRONT, W, H, Genesis, Mars, Textures, chunks, compare, png, swap, words

OUT, RECORD, VIDEO = Path('build/engine'), 65540, 65536 + 256
FIELDS = 'magic pal done count wrong_ram wrong_cells lost lost_count worst_us worst_at players_us objects_us'.split()
PARTS = '8f6efa 8831ae 8f4000 8880d2 8f4084 8f41b4 8f4c2c 890438 884dac 8910ba 889c10 88804a 8b167c 891d2a 8aab82 880e18 8f4b5c'.split()
FORMAT = f'>{len(FIELDS) + len(PARTS) + 8}I'


def record(path, size, n):
    with path.open('rb') as f:
        f.seek(size * n)
        return f.read(size)


def lists(path):
    """Display lists the stage sent, in order."""
    sent = []
    for line in path.open():
        _, _, _, pc, address, value, _ = line.split(',')
        if address == 'a15110': sent.append((pc, []))
        elif address == 'a15112' and sent: sent[-1][1].append(int(value, 16))
    return [struct.pack(f'>{len(d)}H', *d) for pc, d in sent if pc == '88322c']


DISPLAY = {(19, n) for n in (1, 2, 3, *range(15, 27), 37, *range(47, 59), 62)}      # the score, time and rings


def art(m, wanted):
    """Rows and textures (those that stay in VDP1 memory, those that are loaded) for pictures given as (group, number)."""
    textures, rows, front = (Textures(), Textures()), b'', lambda p: m.palette[p] >> 15 ^ m.mode >> 7 & 1
    for group, n in sorted(wanted):
        try: x, y, w, h, pixels = m.bitmap(group, n, 0)
        except (AssertionError, struct.error, IndexError): continue             # a hole, or art of another stage at that time
        used = set(pixels) - {0}
        ranks = [{front(p + half) for p in used if p + half < 256} or {1} for half in (0, 128)]
        if len(ranks[0]) > 1: print(f'picture {group} {n} has both priorities')
        wide, loaded = w + 7 & ~7, group < 16 or m.long(0x6003614 + 4 * group) >> 24 == 2
        at = textures[loaded].add(b''.join(pixels[i * w:i * w + w].ljust(wide, b'\0') for i in range(h)))
        rows += struct.pack('>4B2h2HI', group, n, max(ranks[0]) | max(ranks[1]) << 1 | loaded << 2, 0, x, y, w, wide // 8 << 8 | h, at)
    return rows, [bytes(t.data) for t in textures]


def layout(m, g, rows):
    r = g.r
    return struct.pack('>6H', (r[2] & 0x38) << 10, (r[4] & 7) << 13, (r[13] & 0x3F) << 10, {0: 0, 2: 0xF8, 3: 0xFF}[r[11] & 3], len(rows) // 16, m.mode >> 7 & 1)


def picture(here, rom):
    """Layout of video memory, art rows, textures and colours for all sprites of the recording."""
    c = chunks((here/'scene.state').read_bytes())
    m, wanted = Mars(c, rom), set(DISPLAY)
    for data in set(lists(here/'events.csv')): wanted |= {(group, n) for group, n, *_ in m.sprites(None, data)[0]}
    rows, textures = art(m, wanted)
    return layout(m, Genesis(c), rows), rows, textures, struct.pack('>256H', *m.palette)


def code(out, rom, *names, load=False):
    """Translates the routines that build/hit lists for the names to out/code.c. Returns assembly text with the game's data pages they read,
    and with load also the pages that are only read while a stage loads, for game_enter in saturn/play/main.c."""
    hits = {tuple(l.split()) for n in names for l in Path(f'build/hit/{n}.txt').read_text().splitlines()}
    (out/'only').write_text(''.join(f'{a}\n' for k, a in sorted(hits) if k == 'F'))
    subprocess.run(['uv', 'run', '-q', '--offline', '--no-project', '--with', 'capstone', '--python', '3.12', 'python', 'tools/m68c.py', 'local/ju.32x', out/'code.c',
                    *Path('build/m68c.seeds').read_text().split()], env=dict(os.environ, ONLY=str(out/'only')), check=True, stdout=subprocess.DEVNULL)
    pages = sorted({int(a, 16) - 0x880000 >> 12 for k, a in hits if k == 'D'})
    (out/'pages.bin').write_bytes(b''.join(rom[p << 12 if p < 0x80 else (p << 12) + 0x180000:][:4096] for p in pages))
    table = '\n'.join(f'.long pages + {pages.index(p) * 4096}' if p in pages else '.long 0' for p in range(0x180))
    text = f'.align 4\npages: .incbin "{(out/"pages.bin").resolve()}"\n.global game_page, _game_page\n.align 4\ngame_page:\n_game_page:\n{table}\n'
    if not load: return text
    more = sorted({int(a, 16) - 0x880000 >> 12 for k, a in hits if k == 'L'} - set(pages))
    return text, struct.pack(f'>{len(more) + 1}I', len(more), *more).ljust(4096, b'\0') + b''.join(rom[p << 12 if p < 0x80 else (p << 12) + 0x180000:][:4096] for p in more)


def main():
    name, first = sys.argv[1], int(sys.argv[2])
    here = Path('build') / name
    OUT.mkdir(parents=True, exist_ok=True)
    rom = Path('local/ju.32x').read_bytes()
    print(subprocess.run(['build/m68c_check', 'local/ju.32x', here/'mid.bin', here/'ram.bin'], check=True, capture_output=True, text=True,
                         env=dict(os.environ, FREE=str(first), VIDEO=str(here/'video.bin'), LOG=str(OUT/'passes.bin'))).stdout.strip())
    (OUT/'ram.bin').write_bytes(swap(record(here/'ram.bin', RECORD, first)[4:]))
    video = swap(record(here/'video.bin', VIDEO, first))
    where, rows, textures, mars = picture(here, rom)
    hold = 0
    if '--still' in sys.argv:
        frame = int(sys.argv[sys.argv.index('--still') + 1])
        hold = next(i for i in range(first, first + 5000) if struct.unpack_from('<I', record(here/'ram.bin', RECORD, i))[0] == frame) - first
    for f, data in (('cells', video[:65536]), ('colours', video[65536:65664]), ('scroll', video[65664:]), ('mars', mars), ('layout', where),
                    ('arts', rows), ('textures', b''.join(textures) if hold else b'\0\0')): (OUT/f'{f}.bin').write_bytes(data)
    print(f'{len(rows) // 16} pictures, {len(textures[0])} bytes stay, {len(textures[1])} are loaded')
    pages = code(OUT, rom, name.removeprefix('m-'))
    parts = {'start_ram': 'ram', 'start_cells': 'cells', 'passes': 'passes', 'start_colours': 'colours', 'start_scroll': 'scroll',
             'start_mars': 'mars', 'layout': 'layout', 'arts': 'arts', 'textures': 'textures'}
    text = '.section .rodata\n' + ''.join(f'.align 4\n.global {n}, _{n}\n{n}:\n_{n}: .incbin "{(OUT/f).resolve()}.bin"\n' for n, f in parts.items())
    count = (OUT/'passes.bin').stat().st_size // 12
    text += f'.align 4\n.global pass_count, _pass_count\npass_count:\n_pass_count: .long {count}\n'
    for n, v in (('hold', hold), ('texture_bytes', len(textures[0]) if hold else 0), ('loaded_bytes', len(textures[1]) if hold else 0)): text += f'.align 4\n.global {n}, _{n}\n{n}:\n_{n}: .long {v}\n'
    text += pages
    (OUT/'data.S').write_text(text)
    if hold:
        d = build('engine', 'ntsc', CODE=OUT/'code.c', DATA=OUT/'data.S')
        runs = [('Chevoz', lambda: chevoz(d, 'engine', 1600 + hold, '--png', OUT/'still.png'))]
        if '--chevoz' not in sys.argv: runs.append(('Mednafen', lambda: mednafen(d, 'engine', 'ntsc', FORMAT, 30 + hold // 15)))
        for emulator, run in runs:
            r = struct.unpack_from(FORMAT, run())
            t, passes = r[-8:], max(r[3], 1)
            if not r[2]: raise SystemExit(f'{emulator}: not finished, {r}')
            print(f'{emulator}: {r[3]} passes in {t[4]} fields, planes {t[1] / passes:.0f} us, sprites {(t[0] - t[1]) / passes:.0f} us, game {(r[10] + r[11]) / passes:.0f} us, '
                  f'worst pass {r[8]} us in {first + r[9]}, VDP1 unfinished {t[2]}, video outside vertical blank {t[3]}, unknown commands {t[5]}, no art {t[6]}, loads {t[7]}')
        print(f'{len(compare(here, png(OUT/"still.png")))} of {W * H} pixels differ (Chevoz)')
        return 0
    bad = 0
    for region in ('ntsc',) if '--chevoz' in sys.argv else ('ntsc', 'pal'):
        d = build('engine', region, CODE=OUT/'code.c', DATA=OUT/'data.S')
        runs = [('Chevoz', lambda: chevoz(d, 'engine', 600 + count * 4))] if region == 'ntsc' else []
        if '--chevoz' not in sys.argv: runs.append(('Mednafen', lambda: mednafen(d, 'engine', region, FORMAT, 30 + count // 15)))
        for emulator, run in runs:
            values = struct.unpack_from(FORMAT, run())
            r = dict(zip(FIELDS, values))
            good = r['magic'] == 0x4B434547 and r['done'] and r['count'] == count and r['wrong_ram'] == r['wrong_cells'] == 0xFFFFFFFF and not r['lost_count']
            bad += not good
            n = max(r['count'], 1)
            print(f'{emulator} {region}: {"equal to the host" if good else "FAILED " + str(r)}, {r["count"]} passes, mean {(r["players_us"] + r["objects_us"]) / n:.0f} us '
                  f'(players {r["players_us"] / n:.0f}, objects {r["objects_us"] / n:.0f}), worst {r["worst_us"]} us in pass {r["worst_at"]}', flush=True)
            print('  mean us by routine:', ', '.join(f'{p} {v / n:.0f}' for p, v in zip(PARTS, values[len(FIELDS):])))
    return bad


if __name__ == '__main__':
    sys.exit(main())
