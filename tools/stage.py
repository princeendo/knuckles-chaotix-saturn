"""Build the playable solo stage and check it. Everything written holds game data, keep it in build/.

Usage: uv run --with numpy stage.py [--host | --chevoz]. Needs JANUS_ROOT for a disc, `make captures`, and the song and effect recordings of docs/audio.md.
"""
import csv
import json
import os
import struct
import subprocess
import sys
from pathlib import Path
import numpy as np
from audio import RATE, load
from bank import compare as match, effects, song
from disc import build, chevoz, mednafen
from pack import pack
from scene import FRONT, H, HIGH, LEVELS, LOW, W, Genesis, Mars, chunks, compare, png, swap, words
from tables import tables

OUT = Path('build/stage')
START = 20                                  # first pass after the title card in tests/route.txt
# Recordings and how many passes of them are solo play, then pictures of them to compare
RUNS = {'route': 1027, 'encounter': 908, 'moves': 1500, 'climb': 1500, 'wall': 1500}
PICTURES = [('route', f) for f in (1600, 1496, 1505, 1520, 1816, 1824, 1900, 2100, 2300, 2500)] + [('moves', 1995), ('moves', 1760), ('climb', 2790), ('wall', 2360), ('wall', 2395)]
ENLARGED = {('route', 1496), ('route', 1505), ('route', 1520), ('climb', 2790)}
KNUCKLES_ART, RING_ART = 113, 36           # pictures in each group
KNUCKLES = 8                                # character index
FORMAT, FIELDS = '>10I', 'magic pal done status passes digest worst_us late unported pads'.split()
ANIMS, POSES, HELD = 0x928F56, 0x928F76, 0x88C6BA
RING_LIST, RING_LAYOUTS, RINGS = 0x9F7CC4, 0x8921A4, 24
FLIGHT = [15, 37, 15, 15, 26, 15, 15, 25, 15, 3, 47, 2]     # pictures of the score display while it flies in
LETTERS = [*range(15, 27), 47, 37, 3, 2, 1]                 # ART_DIGIT onward
COINS = [(2, 0xE798), (2, 0xE79C), (2, 0xE7A0), (1, 0xE7A4), (1, 0xE7A6), (2, 0x6794)]     # ART_COIN onward: cells across, tile
HUNDREDTHS = 0x77E44                       # ROM offset of the SH-2's table
SONG = '11'
BOOT = 1400                                 # fields that a disc needs to start and load, with room

def rom_at(address):
    address &= 0xFFFFFF
    return address - 0x880000 if address < 0x900000 else address - 0x700000

def colour(w):
    return LEVELS[w >> 9 & 7] << 10 | LEVELS[w >> 5 & 7] << 5 | LEVELS[w >> 1 & 7]

def records(name):
    data = Path(f'build/{name}/ram.bin').read_bytes()
    return [swap(data[i + 4:i + 65540]) for i in range(0, len(data), 65540)]

def rings(rom):
    """Every ring before the partner scene. Entries are x, y, type and which rings of which layout."""
    out = []
    for i in range(256):
        x, y, kind, mask, layout = struct.unpack_from('>3H2B', rom, rom_at(RING_LIST) + 8 * i)
        if x > 3152 + 320 or x == 0xFFFF: break
        if kind != 0x24: continue
        places = [(0, 0), *struct.iter_unpack('>2h', rom[rom_at(RING_LAYOUTS) + 16 * layout:][:12])]
        out += [(x + dx, y + dy) for k, (dx, dy) in enumerate(places) if mask >> k & 1]
    assert 0 < len(out) <= RINGS
    return b''.join(struct.pack('>2h', *p) for p in out).ljust(4 * RINGS, b'\xff')

def flight(rams):
    """Where the letters are in the first 32 passes, from the end of the display list the original left in work RAM."""
    out = b''
    for n in range(1, 33):
        r, size = rams[START + n], 32 + 7 * n
        end = next(q for q in range(0xD45C, 0xD400, -1) if r[q] == 0x1A and r[q - 12:q - 10] == b'\x01\x13')
        rows = [struct.unpack_from('>4B2h2H', r, end - 12 * (k + 1)) for k in range(12)][::-1]
        assert [row[2] for row in rows] == FLIGHT and all(row[6:] == (size, size) for row in rows), n
        out += b''.join(struct.pack('>2h', row[4], row[5]) for row in rows)
    return out

