import csv
import sys
from itertools import zip_longest

FIELDS = 'frame keys video samples audio m68k ram vram z80 master slave sys sdram dram'.split()

def compare(a, b, frames=2520):
    left, right = csv.reader(a), csv.reader(b)
    if next(left, None) != FIELDS or next(right, None) != FIELDS:
        raise ValueError('wrong trace header')
    count = 0
    event = None
    last = '0'
    for i, (x, y) in enumerate(zip_longest(left, right)):
        if not x or not y:
            raise ValueError(f'length mismatch at frame {i}')
        if x[1] != last:
            event, last = i, x[1]
        if x != y:
            diff = [k for k, u, v in zip(FIELDS, x, y) if u != v]
            raise ValueError(f'frame {i}, last event {event}, keys {last}, changed {diff or "width"}')
        checkpoint = i % 30 == 29
        if x[0] != str(i) or len(x) != (14 if checkpoint else 5):
            raise ValueError(f'invalid frame {i}')
        if checkpoint and '00000000' in x[5:]:
            raise ValueError(f'missing state at {i}')
        count += 1
    if count != frames:
        raise ValueError(f'expected {frames}, got {count}')

if __name__ == '__main__':
    with open(sys.argv[1]) as a, open(sys.argv[2]) as b:
        compare(a, b)
    print('Matched 2520 frames and 84 sampled checkpoints')
