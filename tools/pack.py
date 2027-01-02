"""Write a sector-aligned pack for saturn/common/pack.c.

Usage: pack.py out.pak SLOT_BYTES ID=file ...
Every entry must fit SLOT_BYTES after rounding up to 2,048-byte sectors, because sectors are read whole.
"""
import struct
import sys
import zlib
from pathlib import Path

SECTOR = 2048

def pack(entries, slot, head=1):
    """entries is a list of (four-character id, bytes), head is PACK_HEAD in saturn/common/pack.h."""
    most = 128 * head - 2
    if not 0 < len(entries) <= most or len({i for i, _ in entries}) != len(entries):
        raise ValueError(f'need 1 to {most} entries with unique ids')
    index, body, sector = b'', b'', head
    for name, data in entries:
        padded = data + bytes(-len(data) % SECTOR)
        if len(name) != 4 or not name.isascii() or not data:
            raise ValueError(f'{name}: need a 4-character id and data')
        if len(padded) > slot:
            raise ValueError(f'{name}: {len(padded)} bytes exceed the {slot}-byte slot')
        index += struct.pack('>4s3I', name.encode(), sector, len(data), zlib.crc32(data))
        body += padded
        sector += len(padded) // SECTOR
    first = struct.pack('>4s2I', b'KCP1', len(entries), sector)
    index = index.ljust(head * SECTOR - 16, b'\0')
    return first + struct.pack('>I', zlib.crc32(first + index)) + index + body

if __name__ == '__main__':
    out, slot, *items = sys.argv[1:]
    Path(out).write_bytes(pack([(i.split('=', 1)[0], Path(i.split('=', 1)[1]).read_bytes()) for i in items], int(slot, 0)))
