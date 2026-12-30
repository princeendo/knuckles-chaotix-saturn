import gzip
import re
import struct
import sys
from pathlib import Path

def high_ram(root):
    """High work RAM from the autosave, as little-endian host words."""
    data = gzip.open(next((root/'mcs').glob('*.mca'))).read()
    # Mednafen 1.32.1 stores Saturn RAM as little-endian host words.
    start = data.index(b'WorkRAMH\x00\x00\x10\x00') + 12
    return data[start:start + 0x100000]

def symbol(name, table):
    return int(re.search(rf'^(\w+) \w _{name}$', Path(table).read_text(), re.M)[1], 16) - 0x06000000

def check(root):
    hi, lo = struct.unpack_from('<HH', high_ram(root), symbol('ticks', 'build/saturn/symbols.txt'))
    ticks = hi * 65536 + lo
    if not 0 < ticks < 2000 or 'Cart: None' not in (root/'run.log').read_text():
        raise ValueError('check boot time, cartridge and state layout')
    print('Mednafen VBlank', ticks)

if __name__ == '__main__':
    check(Path(sys.argv[1]))
