"""Check tools/sh2.c, the special stage's 3D program on the host, against a recording of the original. Needs
POLYGONS=1 SCENE=1100 MODE=885850 sh tools/trace.sh ju tests/special.txt x2 1900
The recording's messages with the buttons go in, and every picture's polygons must come out in the same order with the same corners. Then again from the memory
that tools/course.py prepares for the Saturn, with the system's area out of bounds.
--ends: course 4 to the program's own end, lost and won, with the page after it.
--pal: the runs on Saturn also in Mednafen as PAL. Before --saturn.
--live: a disc with all courses and live pads in build/special-any, checked in Chevoz with buttons through the emulator's pad.
--saturn [COURSE ...]: also saturn/special with the memory of these courses and the same buttons, in Chevoz and Mednafen. Needs JANUS_ROOT. Memory after the last picture and
the polygons must be the host's."""
import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

from course import prepare

ROOT, FIRST = Path(__file__).resolve().parents[1], 436          # the frame whose buttons the first picture uses
FIELDS = 'magic pal done status pictures memory polygons count sum_us worst_us worst_at late most lost sprites other unpacked outlines between dropped slowest course over pads sounds'.split()


def pictures(text):
    now, out = [], []
    for line in text.splitlines():
        value = line.split(',', 1)[1]
        if value == 'shown': out.append(now); now = []
        else: now.append(value)
    return [p for p in out if len(p) > 20]          # without empty ones, and one that is half loaded


def main():
    run = ROOT/'build/x2'
    sent = {}
    for line in (run/'events.csv').open():
        f = line.split(',')
        if f[4] == 'a15122' and f[2] == '0': sent[int(f[0])] = f[5]
    count = (max(sent) - FIRST) // 2 - 4
    (run/'pads.txt').write_text('\n'.join(sent.get(FIRST + 2 * n, '0') for n in range(count)))
    subprocess.run(['cc', '-O2', '-w', 'tools/sh2.c', '-o', 'build/sh2'], cwd=ROOT, check=True)
    prepare('local/ju.32x', 0, 0, run/'course.bin')
    theirs = pictures((run/'polygons.csv').read_text())
    bad = compare('original', theirs, run, count, {}) | compare('prepared', theirs, run, count, {'LOAD': str(run/'course.bin')})
    if '--saturn' in sys.argv:
        for course in map(int, sys.argv[sys.argv.index('--saturn') + 1:] or ('' if '--ends' in sys.argv else '0')):
            prepare('local/ju.32x', course, 0, run/'course.bin')
            bad |= saturn(run, course, count)
    if '--ends' in sys.argv:                        # course 4 is over after 675 pictures of this run
        prepare('local/ju.32x', 4, 0, run/'course.bin')
        for end in 1, 3: bad |= saturn(run, 4, 5000, end)
    if '--live' in sys.argv: bad |= live(run)
    return bad


def courses(run):
    """All twelve, with Knuckles, and what differs with each other character. That is the same in every course."""
    out, more = [], []
    def made(course, who):
        prepare('local/ju.32x', course, who, run/'course.bin')
        return (run/'course.bin').read_bytes()
    for n in range(12): out.append((n, made(n, 0)))
    base = out[0][1]
    for who in range(1, 8):
        m, data = made(0, who), b''
        differ = [i for i in range(0, len(m), 4) if m[i:i + 4] != base[i:i + 4]]
        starts = [i for k, i in enumerate(differ) if not k or i - differ[k - 1] > 32]
        for k, i in enumerate(starts):
            end = max(d for d in differ if d >= i and (k + 1 == len(starts) or d < starts[k + 1])) + 4
            data += struct.pack('>2I', 0x6000000 + i, end - i) + m[i:end]
        more.append((f'I_{who:02X}', data + bytes(8)))
        other = bytearray(out[11][1])
        for i in differ: other[i:i + 4] = m[i:i + 4]
        if bytes(other) != made(11, who): raise SystemExit(f'character {who} is not the same in course 11')
    return out, more


