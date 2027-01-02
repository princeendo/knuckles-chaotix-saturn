"""Check tools/sh2.c, the special stage's 3D program on the host, against a recording of the original. Needs
POLYGONS=1 SCENE=1100 MODE=885850 sh tools/trace.sh ju tests/special.txt x2 1900
The recording's messages with the buttons go in, and every picture's polygons must come out in the same order with the same corners. Then again from the memory
that tools/course.py prepares for the Saturn, with the system's area out of bounds.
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
FIELDS = 'magic pal done status pictures memory polygons count sum_us worst_us worst_at late most lost sprites other unpacked outlines between dropped slowest'.split()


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
        for course in map(int, sys.argv[sys.argv.index('--saturn') + 1:] or '0'):
            prepare('local/ju.32x', course, 0, run/'course.bin')
            bad |= saturn(run, course, count)
    return bad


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


def saturn(run, number, count):
    from disc import build, chevoz, mednafen
    from pack import pack
    end, course = run/'end.bin', (run/'course.bin').read_bytes()
    p = subprocess.run(['build/sh2', 'local/ju.32x', run/'pads.txt', str(number), '0', str(count)], cwd=ROOT, capture_output=True, text=True, check=True, env=dict(os.environ, LOAD=str(run/'course.bin'), SAVE=str(end), SHOW=str(run/'end.frame'), ALL='1'))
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
    media = ROOT/'build/special'
    media.mkdir(exist_ok=True)
    pads = [int(line, 16) for line in (run/'pads.txt').read_text().split()]
    (media/'SPECIAL.PAK').write_bytes(pack([('PLAN', planes(run, (ROOT/'local/ju.32x').read_bytes())), ('PADS', struct.pack(f'>{count + 1}I', count, *pads)), ('COLR', course[0x40000:]), ('COUR', course[0x1000:0x40000])], 512 * 1024))
    bad = False
    for region, run_it in (('ntsc', 'chevoz'), ('ntsc', 'mednafen'), ('pal', 'mednafen')):
        d = build('special', region, MEDIA=media)
        raw = chevoz(d, 'special', count * 3 + 1500, '--png', run/'saturn.png') if run_it == 'chevoz' else mednafen(d, 'special', region, f'>{len(FIELDS)}I', count // 5 + 40)
        r = dict(zip(FIELDS, struct.unpack_from(f'>{len(FIELDS)}I', raw)))
        wrong = [f'{k} {r[k]:x} not {v:x}' for k, v in want.items() if r[k] != v]
        bad |= bool(wrong)
        if run_it == 'chevoz': picture(run, course[0x40000:])
        print(f"course {number}, {run_it} {region}: {wrong or 'memory, polygons and outlines equal'}; {r['pictures']} pictures, {r['sum_us'] / max(r['pictures'], 1) / 1000:.1f} ms each, most {r['worst_us'] / 1000:.1f} at {r['worst_at']}, late {r['late']}, commands up to {r['most']}, sprites {r['sprites']}, pictures unpacked {r['unpacked']}, between {r['between']} less {r['dropped']}, slowest drawing {r['slowest']} lines")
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
