"""Size of the sprite art and level data that every stage needs, for docs/budget.md. Needs build/budget, see there.

The SH-2 program copies the art groups of a stage from ROM to its own memory, so its table of groups shows each stage's set.
"""
import struct
import sys
from pathlib import Path

from scene import Mars, chunks, swap

TABLE = 0x6003614
GROUPS = 114


def pictures(mars, group):
    """Texture bytes of each picture, 8 bits a pixel and rows padded to 8. A table of pointers ends where its first picture starts.
    None for a group that is packed until a stage or boss unpacks it."""
    table, sizes, n, end = mars.long(TABLE + 4 * group), [], 0, 1 << 32
    while table + 4 * n < end and n < 256:
        p = mars.long(table + 4 * n)
        if p >> 24 in (2, 6):           # others are holes
            if p > table: end = min(end, p)
            try: _, _, w, h, _ = mars.bitmap(group, n, 0)
            except (AssertionError, IndexError, struct.error): return None
            sizes.append((w + 7 & ~7) * h)
        n += 1
    return sizes


def main():
    rom = Path(sys.argv[1]).read_bytes()
    known, stages = {}, {}
    for path in sorted(Path('build/budget').glob('*.state')):
        mars = Mars(chunks(path.read_bytes()), rom)
        for g in range(GROUPS):
            if g not in known or known[g] is None: known[g] = pictures(mars, g)
        # Two groups at one address take turns, and the larger one stands for both.
        own = {}
        for g in range(GROUPS):
            if (a := mars.long(TABLE + 4 * g)) >> 24 == 6: own[a] = max(own.get(a, g), g, key=lambda i: sum(known[i] or []))
        stages[path.stem] = own.values()
    print('group: pictures, KB, largest picture')
    for g, s in known.items(): print(f'{g:3}: ' + (f'{len(s):4} {sum(s) / 1024:7.1f} {max(s, default=0):7,}' if s else str(s)))
    size = lambda gs: sum(sum(known[g] or []) for g in gs) / 1024
    common = set.intersection(*map(set, stages.values()))
    print(f'copied in every stage: {sorted(common)}, {size(common):.0f} KB')
    sets = {}
    for name, own in stages.items(): sets.setdefault(tuple(sorted(set(own) - common)), []).append(name)
    for own, names in sorted(sets.items(), key=lambda i: -size(i[0])):
        print(f'{size(own):6.0f} KB more: {" ".join(names)}: ' + ' '.join(f'{g}{"" if known[g] else "?"}' for g in own))


if __name__ == '__main__':
    main()
