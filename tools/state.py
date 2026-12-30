"""Decode player, partner, camera, ring and mode fields from a traced ram.bin.

Usage: state.py ram.bin > state.csv
Each record is a little-endian frame number and 64 KiB sampled when the main loop starts waiting for VBlank.
Field evidence is in docs/state.md. Addresses are 68000 work RAM offsets.
"""
import csv
import struct
import sys
from pathlib import Path

FIELDS = 'frame mode vblank handoff p1 p2 flags rings camx camy ' \
    'char0 x0 y0 vx0 vy0 ground0 angle0 status0 state0 ' \
    'char1 x1 y1 vx1 vy1 ground1 angle1 status1 state1'.split()

def decode(ram):
    """ram is 32768 host little-endian words, as serialized by PicoDrive."""
    if len(ram) != 65536:
        raise ValueError('expected 64 KiB of work RAM')
    def word(a, fmt='<H'):
        return struct.unpack_from(fmt, ram, a)[0]
    def byte(a):
        return ram[a ^ 1]
    def fixed(a):
        return word(a, '<h') * 65536 + word(a + 2)
    row = [word(0xdfde), word(0xe004), word(0xe006), byte(0xc13c), byte(0xc14c),
           byte(0xfcea), word(0xe008), word(0xdfec, '<h'), word(0xdfee, '<h')]
    for slot in (0, 1):
        obj = word(0xe034 + 2*slot)
        # Slots are only valid once a stage has assigned them.
        if not 0x8000 <= obj <= 0xff40 or obj & 1:
            row += [''] * 9
            continue
        row += [word(0xe038 + 2*slot), fixed(obj + 8), fixed(obj + 12), fixed(obj + 0x18),
                fixed(obj + 0x1c), word(obj + 0x2c, '<h'), byte(obj + 0x2a), byte(obj + 0x25), byte(obj + 7)]
    return row

def rows(data):
    if not data or len(data) % 65540:
        raise ValueError('truncated RAM dump')
    for i in range(0, len(data), 65540):
        yield [struct.unpack_from('<I', data, i)[0]] + decode(data[i+4:i+65540])

if __name__ == '__main__':
    out = csv.writer(sys.stdout, lineterminator='\n')
    out.writerow(FIELDS)
    out.writerows(rows(Path(sys.argv[1]).read_bytes()))