def live(run):
    """Right, left, a jump, pause and on again, then nothing until the course is over and starts again."""
    import json
    from disc import build, chevoz
    files, pads, at = media(run, *courses(run)), run/'pads.json', 1500
    steps = [(at, 0x7F, 0xFF), (at + 60, 0xBF, 0xFF), (at + 120, 0xFD, 0xFF), (at + 130, 0xFF, 0xFF), (at + 200, 0xF7, 0xFF), (at + 210, 0xFF, 0xFF), (at + 400, 0xF7, 0xFF), (at + 410, 0xFF, 0xFF)]
    pads.write_text(json.dumps([{'frame': f, 'set': {'peripheral1': 'pad', 'pad1a': a, 'pad1b': b}} for f, a, b in steps]))
    good = True
    for name, frames, want in (('pads', at + 600, {'pads': 0xAC, 'over': 0}), ('again', 16000, {'pads': 0xAC, 'over': 1})):
        r = dict(zip(FIELDS, struct.unpack_from(f'>{len(FIELDS)}I', chevoz(build('special', 'ntsc', MEDIA=files), 'special', frames, '--input', pads, '--png', run/f'live-{name}.png', '--audio', run/f'live-{name}.wav'))))
        ok = not r['status'] and not r['lost'] and not r['other'] and all(r[k] == v for k, v in want.items())
        good &= ok
        print(f'live {name}: {"good" if ok else "FAILED"}', *(f'{k} {v:x}' if k == 'pads' else f'{k} {v}' for k, v in r.items() if k not in ('magic', 'memory', 'polygons', 'count')))
    build('special', 'any', MEDIA=files)
    return not good


def picture(run, colours):
    """The last picture against the one that the original's own drawing left on the host. Dots that are 0 there show the planes behind."""
    from scene import png
    frame, ours = (run/'end.frame').read_bytes(), png(run/'saturn.png')
    rgb = [tuple((c >> s & 31) for s in (0, 5, 10)) for c in struct.unpack('>256H', colours)]
    theirs = lambda x, y: frame[0x200 + 512 * y + x]
    drawn = [(x, y) for y in range(4, 220) for x in range(16, 304) if theirs(x, y)]
    bad = [(x, y) for x, y in drawn if tuple(c >> 3 for c in ours[y][x]) != rgb[theirs(x, y)]]
    far = [(x, y) for x, y in bad if tuple(c >> 3 for c in ours[y][x]) not in {rgb[theirs(u, v)] for u in range(x - 1, x + 2) for v in range(y - 1, y + 2)}]
    print(f'last picture: {len(bad)} of {len(drawn)} dots differ, {len(far)} of them from every neighbour too')


def planes(run, rom):
    """struct planes of saturn/special/planes.h: cells and maps from the recording, tables from the cartridge."""
    from scene import chunks, swap
    vram = swap(chunks((run/'scene.state').read_bytes())[3])
    out = vram[:0xC000]
    for base in (0xC000, 0xE000):
        rows = [[(n >> 12 & 1) << 31 | (n >> 11 & 1) << 30 | (n >> 13 & 3) << 16 | n & 0x7FF for n in struct.unpack_from('>32H', vram, base + 64 * y)] for y in range(32)]
        out += b''.join(struct.pack('>64I', *row, *row) for row in rows * 2)
    return out + rom[0x5AA2:0x5B22] + rom[0x7575C:0x7595C] + rom[0x227B7E:0x227EE4] + bytes(2)


def sounds():
    """The stage's song and all effects, see tools/bank.py."""
    import csv
    from bank import effects, song
    from play import OUT, sound
    with open('build/music/songs.csv') as f: row = next(r for r in csv.reader(f) if r[0] == '14')
    if not (OUT/'sound-song-14').exists() and not (ROOT/'build/n-14/sound.csv').exists():
        from music import capture
        capture(0x14)
    samples, notes = sound('song-14', lambda: song('14', *map(int, row[1:])))[:2]
    fx, table = sound('effects', lambda: effects()[:2])
    return [('W_14', samples), ('N_14', notes), ('FX_W', fx), ('FX_D', table)]


def media(run, courses, more=()):
    """SPECIAL.PAK. courses: number and what tools/course.py made."""
    from pack import pack
    out = ROOT/'build/special'
    out.mkdir(exist_ok=True)
    items = [('PLAN', planes(run, (ROOT/'local/ju.32x').read_bytes())), ('PAGE', (run/'result.bin').read_bytes()), *sounds(), *more]
    for n, course in courses: items += [(f'P_{n:02X}', course[0x40000:]), (f'C_{n:02X}', course[0x1000:0x40000])]
    (out/'SPECIAL.PAK').write_bytes(pack(items, 512 * 1024))
    return out


