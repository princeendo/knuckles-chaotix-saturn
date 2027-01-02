"""Draw captured stage frames with VDP2 and VDP1, compare the pictures and measure video memory.

Usage: scene.py [--chevoz]. Needs JANUS_ROOT and build/s-*/ from `make scene`, which runs tools/capture.c with SCENE=frame.
Everything written holds game graphics, keep it in build/.
"""
import os
import re
import struct
import sys
import zlib
from pathlib import Path
from disc import build, chevoz, mednafen
from pack import pack

W, H = 320, 224
BEHIND, LOW, HIGH, FRONT = range(4)         # sprite priority registers, shown at VDP2 priorities 1 to 4
LEVELS = 0, 6, 10, 14, 17, 21, 25, 29        # the host emulator's five-bit value of each Genesis colour step
FORMAT, FIELDS = '>5I', ('magic', 'pal', 'done', 'status', 'draw_us')

def swap(b):
    out = bytearray(len(b))
    out[::2], out[1::2] = b[1::2], b[::2]
    return bytes(out)

def words(b):
    return struct.unpack(f'>{len(b)//2}H', b)

def chunks(state):
    assert state[:8] == b'PicoSEXT'
    at, found = 12, {}
    while at + 5 <= len(state) and state[at]:
        size = struct.unpack_from('<I', state, at + 1)[0]
        found[state[at]] = state[at + 5:at + 5 + size]
        at += 5 + size
    return found

class Mars:
    """The 32X layer of one state."""
    LENGTH = {2: 18, 3: 16, 4: 14, 5: 10, 6: 6, 7: 10, 8: 6, 9: 10, 12: 14, 13: 8, 14: 8, 16: 24, 18: 16, 20: 10, 21: 4, 24: 4}

    def __init__(self, c, rom):
        self.sdram, self.rom = swap(c[36]), rom
        system = swap(c[32])
        self.mode, fs = struct.unpack_from('>H', system, 0x40)[0], struct.unpack_from('>H', system, 0x4A)[0] & 1
        self.palette = words(swap(c[38]))
        self.pictures = []
        for bank in (fs, fs ^ 1):       # shown first
            d = swap(c[37])[bank * 0x20000:][:0x20000]
            lines = struct.unpack_from(f'>{H}H', d)
            self.pictures.append(b''.join(d[2 * a:2 * a + W].ljust(W, b'\0') for a in lines))

    def at(self, address, size):
        if address >> 24 & 0x1F == 6:
            address &= 0x3FFFF
            return self.sdram[address:address + size]
        return self.rom[address & 0x3FFFFF:][:size]

    def long(self, address):
        return struct.unpack('>I', self.at(address, 4))[0]

    def bitmap(self, group, number, flags):
        """x, y, width, height and pixels, relative to the sprite position."""
        table = self.long(0x6003614 + 4 * group)
        p = self.long(table + 4 * number)
        x0, x1, y0, y1 = struct.unpack('>4h', self.at(p, 8))
        y0, y1 = y0 >> 8, y1 >> 8
        w, h = x1 - x0 + 1, y1 - y0 + 1
        assert 0 < w <= 512 and 0 < h <= 256, (group, number, w, h)
        add = self.at(0x6004B00 + group, 1)[0] if group < 16 else 0
        add += 0x80 if flags & 4 else 0
        out, p = bytearray(w * h), p + 8
        while True:
            a, b = struct.unpack('>2b', self.at(p, 2))
            if a == b:
                return x0, y0, w, h, bytes(out)
            n = (b - a) & 255
            row = struct.unpack('>h', self.at(p + 2, 2))[0] >> 8
            data = self.at(p + 4, n)
            i = (row - y0) * w + a - x0
            out[i:i + n] = bytes((x + add) & 255 if x else 0 for x in data)
            p += 4 + n + (n & 1)

    def sprites(self, p, data=None):
        """(group, number, flags, x, y, shrink x, shrink y) for the plain sprite commands of a display list."""
        read = self.at if data is None else lambda a, n: data[a:a + n].ljust(n, b'\xff')
        found, other, p = [], [], p or 0
        for _ in range(200):
            cmd = read(p, 1)[0]
            if cmd in (1, 23):
                found.append(struct.unpack('>3B2h2H', read(p, 12)[1:]))
                p += 12
            elif cmd in self.LENGTH:
                p += self.LENGTH[cmd]
            elif cmd == 10: p += 4 + 4 * read(p + 3, 1)[0]
            elif cmd == 11: p += 4 + 6 * read(p + 3, 1)[0]
            elif cmd == 15: p += 2 + 4 * read(p + 1, 1)[0]
            elif cmd == 17: p += 8 if read(p + 1, 1)[0] else 10
            else:
                break
            if cmd not in (1, 23):
                other.append(cmd)
        return found, other, cmd

