"""Summarize the 32X sample commands in a trace: pwm.py events.csv [rom]. With a ROM it also lists the used samples.

Each COMM word at A15128 to A1512E starts one of four voices: high byte left and right level, low byte sample number.
"""
import csv
import struct
import sys
from collections import Counter

BASE = 0x58000      # 16-byte entries: address, length, loop, step (0x800 is one byte per mixed sample)

def commands(rows):
    """Yield (frame, voice, value, frames until the slave took it or None if it was overwritten)."""
    waiting = {}
    for r in rows:
        address = int(r['address'], 16)
        low = address & 0xFFFF
        frame, value, size = int(r['frame']), int(r['value'] or '0', 16), int(r['size'])
        if r['kind'] != 'w':
            continue
        if r['cpu'] == '0' and address in (0xA15128, 0xA1512C) and size == 4:
            for i, word in enumerate((value >> 16, value & 0xFFFF)):
                voice = (address - 0xA15128) // 2 + i
                if voice in waiting:
                    yield (*waiting.pop(voice), None)
                if word:
                    waiting[voice] = (frame, voice, word)
        elif r['cpu'] == '2' and 0x4028 <= low <= 0x402E and not value:
            voice = (low - 0x4028) // 2
            if voice in waiting:
                old = waiting.pop(voice)
                yield (*old, frame - old[0])

def main():
    with open(sys.argv[1]) as f:
        got = list(commands(csv.DictReader(f)))
    print(len(got), 'commands, voices', dict(sorted(Counter(v for _, v, _, _ in got).items())))
    print('frames until taken', dict(Counter(d for *_, d in got)), '(None is overwritten first)')
    frames = sorted({f for f, *_ in got})
    print('first frames', frames[:24])
    if len(sys.argv) > 2:
        rom = open(sys.argv[2], 'rb').read()
        for n, count in sorted(Counter(w & 255 for _, _, w, _ in got).items()):
            start, length, loop, step = struct.unpack_from('>4I', rom, BASE + 16 * n)
            print(f'sample {n:02x} x{count} at {start & 0x3FFFFF:06x}, {length} bytes, loop {loop & 0x3FFFFF:x}, step {step:x}')

if __name__ == '__main__':
    main()
