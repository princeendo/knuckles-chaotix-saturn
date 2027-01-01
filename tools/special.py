"""Draw pictures of the original's special stage on Saturn: its own clipped polygons as VDP1 commands, on the disc of tools/scene.py.
Needs JANUS_ROOT and build/x1-FRAME/ made with
POLYGONS=1 SCENE=FRAME MODE=885850 sh tools/trace.sh ju tests/special.txt x1-FRAME FRAME+20
Usage: special.py [--chevoz] FRAME ..."""
import struct
import sys
from pathlib import Path
from PIL import Image, ImageChops, ImageDraw
from scene import FORMAT, H, W, Mars, build, chevoz, chunks, mednafen, pack, png, report


def split(corners):
    """Convex shapes as VDP1 quadrangles that share the first corner. A triangle has its last corner twice."""
    out = []
    for i in range(1, len(corners) - 1, 2):
        out.append([corners[0], corners[i], corners[i + 1], corners[min(i + 2, len(corners) - 1)]])
    return out


def pictures(path):
    """Polygons of each picture, in drawing order."""
    now, out = [], []
    for line in path.read_text().splitlines():
        f = line.split(',')
        if f[1] == 'shown': out.append((int(f[0]), now)); now = []
        else: now.append((int(f[1]), [(int(x), int(y)) for x, y in zip(f[2::2], f[3::2])]))
    return out


def unlike(m, polygons):
    """Dots of the original's picture that these polygons do not explain, drawn on the host."""
    image = Image.new('L', (W, H))
    for colour, corners in polygons: ImageDraw.Draw(image).polygon(corners, fill=colour)
    return W * H - ImageChops.difference(image, Image.frombytes('L', (W, H), m.pictures[0])).histogram()[0]


def convert(root, rom):
    frame = int(root.name.rsplit('-', 1)[1])
    m = Mars(chunks((root/'scene.state').read_bytes()), rom)
    near = [p for at, p in pictures(root/'polygons.csv') if abs(at - frame) < 9]
    shown = min(near, key=lambda p: unlike(m, p))
    print('unlike, on the host:', [unlike(m, p) for p in near])
    commands = [struct.pack('>16H', 4, 0, 0xC0, 3 << 14 | 0x100 | colour, 0, 0, *(v & 0xFFFF for c in q for v in c), 0, 0)
                for colour, corners in shown for q in split(corners)]
    colours = struct.pack('>512H', *[0] * 256, *(c & 0x7FFF for c in m.palette))
    data = struct.pack('>8I', len(commands), 0, 0, 0, 0, 0, 0, 0) + colours + bytes(0x10000 + 2 * 0x4400) + b''.join(commands)
    return data, m, shown, len(commands)


def compare(m, rows):
    """Dots that differ from the original's picture, and those of them whose colour is nowhere beside them: what is not a polygon."""
    rgb = [tuple(c >> s & 31 for s in (0, 5, 10)) for c in m.palette]
    ours = [[tuple(c >> 3 for c in p) for p in row] for row in rows]
    theirs = [[rgb[m.pictures[0][y * W + x]] for x in range(W)] for y in range(H)]
    bad = [(x, y) for y in range(H) for x in range(W) if ours[y][x] != theirs[y][x]]
    far = [(x, y) for x, y in bad if theirs[y][x] not in {ours[v][u] for v in range(max(y - 1, 0), min(y + 2, H)) for u in range(max(x - 1, 0), min(x + 2, W))}]
    return len(bad), len(far)


def main():
    assert [len(split([(0, 0)] * n)) for n in (3, 4, 5, 6, 7)] == [1, 1, 2, 2, 3]
    rom, media = Path('local/ju.32x').read_bytes(), Path('build/scene')
    media.mkdir(exist_ok=True)
    for frame in (a for a in sys.argv[1:] if a[0] != '-'):
        root = Path(f'build/x1-{frame}')
        data, m, shown, commands = convert(root, rom)
        print(f'{root.name}: {len(shown)} polygons, {commands} commands')
        (media/'SCENE.PAK').write_bytes(pack([('SCEN', data)], 512 * 1024))
        for region in ('ntsc', 'pal'):
            d = build('scene', region, MEDIA=media)
            if region == 'ntsc':
                report('Chevoz ntsc', region, chevoz(d, 'scene', 1200, '--png', root/'saturn.png'))
                bad, far = compare(m, png(root/'saturn.png'))
                print(f'  {bad} of {W * H} dots differ, {far} of them not beside their colour')
            if '--chevoz' not in sys.argv: report(f'Mednafen {region}', region, mednafen(d, 'scene', region, FORMAT, 30))


if __name__ == '__main__':
    main()