def place(sprite, bitmap):
    """Left, top, width and height on screen. The list stores shrink factors: 0x100 is full size, 0x80 is double."""
    _, _, flags, x, y, sx, sy = sprite
    bx, by, w, h, _ = bitmap
    if flags & 1: bx = -bx - w
    if flags & 2: by = -by - h
    return x + bx * 256 // sx, y + by * 256 // sy, w * 256 // sx, h * 256 // sy

def draw(canvas, sprite, bitmap):
    flags, (_, _, w, h, pixels) = sprite[2], bitmap
    left, top, dw, dh = place(sprite, bitmap)
    for y in range(max(0, top), min(H, top + dh)):
        v = (y - top) * h // dh
        if flags & 2: v = h - 1 - v
        for x in range(max(0, left), min(W, left + dw)):
            u = (x - left) * w // dw
            if flags & 1: u = w - 1 - u
            p = pixels[v * w + u]
            if p: canvas[y * W + x] = p

class Genesis:
    """The Genesis layers of one state."""
    def __init__(self, c):
        self.r, self.vram = c[8][:24], swap(c[3])
        self.cram, self.vsram = words(swap(c[5])), words(swap(c[6]))
        # What the stages use. Anything else needs more work here.
        assert self.r[16] in (1, 0x11) and not self.r[17] and not self.r[18] and not self.r[11] & 4 and self.r[12] & 0x81 == 0x81

    def map(self, plane):
        """64x32 cells as two-word Saturn patterns, twice, to fill a 64x64 page."""
        base = (self.r[4] & 7) << 13 if plane else (self.r[2] & 0x38) << 10
        out = b''
        for n in struct.unpack_from('>2048H', self.vram, base):
            out += struct.pack('>2H', (n >> 12 & 1) << 15 | (n >> 11 & 1) << 14 | (n >> 15) << 13 | n >> 13 & 3, n & 0x7FF)
        return out * 2

    def lines(self, plane):
        base, step = (self.r[13] & 0x3F) << 10, {0: 0, 2: ~7, 3: ~0}[self.r[11] & 3]
        return b''.join(struct.pack('>I', (-struct.unpack_from('>H', self.vram, base + 4 * (y & step) + 2 * plane)[0] & 0x1FF) << 16)
                        for y in range(256))

    def sprites(self):
        """(x, y, cells wide, cells high, tile word), first is on top."""
        base, k, out = (self.r[5] & 0x7E) << 9, 0, []
        for _ in range(80):
            y, size, tile, x = struct.unpack_from('>4H', self.vram, base + 8 * k)
            out.append(((x & 0x1FF) - 128, (y & 0x3FF) - 128, (size >> 10 & 3) + 1, (size >> 8 & 3) + 1, tile))
            k = size & 127
            if not k: break
        return [s for s in out if -32 < s[0] < W and -32 < s[1] < H]

    def texture(self, w, h, tile):
        return b''.join(self.vram[((tile & 0x7FF) + x * h + y // 8) * 32 % 65536 + y % 8 * 4:][:4] for y in range(8 * h) for x in range(w))

class Textures:
    def __init__(self):
        self.data, self.at = b'', {}

    def add(self, pixels):
        if pixels not in self.at:
            self.at[pixels] = len(self.data)
            self.data += pixels + bytes(-len(pixels) % 32)
        return self.at[pixels]

def command(control, mode, color, texture, w, h, xy):
    return struct.pack('>6H8hH', control, 0, mode, color, texture // 8, w // 8 << 8 | h, *xy, *[0] * (8 - len(xy)), 0).ljust(32, b'\0')

def convert(root, rom):
    """One capture to (scene bytes, statistics)."""
    c = chunks((root/'scene.state').read_bytes())
    m, g, textures = Mars(c, rom), Genesis(c), Textures()
    shown, best = m.pictures[0], None
    for k in (0, 1):            # the picture on screen was drawn from one of the two lists
        found, other, _ = m.sprites(m.long(0x6003814 + 4 * k))
        canvas = bytearray(W * H)
        for s in found: draw(canvas, s, m.bitmap(*s[:3]))
        wrong = sum(1 for a, b in zip(canvas, shown) if a and a != b)
        if best is None or wrong < best[0]: best = wrong, found, canvas
    wrong, found, canvas = best
    rank = lambda p: FRONT if m.palette[p] >> 15 ^ m.mode >> 7 & 1 else BEHIND
    groups = {BEHIND: [], FRONT: []}
    for s in found:
        flags, x, y = s[2], *place(s, m.bitmap(*s[:3]))[:2]
        _, _, w, h, pixels = m.bitmap(*s[:3])
        ranks = {rank(p) for p in set(pixels) - {0}}
        assert len(ranks) == 1, 'a sprite with both priorities needs two draws'
        _, _, dw, dh = place(s, m.bitmap(*s[:3]))
        if x >= W or y >= H or x + dw <= 0 or y + dh <= 0: continue
        wide = w + 7 & ~7
        at = textures.add(b''.join(pixels[i * w:i * w + w].ljust(wide, b'\0') for i in range(h)))
        full = wide * dw // w           # the padding is part of the drawn width
        if flags & 1: x -= full - dw
        box = (x, y) if (dw, dh) == (w, h) else (x, y, 0, 0, x + full - 1, y + dh - 1)
        group = ranks.pop()
        groups[group].append(command((len(box) > 2) | (flags & 3) << 4, 0xA0, group << 14 | 0x100, at, wide, h, box))
    stage = len(textures.data)
    # The score, text and rings the sprite commands do not cover, plus tether art one frame newer than the list.
    for ty in range(0, H, 16):
        for tx in range(0, W, 16):
            for group in (BEHIND, FRONT):
                part = bytes(shown[(ty + y) * W + tx + x] if shown[(ty + y) * W + tx + x] != canvas[(ty + y) * W + tx + x] else 0
                             for y in range(16) for x in range(16))
                part = bytes(p if p and rank(p) == group else 0 for p in part)
                if any(part):
                    groups[group].append(command(0, 0xA0, group << 14 | 0x100, textures.add(part), 16, 16, (tx, ty)))
    text = len(textures.data)
    genesis = []
    for x, y, w, h, tile in reversed(g.sprites()):
        genesis.append(command((tile >> 11 & 3) << 4, 0x80, (HIGH if tile >> 15 else LOW) << 14 | (tile >> 13 & 3) << 4,
                               textures.add(g.texture(w, h, tile)), 8 * w, 8 * h, (x, y)))
    commands = groups[BEHIND] + genesis + groups[FRONT]
    cram = [LEVELS[w >> 9 & 7] << 10 | LEVELS[w >> 5 & 7] << 5 | LEVELS[w >> 1 & 7] for w in g.cram]
    cram += [0] * (256 - 64) + [w & 0x7FFF for w in m.palette]
    head = struct.pack('>4I', len(commands), len(textures.data), g.vsram[0] & 255, g.vsram[1] & 255)
    head += struct.pack('>I', cram[g.r[7] & 63])
    data = head.ljust(32, b'\0') + struct.pack('>512H', *cram) + g.vram + b''.join(g.map(p) + g.lines(p) for p in (0, 1))
    data += b''.join(commands) + textures.data
    return data, {'sprites': len(found), 'covered': sum(1 for a in canvas if a), 'wrong': wrong, 'commands': len(commands), 'stage': stage,
                  'text': text - stage, 'genesis': len(textures.data) - text}

def working_set(root, rom, reach=350):
    """8bpp texture bytes the display lists need, for pictures near the state. Its stage art is valid only there."""
    frame, m, pushes = int(root.name.rsplit('-', 1)[1]), Mars(chunks((root/'scene.state').read_bytes()), rom), []
    with (root/'events.csv').open() as f:
        next(f)
        for line in f:
            at, _, _, pc, address, value, _ = line.split(',')
            if abs(int(at) - frame) <= reach:
                if address == 'a15110': pushes.append([pc == '88322c', int(value, 16), b''])       # the stage list sender
                elif address == 'a15112' and pushes: pushes[-1][2] += struct.pack('>H', int(value, 16))
    sizes, last, most, fresh, pictures = {}, set(), 0, 0, 0
    for stage, length, data in pushes:
        if not stage or len(data) != 2 * length: continue
        need = set()
        for s in m.sprites(None, data)[0]:
            b = m.bitmap(*s[:3])
            x, y, w, h = place(s, b)
            if x < W and y < H and x + w > 0 and y + h > 0:
                sizes[s[:2]] = (b[2] + 7 & ~7) * b[3]
                need.add(s[:2])
        if pictures: fresh = max(fresh, sum(sizes[k] for k in need - last))
        most, last, pictures = max(most, sum(sizes[k] for k in need)), need, pictures + 1
    return {'pictures': pictures, 'largest': most, 'largest new': fresh, 'all': sum(sizes.values()), 'textures': len(sizes)}

def png(path):
    """8-bit RGB or RGBA rows of a PNG."""
    data, at, body = path.read_bytes(), 8, b''
    while at < len(data):
        size, kind = struct.unpack_from('>I4s', data, at)
        if kind == b'IHDR': w, h, depth, color = struct.unpack_from('>2I2B', data, at + 8)
        if kind == b'IDAT': body += data[at + 8:at + 8 + size]
        at += 12 + size
    assert depth == 8 and color in (2, 6)
    n = 3 if color == 2 else 4
    body, rows, above = zlib.decompress(body), [], bytes(w * n)
    for y in range(h):
        kind, row = body[y * (w * n + 1)], bytearray(body[y * (w * n + 1) + 1:][:w * n])
        for i in range(w * n):
            a, b, d = row[i - n] if i >= n else 0, above[i], above[i - n] if i >= n else 0
            p = a + b - d
            near = min((abs(p - a), 0, a), (abs(p - b), 1, b), (abs(p - d), 2, d))[2]
            row[i] = row[i] + (0, a, b, a + b >> 1, near)[kind] & 255
        rows.append([tuple(row[i:i + 3]) for i in range(0, w * n, n)])
        above = row
    return rows

def compare(root, rows):
    """Pixels whose five-bit colour differs."""
    raw = (root/'scene.rgb').read_bytes()
    size, raw = raw.split(b'\n', 1)
    assert size == b'%d %d' % (W, H) and len(rows) == H and len(rows[0]) == W, (size, len(rows), len(rows[0]))
    pixels = struct.unpack(f'<{W * H}H', raw)
    return [i for i, p in enumerate(pixels)
            if (p >> 11, p >> 6 & 31, p & 31) != tuple(c >> 3 for c in rows[i // W][i % W])]

def report(name, region, data):
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, data)))
    print(f'  {name}: VDP1 draw {r["draw_us"]} us')
    if r['magic'] != 0x4B435343 or not r['done'] or r['status'] or r['pal'] != (region == 'pal'):
        raise SystemExit(f'{name}: failed {r}')

def main():
    rom = Path('local/ju.32x').read_bytes()
    for root in sorted(Path('build').glob('s-*')):
        data, stats = convert(root, rom)
        print(root.name, stats, working_set(root, rom))
        media = Path('build/scene')
        media.mkdir(exist_ok=True)
        (media/'SCENE.PAK').write_bytes(pack([('SCEN', data)], 512 * 1024))
        for region in ('ntsc', 'pal'):
            d = build('scene', region, MEDIA=media)
            if region == 'ntsc':
                picture, reads = root/'saturn.png', d/'reads.txt'
                report('Chevoz ntsc', region, chevoz(d, 'scene', 1200, '--png', picture, '--vdp2-reads', reads))
                bad = compare(root, png(picture))
                # The BIOS screens come first, so only the last frames count.
                short = [l for l in reads.read_text().splitlines() if int(re.match(r'\d+', l)[0]) > 1100]
                print(f'  {len(bad)} of {W * H} pixels differ, {len(short)} missing VRAM reads')
                if short or len(bad) > 128: raise SystemExit('wrong picture')
            if '--chevoz' not in sys.argv:
                report(f'Mednafen {region}', region, mednafen(d, 'scene', region, FORMAT, 30))

if __name__ == '__main__':
    main()