def script(rom, rams):
    """The ANIM entry, struct script in saturn/stage/stage.h, and the offset of the poses."""
    word = lambda a: struct.unpack_from('>H', rom, rom_at(a))[0]
    long = lambda a: struct.unpack_from('>I', rom, rom_at(a))[0]
    r = rams[START]
    act, time = struct.unpack_from('>2H', r, 0xDFF4)
    # Background: 0x8894B4 picks one 128-line section by height, each a list of 8-line strips.
    base = 0x9BD86A + word(0x9BD86A + (act * 4 + (time >> 1 & 3)) * 2)
    strips = []
    for part in range(4):
        section = 0x9BD8AA + word(0x9BD8AA + word(base + 2 * part))
        assert (word(section), word(section + 2)) == (128, 4)
        table = long(section + 4)
        strips += [(long(table + 4 * k) & 0xFFFF) - 0xC25E >> 2 for k in range(16)]
    assert all(0 <= s < 22 for s in strips)
    # Colours that change, taken from the first turn of the cycle in work RAM.
    palettes = [words(x[0xD460:0xD4E0]) for x in rams[START:]]
    moving = [i for i in range(64) if len({p[i] for p in palettes}) > 1]
    assert len(moving) == 3, moving
    steps = {x[0xAA38]: [p[i] for i in moving] for x, p in zip(rams[START:START + 40], palettes)}
    out = bytes(strips) + bytes(moving + [255])
    for k in range(3): out += struct.pack('>4H', *map(colour, steps[k]), 0)
    # Held ring: each animation has a small routine that names a table of rows.
    for anim in range(37):
        code = HELD + word(HELD + 2 * anim)
        rows = [(0, 0, 0xFFFF)] * 16
        start = rom[rom_at(code):][:10]
        if start == bytes.fromhex('41fa00084ef900928c5e'):         # also has a pair for a tight tether
            rows = [struct.unpack_from('>4x2hH', rom, rom_at(code) + 10 + 10 * k) for k in range(16)]
        elif start == bytes.fromhex('41fa00084ef900928cde'):
            rows = [struct.unpack_from('>2hH', rom, rom_at(code) + 10 + 6 * k) for k in range(16)]
        # Rows past the end of a table are other data. Only frames the animation reaches are ever used.
        out += b''.join(struct.pack('>2hH', *row) if row[2] >> 2 & 0xFFF < RING_ART else b'\xff' * 6 for row in rows)
    out += rings(rom) + flight(rams) + rom[HUNDREDTHS:HUNDREDTHS + 60]
    assert out[-60] == 0 and out[-1] == 99
    first, poses = (long(t + KNUCKLES) & 0xFFFFFF for t in (ANIMS, POSES))
    end = long(ANIMS + KNUCKLES + 4) & 0xFFFFFF
    assert first < poses < end
    return out + rom[rom_at(first):rom_at(end)], poses - first

