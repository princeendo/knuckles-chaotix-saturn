"""Check a no-cart Chevoz VDP1 dump against the private zone pack."""
from pathlib import Path
import struct
import sys


def check(pack, dump):
    raw = Path(pack).read_bytes()
    entries = {name: raw[at*2048:at*2048+length]
               for name, at, length, _ in struct.iter_unpack('>4s3I', raw[16:2048])}
    # Identify the actual on-screen enemy and HUD by texture, independent of
    # screen position, cache slot or the palette used to draw them.
    groups = {}
    for group, _, kind, _, _, _, _, size, at in struct.iter_unpack('>4B2h2HI', entries[b'A_00']):
        if group in (18, 19, 27):
            pixels = entries[b'P_00' if kind & 4 else b'S_00']
            groups[pixels[at:at+(size >> 8)*8*(size & 255)]] = group
    vram = Path(dump).read_bytes()
    start = struct.unpack_from('>H', vram, 34)[0]*8
    seen = set()
    for pos in range(start, start+0x4000, 32):
        control, _, mode, colour, source, size = struct.unpack_from('>6H', vram, pos)
        if control == 0x8000:
            break
        if (control & 15) > 1 or (mode & 56) not in (24, 32):
            continue
        at = source*8
        group = groups.get(vram[at:at+(size >> 8)*8*(size & 255)])
        if group is None:
            continue
        expected = 512 if group == 27 else 256
        if colour & 0x700 != expected:
            raise ValueError(f'group {group} used bank {colour & 0x700}, expected {expected}')
        seen.add(group)
    if not {19, 27} <= seen:
        raise ValueError(f'expected the HUD and enemy together, found {seen}')
    print('Enemy selected bank 512 and HUD selected bank 256')


if __name__ == '__main__':
    check(*sys.argv[1:])
