import re
from pathlib import Path

def ledger(text):
    symbols = {k: int(v, 16) for v, k in re.findall(r'^\s*(0x\w+)\s+___(\w+) =', text, re.M)}
    end = symbols['end']
    low = max(symbols['lwram_end'], symbols['lwram_bss_end'])
    if not (0x06004000 <= end <= 0x06100000 and 0x200000 <= low <= 0x300000):
        raise ValueError('image outside stock RAM')
    top = 0x06004000
    room = 0x06100000
    for cpu in ['master', 'slave']:
        start = symbols[cpu+'_stack']
        bottom = symbols[cpu+'_stack_end']
        if end <= bottom < start <= room:       # above the program, as in saturn/special
            print(cpu, 'stack', start-bottom)
            room = bottom
            continue
        if not 0x06000000 <= bottom < start <= top:
            raise ValueError('stack overlap')
        print(cpu, 'stack', start-bottom)
        top = bottom
    print('Static headroom high', room-end, 'low', 0x300000-low)

if __name__ == '__main__':
    ledger(Path('build/saturn/probe.map').read_text())