def art(mars, g):
    """Knuckles, his ring, dust, PAUSE, the score display, rings and sparkles: 12-byte rows of texture, size, place and colour, then 8-bit textures."""
    rank = lambda p: FRONT if mars.palette[p] >> 15 ^ mars.mode >> 7 & 1 else 0
    rows, data = b'', b''
    for group, numbers in ((2, range(KNUCKLES_ART)), (10, range(RING_ART)), (35, range(26, 33)), (19, [5] + LETTERS)):   # ART_ rows in stage.h
        for n in numbers:
            x, y, w, h, pixels = mars.bitmap(group, n, 0)
            ranks = {rank(p) for p in set(pixels) - {0}}
            assert len(ranks) <= 1
            wide = w + 7 & ~7
            rows += struct.pack('>2H2h2H', len(data) // 8, wide // 8 << 8 | h, x, y, w, (ranks or {FRONT}).pop() << 14 | 0x100)
            data += b''.join(pixels[i * w:i * w + w].ljust(wide, b'\0') for i in range(h))
            data += bytes(-len(data) % 32)
    for wide, tile in COINS:                # Genesis sprites, two cells high, with colours from its own palette
        rows += struct.pack('>2H2h2H', len(data) // 8, wide << 8 | 16, -4 * wide, -8, 8 * wide, (HIGH if tile >> 15 else LOW) << 14)
        for b in g.texture(wide, 2, tile):
            data += bytes(p and p + 16 * (tile >> 13 & 3) for p in (b >> 4, b & 15))
    return rows, data

def capture(route, frame):
    name = f'g-{frame}' if route == 'route' else f'g-{route}-{frame}'
    if not Path(f'build/{name}/scene.state').exists():
        subprocess.run(['sh', 'tools/trace.sh', 'ju', f'tests/{route}.txt', name, '2520' if route == 'route' else '3000'], check=True, env=dict(os.environ, SCENE=str(frame)))
    return Path(f'build/{name}')

def passes(route, frame):
    """Passes from the start to the one whose planes are in a picture."""
    data = Path(f'build/m-{route}/ram.bin').read_bytes()
    return next(i for i in range(len(data) // 65540) if struct.unpack_from('<I', data, i * 65540)[0] == frame - 1) - START

def foreground(ram, g):
    """Cells of the shown foreground that differ from the map rebuilt from level data."""
    word = lambda b, a: struct.unpack_from('>H', b, a)[0]
    base, bad = (g.r[2] & 0x38) << 10, 0
    left, top = word(ram, 0xC1DE), word(ram, 0xC1EE)
    for y in range(top & ~7, top + 224, 8):
        for x in range(left & ~7, left + 320, 8):
            chunk = ram[word(ram, 0xC200) + ((y >> 7) << ram[0xC1E4]) + (x >> 7)]
            w = word(ram, word(ram, 0xC204) + chunk * 128 + ((x & 0x70) >> 3) + (y & 0x70))
            u, v = x >> 3 & 1 ^ w >> 10 & 1, y >> 3 & 1 ^ w >> 11 & 1
            tile = word(ram, word(ram, 0xC208) + 8 * (w & 0x3FF) + 4 * v + 2 * u) ^ (w & 0xC00) << 1
            bad += tile != word(g.vram, base + (y // 8 % 32 * 64 + x // 8 % 64) * 2)
    return bad

def make():
    OUT.mkdir(parents=True, exist_ok=True)
    rom, rams = Path('local/ju.32x').read_bytes(), records('m-route')
    first = chunks((capture(*PICTURES[0])/'scene.state').read_bytes())
    g, mars = Genesis(first), Mars(first, rom)
    for route, frame in PICTURES:
        c = chunks((capture(route, frame)/'scene.state').read_bytes())
        other = Genesis(c)
        assert other.vram[:0xC000] == g.vram[:0xC000], 'tiles changed'
        bad = foreground(swap(c[2]), other)
        print(f'{route} {frame}: {bad} of 1,160 or more foreground cells differ')
        if bad: raise SystemExit('the rebuilt map is wrong')
    anim, poses = script(rom, rams)
    rows, textures = art(mars, g)
    hold = 1 + next(i for i, r in enumerate(rams[START + 1:]) if not r[0xC21D] & 1)     # the original locks scrolling at first
    cram = [colour(w) for w in g.cram] + [0] * 192 + [w & 0x7FFF for w in mars.palette]
    items = {'MAP ': rams[START], 'TABL': tables(rom, 'ju'), 'TILE': g.vram[:0xC000], 'CRAM': struct.pack('>512H', *cram),
             'ANIM': anim, 'POSE': struct.pack('>3H', poses, cram[g.r[7] & 63], hold), 'ART ': rows, 'TEXT': textures}
    with open('build/music/songs.csv') as f: row = next(r for r in csv.reader(f) if r[0] == SONG)
    items['WAVE'], items['NOTE'], _ = song(row[0], *map(int, row[1:]))
    items['FX_W'], items['FX_D'], _ = effects()
    for name, data in items.items(): (OUT/name.strip()).write_bytes(data)
    print(', '.join(f'{k.strip()} {len(v):,}' for k, v in items.items()), 'bytes')
    return items

def host(name, count, log=None):
    subprocess.run(['build/stage-check', OUT, f'build/{name}', str(START), str(count), *([log] if log else [])], check=True)

def mask(c):
    """Pixels of Genesis sprites that are not drawn: everything but rings and sparkles."""
    hidden, drawn = set(), {t & 0x7FF for _, t in COINS}
    for x, y, w, h, tile in Genesis(c).sprites():
        if tile & 0x7FF in drawn: continue
        hidden |= {v * W + u for v in range(max(0, y - 1), min(H, y + 8 * h + 1)) for u in range(max(0, x - 1), min(W, x + 8 * w + 1))}
    return hidden

def misplaced(root, rows, bad):
    """Differing pixels whose colour the original does not have within two pixels. The 32X and VDP1 round enlarged sprites differently."""
    p = struct.unpack(f'<{W * H}H', (root/'scene.rgb').read_bytes().split(b'\n', 1)[1])
    near = lambda i: {(p[j] >> 11, p[j] >> 6 & 31, p[j] & 31) for v in range(-2 * W, 3 * W, W) for u in range(-2, 3) if 0 <= (j := i + v + u) < W * H}
    return [i for i in bad if tuple(c >> 3 for c in rows[i // W][i % W]) not in near(i)]

def report(name, region, data, log):
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, data)))
    if r['magic'] != 0x4B435354 or not r['done'] or r['status'] or r['pal'] != (region == 'pal') or r['unported']:
        raise SystemExit(f'{name}: failed {r}')
    count, _, digest = struct.unpack_from('>2HI', log)
    print(f'  {name}: {r["passes"]} passes, {"same" if (r["passes"], r["digest"]) == (count, digest) else "DIFFERENT"} as the host, worst {r["worst_us"]} us, {r["late"]} late')
    if (r['passes'], r['digest']) != (count, digest) or r['late']: raise SystemExit(f'{name}: wrong')

def heard(keys, name):
    """Compare when the effects sound (key on in SCSP slots 14 up) with when the original asked for them, relative to the first one."""
    on = sorted({int(f) for f, _, kind, slot, *_ in map(str.split, keys.read_text().splitlines()) if kind == 'on' and int(slot) >= 14})
    asked = [int(l[0]) for l in csv.reader(open(f'build/{name}/events.csv')) if l[4].startswith('a01c0') and 0x2A <= int(l[5], 16) < 0x80]
    data = Path(f'build/{name}/ram.bin').read_bytes()[START * 65540:]
    first, last = (struct.unpack_from('<I', data, k * 65540)[0] for k in (0, RUNS[name[2:]]))
    asked = [f for f in asked if first <= f <= last]
    # Effects key on several times, so each request needs a key on of its own at the same distance from the first.
    late = [min((k - on[0] - (f - asked[0]) for k in on), key=abs) for f in asked]
    print(f'  {len(asked)} effects, {min(late)} to {max(late)} fields from the original')
    if not asked or max(map(abs, late)) > 1: raise SystemExit('an effect sounds at the wrong time')

def disc(items, region, log=None):
    media = OUT/'media'
    media.mkdir(exist_ok=True)
    (media/'STAGE.PAK').write_bytes(pack(list(items.items()) + ([('TEST', log)] if log else []), 320 * 1024))
    return build('stage', region, MEDIA=media)

def main():
    items = make()
    subprocess.run(['cc', '-O2', '-Wall', '-Wextra', 'tools/stage.c', 'saturn/stage/stage.c', 'saturn/slice/motion.c', 'saturn/slice/snapshot.c',
                    'saturn/common/pack.c', '-o', 'build/stage-check'], check=True)
    log = OUT/'log'
    for route, count in RUNS.items(): host(f'm-{route}', count)
    if '--host' in sys.argv: return
    for route, frame in PICTURES:           # one run for each picture, stopped at the pass it shows
        count = passes(route, frame)
        host(f'm-{route}', count, log)
        root, picture, reads = capture(route, frame), OUT/f'{route}-{frame}.png', OUT/'reads.txt'
        hidden = mask(chunks((root/'scene.state').read_bytes()))
        # The original shows its sprites one frame after the planes, but sooner when the SH-2 finishes them within the blank.
        for prompt in (0, 1):
            data = log.read_bytes()
            data = data[:2] + bytes([0, prompt]) + data[4:]
            d = disc(items, 'ntsc', data)
            report('Chevoz ntsc', 'ntsc', chevoz(d, 'stage', BOOT + count, '--png', picture, '--vdp2-reads', reads), data)
            rows = png(picture)
            bad = compare(root, rows)
            left = [i for i in bad if i not in hidden]
            edges = 0
            if (route, frame) in ENLARGED:
                edges, left = len(left), misplaced(root, rows, left)
                edges -= len(left)
            if len(left) <= 128 and edges <= 2500: break
        short = [l for l in reads.read_text().splitlines() if int(l.split()[0]) > BOOT - 50 + count]
        print(f'  {route} {frame}: {len(left)} pixels differ with sprites {"at once" if prompt else "one frame late"}, '
              f'{edges} more at edges of enlarged ones, {len(bad) - len(left) - edges} in sprites that are left out, {len(short)} missing VRAM reads')
        if len(left) > 128 or edges > 2500 or short: raise SystemExit('wrong picture')
    # A picture while everything moves shows whether planes, rings and Knuckles keep the original's timing.
    host('m-route', RUNS['route'], log)
    d = disc(items, 'ntsc', log.read_bytes())
    frames, picture = 1390, OUT/'moving.png'
    n = dict(zip(FIELDS, struct.unpack_from(FORMAT, chevoz(d, 'stage', frames, '--png', picture))))['passes']
    differ = min((len([i for i in compare(root, png(picture)) if i not in mask(chunks((root/'scene.state').read_bytes()))]), f)
                 for f in range(1489 + n, 1494 + n) for root in [capture('route', f)])
    print(f'  moving, pass {n}: {differ[0]} pixels differ from frame {differ[1]}')
    if differ[0] > 128: raise SystemExit('wrong timing')
    for route, count in RUNS.items():
        host(f'm-{route}', count, log)
        for region in ('ntsc', 'pal'):
            d = disc(items, region, log.read_bytes())
            if region == 'ntsc':
                keys = OUT/'keys.txt'
                report(f'Chevoz ntsc {route}', region, chevoz(d, 'stage', BOOT + count, '--scsp-keys', keys, '--audio', OUT/f'{route}.wav'), log.read_bytes())
                heard(keys, f'm-{route}')
                if route == 'route':        # 4.5 seconds of song pass before the first effect
                    first = min(int(l.split()[0]) for l in keys.read_text().splitlines() if l.split()[2] == 'on' and int(l.split()[0]) > 800)
                    got = np.array(load(OUT/'route.wav'), float).mean(0)[int(first / 59.826 * RATE):][:int(4.5 * RATE)]
                    want = np.array(load(f'build/music/{SONG}.wav'), float).mean(0)[:int(4.5 * RATE)]
                    score, bands, _ = match(got, want)
                    print(f'  song {SONG} match {score:.3f}, dB by band', *(f'{v:+.1f}' for v in bands))
                    if score < .85: raise SystemExit('the song differs')
            if '--chevoz' not in sys.argv: report(f'Mednafen {region} {route}', region, mednafen(d, 'stage', region, FORMAT, 25 + count // 45), log.read_bytes())
    # The disc to play, driven by a controller: run right, jump, press jump again in the air, then let go.
    pads = OUT/'pads.json'
    pads.write_text(json.dumps([{'frame': f, 'set': {'peripheral1': 'pad', 'pad1a': v}} for f, v in
                                ((BOOT, 0x7F), (BOOT + 300, 0x7D), (BOOT + 310, 0x7F), (BOOT + 320, 0x7D), (BOOT + 330, 0x7F), (BOOT + 700, 0xFF))]))
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, chevoz(disc(items, 'ntsc'), 'stage', BOOT + 800, '--input', pads, '--png', OUT/'live.png'))))
    if r['status'] or r['unported'] or r['late'] or r['pads'] != 0x2800: raise SystemExit(f'live pads: failed {r}')
    print(f'  Chevoz with live pads: {r["passes"]} passes, worst {r["worst_us"]} us, 0 late')
    disc(items, 'pal')
    for region in ('ntsc', 'pal'): print(f'to play: build/stage-{region}/stage.cue')

if __name__ == '__main__':
    main()
