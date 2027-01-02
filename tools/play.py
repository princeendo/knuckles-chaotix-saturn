#!/usr/bin/env python3
"""Builds saturn/play, all stages and the World Entrance through the game's own main loop, with live pads and sound, and checks it with made-up buttons.

Usage: JANUS_ROOT=... uv run --no-project --with numpy python tools/play.py [frames [seed]] [--pal]
--ring [ZONE ...]: instead the way into the special stage and back, in act 1 of these zones.
Needs build/m68c_check, build/hit/zone0.txt to zone5.txt (tools/cover.py zoneN boot-N1 ... boot-N5), build/music, and for STATES recordings made with
SCENE=1700 python3 tools/tours.py act-01 act-11 ... and SCENE=2600 python3 tools/starts.py end (docs/engine.md). The playable disc is build/play-any,
or -ntsc and -pal."""
import csv
import json
import os
import pickle
import re
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from audio import RATE, load
from bank import compare as match, effects, song
from contents import objects, stages
from disc import build, chevoz, image, mednafen, symbol, tools
from engine import DISPLAY, art, placed, sizes, layout, page, pages, translate
from pack import pack
from scene import Genesis, Mars, chunks

OUT, SONGS = Path('build/play'), ('01', '02', '03', '04', '05', '06', '07', '09', '0d', '0e', '13', '1a', '1b', '1d', '20', '29')
BOSSES = {0: 'boss-00', 1: 'boss-10', 2: 'boss-20', 3: 'boss-30', 4: 'boss-40'}          # made with SCENE=3600 python3 tools/tours.py boss-00 ..., and the same as early-00 ... with SCENE=1640
STATES = {0: 'act-01', 1: 'act-11', 2: 'act-21', 3: 'act-31', 4: 'act-41', 5: 'act-51', 6: 'act-61', 7: 'end-01', 11: 'bonus-01', 16: 'front-250', 17: 'front-900', 21: 'front-28', 25: 'front-48', 28: 'front-60', 29: 'front-68'}      # 11: the bonus stage, made with SCENE=1500 python3 tools/tours.py bonus-01. From 16 on a mode that is not a stage, docs/front.md
FRONT = {16: {0x30, 0x51}, 17: {0x15, 0x16, 0x19, 0x54, 0x55, 0x6C}, 21: {0x71}, 25: {0x30, 0x50, 0x51}, 28: {0x50}, 29: {0x50}}         # their groups of pictures
POSES = {0: 91, 1: 112, 2: 112, 3: 124, 4: 110, 5: 45, 6: 44, 7: 105}      # how the World Entrance shows the characters nobody plays
FIELDS = '''magic pal done status passes crc worst_us worst_at fields unfinished outside lost lost_count unknown no_art loads starts sounds songs pads late wanted streamed song_wait song_dropped'''.split()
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


