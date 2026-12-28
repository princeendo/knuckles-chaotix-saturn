import gzip
import re
import struct
import sys
from pathlib import Path

def check(root):
    data = gzip.open(next((root/'mcs').glob('*.mca'))).read()
    symbols = Path('build/saturn/symbols.txt').read_text()
    addr = int(re.search(r'^(\w+) b _ticks$', symbols, re.M)[1], 16)
    # Mednafen 1.32.1 stores Saturn RAM as little-endian host words.
    offset = data.index(b'WorkRAMH\x00\x00\x10\x00') + 12 + addr - 0x06000000
    hi, lo = struct.unpack_from('<HH', data, offset)
    ticks = hi * 65536 + lo
    if not 0 < ticks < 2000 or 'Cart: None' not in (root/'run.log').read_text():
        raise ValueError('check boot time, cartridge and state layout')
    print('Mednafen VBlank', ticks)

if __name__ == '__main__':
    check(Path(sys.argv[1]))
