"""Prepare the special stage's memory for the Saturn: course.py IMAGE.32x COURSE CHARACTER OUT
tools/sh2.c runs the original's start, which loads and unpacks the course. The one routine that a picture uses from the area that is the Saturn
system's own then moves, and the one table that it reads from the cartridge comes along. result.bin next to OUT is what the page after a won course unpacks. OUT holds 0x6000000 to 0x603FFFF, then the 256 colours. Private: it is made from the owner's image."""
import os
import struct
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BASE, FIRST, LAST, NEW = 0x6000000, 0x4E8, 0x700, 0x2300        # the routine for numbers, and a place that only other modes use
TABLE, PLACE = 0x80000, 0x2600                                 # 256 bytes of the cartridge, and where they go
CALLS = (0x5BA4, 0xA998), (0x5BA6, 0xA98C), (0x7612, 0x90C8)    # distances to it, from 0x6005B5E, 0x6005B6A and 0x60075E4


def move(memory, rom):
    """The routine at its new place, with its pointers to itself and the two calls. The table, and every pointer to it."""
    m, by = bytearray(memory), NEW - FIRST
    block = bytearray(m[FIRST:LAST])
    for at in range(0, len(block), 4):
        value = struct.unpack_from('>I', block, at)[0]
        if BASE + FIRST <= value < BASE + LAST: struct.pack_into('>I', block, at, value + by)
    m[NEW:NEW + len(block)] = block
    for at, old in CALLS:
        if struct.unpack_from('>H', m, at)[0] != old: raise SystemExit(f'not the program this was made for, at {at:x}')
        struct.pack_into('>H', m, at, old + by)
    m[PLACE:PLACE + 256] = rom[TABLE:TABLE + 256]
    for at in range(0x1000, 0x8000, 4):
        value = struct.unpack_from('>I', m, at)[0]
        if 0 <= value - 0x2000000 - TABLE < 256: struct.pack_into('>I', m, at, value - 0x2000000 - TABLE + BASE + PLACE)
    m[:0x1000] = bytes(0x1000)
    return bytes(m)


def prepare(image, course, character, out):
    out = Path(out).resolve()
    subprocess.run([ROOT/'build/sh2', image, '/dev/null', str(course), str(character), '1'], check=True, stdout=subprocess.DEVNULL, env=dict(os.environ, START=str(out), RESULT=str(out.with_name('result.bin'))))
    out.write_bytes(move(out.read_bytes(), Path(image).read_bytes()))


if __name__ == '__main__':
    prepare(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4])