def pictures(rom, hits):
    """Lists and textures for each zone, and for each character: group n and its small parts n + 8."""
    items = {}
    for z, name in STATES.items():
        state = chunks((Path('build')/name/'scene.state').read_bytes())
        m = Mars(state, rom)
        place = lambda g: m.long(0x6003614 + 4 * g) >> 24
        groups = FRONT[z] if z in FRONT else {g for g in range(16, 114) if z < 11 and place(g) == 6} | {int(l[2:], 16) for h in (hits if z == 7 else hits[-1:] if z == 11 else hits[z:z + 1]) for l in h if l[0] == ('H' if z == 7 else 'G')}
        if z == 1: groups.discard(0x39)         # an enemy the game unpacks but never draws: no code names the group. The disc counts it in no_art if that is wrong
        groups.discard(0x40)                    # title cards: of the six names only the zone's own
        names = {(0x40, n) for n in (0, 1, 2, 3, 4, 5, 6, 7, 13, 14, 15, (8, 12, 10, 11, 9, 16, 16)[z])} if z < 7 else set()
        own = []                                # unpacked for the boss. Some use the same place one after the other, so the earlier recording goes first
        for name in (BOSSES[z].replace('boss', 'early'), BOSSES[z]) if z in BOSSES else ():
            path = Path('build')/name/'scene.state'
            if not path.exists(): continue      # nothing is unpacked in zone 2
            boss = Mars(chunks(path.read_bytes()), rom)
            own.append((boss, {g for g in groups if g > 15 and place(g) == 2 and boss.long(0x6003614 + 4 * g) >> 24 == 6}))
            groups -= own[-1][1]
        if z == 17:                             # Metal Sonic is unpacked with other colours after the first recording
            own.append((Mars(chunks(Path('build/front-1700/scene.state').read_bytes()), rom), {0x16}))
            wall = Mars(chunks(Path('build/front-60/scene.state').read_bytes()), rom)
            wall.mode = m.mode                  # front or behind is told against the one layout
            own.append((wall, {0x50}))      # the wall of the sound test, which comes with the options
            groups = groups - {0x16}
        rows, (stay, pics) = art(m, DISPLAY | {p for g in groups if g > 15 and place(g) in (2, 6) for p in numbers(m, g)} | (set(POSES.items()) if z == 7 else {tuple(int(v, 16) for v in l.split()[1:]) for l in Path('build/hit/front.txt').read_text().splitlines() if l[0] == 'X'} if z == 25 else set()), 233 * 1024)      # what saturn/engine/picture.c has from ART on
        parts = [pics]                          # then the title card, and the boss, which only act 5 loads
        for boss, its in [(m, names)] + own:
            extra = its if its is names else {p for g in its for p in numbers(boss, g)}
            late, (_, more) = placed(boss, extra, extra)
            rows += b''.join(late[i:i + 12] + struct.pack('>I', struct.unpack_from('>I', late, i + 12)[0] + len(pics)) for i in range(0, len(late), 16))
            pics += more
            parts.append(more)
            if its is names: continue
            big = [(f'{g:x}', n, size) for (g, n), size in sizes(late) if size > 23808]
            print(f'zone {z}: {len(late) // 16} of a boss, groups {[f"{g:x}" for g in sorted(its)]}, {len(more):,} bytes', f', TOO LARGE {big}' if big else '')
        print(f'zone {z}: {len(rows) // 16} pictures, {len(stay):,} and {len(pics):,} bytes')
        items |= {f'A_{z:02X}': rows, f'L_{z:02X}': layout(m, Genesis(state), rows), f'S_{z:02X}': stay or bytes(16), f'P_{z:02X}': b''.join(parts) or bytes(16) if z in FRONT else parts[0]}
        if names: items[f'C_{z:02X}'] = parts[1]
        if any(parts[2:]) and z not in FRONT: items[f'X_{z:02X}'] = b''.join(parts[2:])
    m = Mars(chunks((Path('build')/STATES[0]/'scene.state').read_bytes()), rom)      # an act's: in the menus front and behind change places
    m.sdram = m.sdram[:0x4B00] + bytes([18] * 16) + m.sdram[0x4B10:]           # as if each were the first of the two, then without that place
    for n in range(8):
        items[f'K_{n:02X}'], (_, pics) = art(m, {p for g in (n, n + 8) for p in numbers(m, g)})
        if not all(items[f'K_{n:02X}'][2::16][i] & 1 for i in range(len(items[f'K_{n:02X}']) // 16)): raise SystemExit(f'character {n}: pictures behind the planes')      # no memory check sees that
        items[f'T_{n:02X}'] = bytes(c and (c - 18) & 255 for c in pics)
    cast = sorted((-(-len(items[f'T_{n:02X}']) // 2048) * 2048 for n in range(8)), reverse=True)
    for z in STATES:
        need = sum(len(items.get(f'{k}_{z:02X}', b'')) for k in 'PCX') + 2047 + cast[0] + cast[1]
        if len(items[f'A_{z:02X}']) > 10240 or need > 704 * 1024: raise SystemExit(f'zone {z}: too much for rows or PICTURES in saturn/play/main.c: {need:,} bytes')
    print('characters', *(f'{len(items[f"T_{n:02X}"]):,}' for n in range(8)), 'bytes')
    return items


def paged(rom, used): return struct.pack(f'>{len(used) + 1}I', len(used), *used).ljust(2048, b'\0') + b''.join(page(rom, p) for p in used)


def sound(what, make):
    kept = OUT/f'sound-{what}'              # takes minutes, so it is kept until tools/bank.py changes
    if not kept.exists() or kept.stat().st_mtime < Path('tools/bank.py').stat().st_mtime: kept.write_bytes(pickle.dumps(make()))
    return pickle.loads(kept.read_bytes())


def near(hits, room):
    """The pages that the hits need, and as many of those next to them as fit, nearest first: something a cover run did not reach may lie there."""
    used = pages(hits, 'D')
    lines = sorted(int(l[2:], 16) - 0x880000 for l in hits if l[0] == 'D')
    far = {}
    for a in lines:
        for p, d in ((a // 2048 - 1, a % 2048), (a // 2048 + 1, 2032 - a % 2048)):
            if 0 <= p < 0x300: far[p] = min(d, far.get(p, d))
    return used, sorted(far.keys() - set(used), key=lambda p: (far[p], p))[:max(room - len(used), 0)]


def make():
    OUT.mkdir(parents=True, exist_ok=True)
    rom, items = Path('local/ju.32x').read_bytes(), {}
    hits = [set(Path(f'build/hit/zone{z}.txt').read_text().splitlines()) for z in range(7)]
    hits += [{{'U': 'F', 'V': 'D'}[l[0]] + l[1:] for l in Path('build/hit/front.txt').read_text().splitlines() if l[0] in 'UV'}, set(Path('build/hit/bonus.txt').read_text().splitlines())]      # after the zones what runs outside the stages, 0x10 in the pack, and the bonus stage, 0x0B
    loaded = [near(h, 124 + 16) for h in hits[:8]]                             # PAGES and MORE in saturn/play/main.c
    for z, h in enumerate(hits[:5]): items[f'R_{z:02X}'] = paged(rom, sorted(set(pages(Path(f'build/hit/bonus{z}.txt').read_text().splitlines(), 'R')) - set(sum(loaded[z], []))))      # what the way back from the bonus stage reads
    items |= pictures(rom, hits)
    with open('build/music/songs.csv') as f: rows = {r[0]: r for r in csv.reader(f)}
    for n in SONGS: items[f'W_{n.upper()}'], items[f'N_{n.upper()}'] = sound(f'song-{n}', lambda: song(n, *map(int, rows[n][1:])))[:2]
    items['HEAD'] = struct.pack('>42I', *(sound(f'song-{n}', None)[2]['head'] if n in SONGS else 0 for n in (f'{i:02x}' for i in range(42))))
    items['FX_W'], items['FX_D'] = sound('effects', lambda: effects()[:2])
    translate(OUT, *hits)
    items['G_0B'] = paged(rom, sum(near(hits.pop(), 33), []))
    if len(items['P_0B']) > 102 * 1024 or len(items['G_0B']) > 68 * 1024: raise SystemExit('the bonus stage is too large for its places in saturn/play/main.c')
    for n, h in enumerate(hits):
        z, all_pages = n if n < 7 else 16, sum(loaded[n], [])
        items[f'G_{z:02X}'], items[f'E_{z:02X}'] = paged(rom, all_pages[:124]), paged(rom, all_pages[124:])
        print(f'zone {z}: {len(loaded[n][0])} pages and {len(loaded[n][1])} next to them')
        if len(all_pages) > 124 + 16: raise SystemExit(f'zone {z}: more pages than MORE in saturn/play/main.c')
        items[f'O_{z:02X}'] = paged(rom, sorted(set(pages(h, 'L')) - set(all_pages)))
    print(', '.join(f'{k} {len(v):,}' for k, v in items.items()), 'bytes')
    return items


def blocks(d):
    """What only one or two zones run, linked for its place in the program."""
    gcc, at = [tools()[0]/'bin/sh2eb-elf-gcc', '-m2', '-O2', '-w'], 0x06000000 + symbol('zone_code', d/'symbols.txt')
    low = next(int(l.split()[0], 16) for l in (d/'symbols.txt').read_text().splitlines() if re.search(r' _pictures\b', l) and l.startswith('002'))
    for n in range(9): (OUT/f'block-{n}.ld').write_text(f'SECTIONS {{ .text {at if n < 8 else low + 172 * 1024:#x} : {{ KEEP(*(.head)) *(.text* .rodata* .data* .bss* COMMON) }} /DISCARD/ : {{ *(*) }} }}')
    def one(z):
        subprocess.run([*gcc, '-DM68C_PAGES', '-DSLOW=', '-Itools', '-c', OUT/f'code-{z}.c', '-o', OUT/f'block-{z}.o'], check=True)
        subprocess.run([*gcc, '-nostdlib', '-nostartfiles', '-T', OUT/f'block-{z}.ld', f'-Wl,-R,{d}/play.elf', OUT/f'block-{z}.o', '-lgcc', '-o', OUT/f'block-{z}.elf'], check=True)
        subprocess.run([tools()[0]/'bin/sh2eb-elf-objcopy', '-O', 'binary', OUT/f'block-{z}.elf', OUT/f'block-{z}.bin'], check=True)
        return (OUT/f'block-{z}.bin').read_bytes()
    with ThreadPoolExecutor(6) as pool: made = {f'B_{z if z < 7 else {7: 16, 8: 11}[z]:02X}': b for z, b in enumerate(pool.map(one, range(9)))}      # the last is the bonus stage's, at BONUS_CODE in saturn/play/main.c
    print('blocks', *(f'{len(b):,}' for b in made.values()), 'bytes')
    if max(map(len, made.values())) > 150 * 1024 - 2047: raise SystemExit('a block is larger than BLOCK in saturn/play/main.c')
    return made


def disc(items, region, log=None, won=0):
    """Both programs, each with the other one in its pack. With log the special stage has recorded buttons too, and won is its result."""
    import tunnel
    media, run = OUT/'media', Path('build/x2').resolve()
    media.mkdir(exist_ok=True)
    if not disc.courses: disc.courses = tunnel.courses(run)
    pads = [int(line, 16) for line in (run/'pads.txt').read_text().split()]
    test = [('TEST', struct.pack(f'>{len(pads) + 3}I', 1 << 30, 0, 1 | won << 1, *pads))] if log else []
    special = image(build('special', region, MEDIA=tunnel.media(run, disc.courses[0], disc.courses[1] + test)), 'special')
    def made(more, game=b'-'):
        (media/'PLAY.PAK').write_bytes(pack(list((items | {'SPEC': special} | more).items()) + ([('TEST', log)] if log else []), SLOT, 2))
        (media/'SPECIAL.PAK').write_bytes(tunnel.media(run, disc.courses[0], [*disc.courses[1], *test, ('GAME', game)]).joinpath('SPECIAL.PAK').read_bytes())
        return build('play', region, MEDIA=media, CODE=OUT/'code.c')
    more = blocks(made({}))                     # the program first, the blocks call into it
    d = made(more)
    game = image(d, 'play')
    print(f'programs to start: game {len(game):,}, special stage {len(special):,} bytes')
    return made(more, game)


disc.courses = None


def host(passes, seed, zone=0, act=1, who='10,8', goal=(0, 0), won=0, start=0):
    """Made-up buttons for both pads, and the CRC of the memory they lead to."""
    print(subprocess.run(['build/m68c_check', 'local/ju.32x', os.devnull, os.devnull], check=True, capture_output=True, text=True,
                         env=dict(os.environ, BOOT=f'18,{zone},{act}', PAIR=who, KEEP='-1', GOAL='{},{}'.format(*goal), WON=str(won), START=str(start), ROAM=f'{seed},{passes}', LOG=str(OUT/'log'))).stdout.strip().replace('\n', ', '))
    log = (OUT/'log').read_bytes()
    return struct.pack('>I', passes) + log[-4:] + bytes([zone, act, *(int(w, 16) for w in who.split(','))]) + struct.pack('>2H', *goal) + log[:-4], int.from_bytes(log[-4:], 'big')


def report(name, data, passes, crc):
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, data)))
    good = r['magic'] == 0x4B43504C and r['done'] and not r['status'] and (r['passes'], r['crc']) == (passes, crc) and not r['lost_count'] and not r['unknown']
    print(f'{name}: {"equal to the host" if good else f"FAILED, wanted crc {crc:x}"}, ' + ', '.join(f'{k} {v:x}' if k in ('lost', 'songs', 'crc', 'wanted') else f'{k} {v}' for k, v in r.items() if k != 'magic'))
    return good, f'{r["songs"] & 255:02x}'


def heard(number):
    """The first seconds of the last song loaded against the original's. The effects of the run play over it."""
    got = np.array(load(OUT/'play.wav'), float).mean(0)
    loud = np.abs(got) > .01
    start = len(got) - 1 - np.argmax(np.convolve(~loud[::-1], np.ones(RATE), 'valid') == RATE)      # after the last quiet second, which is loading
    want = np.array(load(f'build/music/{number}.wav'), float).mean(0)
    # It starts up to two seconds after the picture, when enough of it is read. match itself allows a fifth of a second.
    score, bands, lag = max((match(got[start + late * RATE // 4:][:8 * RATE], want[:8 * RATE]) for late in range(9)), key=lambda m: m[0])
    print(f'song {number}: match {score:.3f}, dB by band', *(f'{v:+.1f}' for v in bands), f'peak {np.abs(got[start:]).max():.2f}')
    return score > .8


def live(d):
    """Through the emulator's controllers: pad 1 presses Start from the title to a new game, then it runs right and jumps, pad 2 holds left."""
    pads, at = OUT/'pads.json', 4200
    steps = [(f + k, 0xFF if k else 0xF7, 0xFF) for f in (1800, 2000, 2200, 2700) for k in (0, 6)]        # skips the introduction, opens the menu, Scenario Quest, Play
    steps += [(at, 0x7F, 0xBF), (at + 200, 0x7D, 0xBF), (at + 215, 0x7F, 0xBF), (at + 400, 0xFF, 0xFF)]
    pads.write_text(json.dumps([{'frame': f, 'set': {'peripheral1': 'pad', 'pad1a': a, 'peripheral2': 'pad', 'pad2a': b}} for f, a, b in steps]))
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, chevoz(d, 'play', at + 500, '--input', pads, '--png', OUT/'live.png'))))
    print(f'live pads: status {r["status"]}, {r["passes"]} passes, buttons seen {r["pads"]:04x}, lost {r["lost_count"]}, {r["starts"]} modes, worst {r["worst_us"]} us')
    return not r['status'] and r['pads'] == 0xA804 and r['starts'] == 4 and not r['lost_count']


RINGS = (36960, 520), (37952, 868), (35008, 360), (35616, 484), (36708, 520)       # the special stage's ring in act 1 of each zone, see game_goal


def ring(items, zone, won):
    """Through the ring into the special stage, recorded buttons there until course 4 is over, and on in the World Entrance."""
    passes = 2600
    log, crc = host(passes, 1, zone, goal=RINGS[zone], won=won)
    d = disc(items, 'ntsc', log, won)
    name = f'zone {zone}, special stage {"won" if won else "lost"}'
    good = report(f'{name}, Chevoz', chevoz(d, 'play', 9000, '--png', OUT/f'ring-{zone}{won}.png'), passes, crc)[0]
    return report(f'{name}, Mednafen', mednafen(d, 'play', 'ntsc', FORMAT, 190), passes, crc)[0] and good


BONUS = {0: (4, 1, 33088, 1856), 1: (1, 1, 33528, 840), 2: (1, 1, 33856, 2096), 3: (3, 2, 33984, 1832), 4: (1, 1, 32960, 1264)}       # seed, with which it is over before pass 2,500, act and a big ring in it, 60 rings


def bonus(items, zone, passes=3000):
    """From an act into the bonus stage and back, with recorded buttons."""
    seed, act, *goal = BONUS[zone]
    log, crc = host(passes, seed, zone, act, goal=goal)
    d = disc(items, 'ntsc', log)
    good = report(f'zone {zone}, bonus stage, Chevoz', chevoz(d, 'play', passes + 3000, '--png', OUT/f'bonus-{zone}.png'), passes, crc)[0]
    return report(f'zone {zone}, bonus stage, Mednafen', mednafen(d, 'play', 'ntsc', FORMAT, 60 + passes // 30), passes, crc)[0] and good


def boss(items, zone, passes=1700):
    """The boss of act 5: both players are held at its object."""
    lists = next(t for z, a, t in stages(Path('local/ju.32x').read_bytes()) if (z, a) == (zone, 5))
    x, y = next((x, y) for x, y, kind, *_ in objects(Path('local/ju.32x').read_bytes(), lists[0]) if kind == 0x274)
    log, crc = host(passes, 3, zone, 5, goal=(x, y - 8))
    d = disc(items, 'ntsc', log)
    good = report(f'zone {zone}, boss, Chevoz', chevoz(d, 'play', passes + 2400, '--png', OUT/f'boss-{zone}.png'), passes, crc)[0]
    return report(f'zone {zone}, boss, Mednafen', mednafen(d, 'play', 'ntsc', FORMAT, 60 + passes // 15), passes, crc)[0] and good


def pause(items, zone, passes=1700):
    """Start every 97 passes, so half of them are a pause. It ends in one, for the picture."""
    log, crc = host(passes, 3, zone, start=97)
    d = disc(items, 'ntsc', log)
    good = report(f'zone {zone}, pauses, Chevoz', chevoz(d, 'play', passes + 2400, '--png', OUT/f'pause-{zone}.png', '--audio', OUT/'pause.wav'), passes, crc)[0]
    return report(f'zone {zone}, pauses, Mednafen', mednafen(d, 'play', 'ntsc', FORMAT, 60 + passes // 15), passes, crc)[0] and good


def idle(items, passes, zone=None, start=0):
    """Without a button, from the SEGA screen on or in act 1 of a zone. Title and demo take turns, all five demos need 21,922 passes. An act is over after 36,000.
    With start: made-up buttons from the SEGA screen on, and Start every so many passes, which leads through the menus."""
    stage = zone is not None
    name = f'idle {zone}' if stage else f'menus {start}' if start else 'front'
    boot = dict(BOOT=f'18,{zone},1', PAIR='10,8', KEEP=str(zone)) if stage else dict(BOOT='0,7,5', KEEP='-1')
    print(subprocess.run(['build/m68c_check', 'local/ju.32x', os.devnull, os.devnull], check=True, capture_output=True, text=True,
                         env=dict(os.environ, **boot, **({'START': str(start)} if start else {'IDLE': '1'}), ROAM=f'1,{passes}', LOG=str(OUT/'log'))).stdout.strip().replace('\n', ', '))
    log = (OUT/'log').read_bytes()
    crc = int.from_bytes(log[-4:], 'big')
    d = disc(items, 'ntsc', struct.pack('>2I4B2H', passes, crc, zone if stage else 7, 1 if stage else 255, 0x10 if stage else 0, 8 if stage else 0, 0, 0) + (log[:-4] if start else b''))
    good = report(f'{name}, Chevoz', chevoz(d, 'play', passes * 5 // 4 + 2400, '--png', OUT/'front.png', '--audio', OUT/'front.wav'), passes, crc)[0]
    return report(f'{name}, Mednafen', mednafen(d, 'play', 'ntsc', FORMAT, 60 + passes // 15), passes, crc)[0] and good


def main():
    if '--front' in sys.argv: return not idle(make(), int(sys.argv[sys.argv.index('--front') + 1]))
    if '--menus' in sys.argv:
        items = make()
        return not all([idle(items, 6000, start=int(n)) for n in sys.argv[sys.argv.index('--menus') + 1:] or (400, 500)])
    if '--idle' in sys.argv:
        items = make()
        return not all([idle(items, 5000, int(z)) for z in sys.argv[sys.argv.index('--idle') + 1:] or range(5)])
    if '--pause' in sys.argv:
        items = make()
        return not all([pause(items, z) for z in map(int, sys.argv[sys.argv.index('--pause') + 1:] or '01234')])
    if '--boss' in sys.argv:
        items = make()
        return not all([boss(items, z) for z in map(int, sys.argv[sys.argv.index('--boss') + 1:] or '01234')])
    if '--bonus' in sys.argv:
        items = make()
        return not all([bonus(items, z) for z in map(int, sys.argv[sys.argv.index('--bonus') + 1:] or '01234')])
    if '--ring' in sys.argv:
        items = make()
        return not all([ring(items, z, z & 1) for z in map(int, sys.argv[sys.argv.index('--ring') + 1:] or '01234')])
    numbers = [int(a) for a in sys.argv[1:] if a != '--pal']
    passes, seed = numbers + [3000, 1][len(numbers):]
    items, good = make(), True
    log, crc = host(passes, seed)
    regions = ['ntsc'] + ['pal'] * ('--pal' in sys.argv)
    for region in regions:
        d = disc(items, region, log)
        if region == 'ntsc':
            equal, number = report('Chevoz ntsc', chevoz(d, 'play', 2400 + passes * 5 // 4, '--png', OUT/'end.png', '--audio', OUT/'play.wav'), passes, crc)
            good &= equal and heard(number)
        good &= report(f'Mednafen {region}', mednafen(d, 'play', region, FORMAT, 60 + passes // 15), passes, crc)[0]
    good &= live(disc(items, 'ntsc'))
    for region in regions[1:] + ['any']: disc(items, region)
    return not good


if __name__ == '__main__':
    sys.exit(main())