def saturn(run, number, count, through=0):
    """through: 1 on after the course is over, until the program comes back, 3 the same as if the course was won.""" 
    from disc import build, chevoz, mednafen
    end, course = run/'end.bin', (run/'course.bin').read_bytes()
    p = subprocess.run(['build/sh2', 'local/ju.32x', run/'pads.txt', str(number), '0', str(count)], cwd=ROOT, capture_output=True, text=True, check=True, env=dict(os.environ, LOAD=str(run/'course.bin'), SAVE=str(end), SHOW=str(run/'end.frame'), ALL='1', END=str(through), RESULT=str(run/'result.bin')))
    polygons = lines = outlines = 0
    for line in p.stdout.splitlines():
        if 'sprite' in line or 'shown' in line: continue
        outline = 'lines' in line
        _, colour, *c = map(int, line.replace('lines,', '').split(','))
        lines += not outline
        outlines += outline
        polygons = polygons * 31 + colour
        for x, y in zip(c[::2], c[1::2]): polygons = polygons * 31 + ((x & 0xFFFF) << 16 | y & 0xFFFF)
    m = end.read_bytes()
    want = {'done': 1, 'status': 0, 'pictures': min(count, len(p.stderr.splitlines()) + 1),       # fewer when the course is over
             'memory': zlib.crc32(m[0x8000:0x3A900], zlib.crc32(m[0x3800:0x3900])), 'polygons': polygons & 0xFFFFFFFF, 'count': lines, 'outlines': outlines, 'lost': 0, 'other': 0}
    pads = [int(line, 16) for line in (run/'pads.txt').read_text().split()]
    pads += [0] * (min(count, 1200) - len(pads))
    files = media(run, [(number, course)], [('TEST', struct.pack(f'>{len(pads) + 3}I', count, number, through, *pads))])
    bad = False
    for region, run_it in (('ntsc', 'chevoz'), ('ntsc', 'mednafen'), *[('pal', 'mednafen')] * ('--pal' in sys.argv)):
        d = build('special', region, MEDIA=files)
        raw = chevoz(d, 'special', min(count, 1200) * 3 + 1500, '--png', run/'saturn.png') if run_it == 'chevoz' else mednafen(d, 'special', region, f'>{len(FIELDS)}I', min(count, 1200) // 5 + 40)
        r = dict(zip(FIELDS, struct.unpack_from(f'>{len(FIELDS)}I', raw)))
        wrong = [f'{k} {r[k]:x} not {v:x}' for k, v in want.items() if r[k] != v]
        bad |= bool(wrong)
        if run_it == 'chevoz': picture(run, course[0x40000:])
        print(f"course {number}, {run_it} {region}: {wrong or 'memory, polygons and outlines equal'}; {r['pictures']} pictures, {r['sum_us'] / max(r['pictures'], 1) / 1000:.1f} ms each, most {r['worst_us'] / 1000:.1f} at {r['worst_at']}, late {r['late']}, commands up to {r['most']}, sprites {r['sprites']}, pictures unpacked {r['unpacked']}, between {r['between']} less {r['dropped']}, slowest drawing {r['slowest']} lines, sounds {r['sounds']}")
    return bad


def compare(name, theirs, run, count, options):
    p = subprocess.run(['build/sh2', 'local/ju.32x', run/'pads.txt', '0', '0', str(count)], cwd=ROOT, capture_output=True, text=True, check=True, env=dict(os.environ, **options))
    ours = pictures(p.stdout)
    same = 0
    while same < min(len(theirs), len(ours)) and theirs[same] == ours[same]: same += 1
    costs = sorted(int(line.split()[1]) for line in p.stderr.splitlines())
    print(f'{name}: {same} of {len(ours)} pictures equal from the first on, {sum(map(len, ours))} polygons; instructions in a picture: median {costs[len(costs) // 2]}, most {costs[-1]}')
    return same != len(ours)


if __name__ == '__main__':
    sys.exit(main())
