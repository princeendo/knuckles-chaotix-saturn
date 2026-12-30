"""Extract the constants the movement slice needs from a user-supplied ROM into a private build/ file.

Usage: tables.py ju|eu out.bin
Layout: sine 640, arctangent 128, tether 96, directions 16, buttons 64, physics 8x74, map heights 8448 bytes.
"""
import struct
import sys
from pathlib import Path

ADDRESS = {'ju': dict(rope=0x11b06, dirs=0x105d2, buttons=0x105e2, physics=0x0be58),
           'eu': dict(rope=0x11b18, dirs=0x105e4, buttons=0x105f4, physics=0x0be92)}

def tables(rom, edition):
    at = ADDRESS[edition]
    pointers = struct.unpack_from('>8I', rom, at['physics'])
    physics = b''.join(rom[p-0x880000:p-0x880000+74] for p in pointers)
    out = rom[0x7575c:0x7575c+640] + rom[0x75a52:0x75a52+128] + rom[at['rope']:at['rope']+96]
    out += rom[at['dirs']:at['dirs']+16] + rom[at['buttons']:at['buttons']+64] + physics
    out += rom[0x22c000:0x22e100]
    assert len(out) == 1536 + 8448
    return out

if __name__ == '__main__':
    Path(sys.argv[2]).write_bytes(tables(Path(f'local/{sys.argv[1]}.32x').read_bytes(), sys.argv[1]))
