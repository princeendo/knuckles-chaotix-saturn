"""Count what the game holds: object kinds in every zone, act and time of day. Prints figures only, no game data.

Usage: contents.py local/ju.32x (addresses are for the Japan/USA edition)
"""
import collections
import struct
import sys

ZONES, ACTS, TIMES, RING = 8, 7, 4, 0x24
NAMES = ('Botanic Base', 'Speed Slider', 'Amazing Arena', 'Techno Tower', 'Marina Madness', 'Training', 'Introduction',
         'World Entrance')                  # from the debug menu text at ROM 0x7739E, in the same order
ROUTINES = 0x891D72                         # object routine by kind, as 0x891D4E reads it
LISTS = 0x884EEA                            # by zone, act and time, as 0x884EB8 reads it

def at(address):
    return address - 0x880000 if address < 0x900000 else address - 0x700000

def objects(rom, address):
    """Entries of 8 bytes: x, y, kind, ring mask, ring layout. x of FFFF ends the list."""
    out, o = [], at(address)
    while (e := struct.unpack_from('>3H2B', rom, o))[0] != 0xFFFF:
        out.append(e)
        o += 8
    return out

def stages(rom):
    long = lambda a: struct.unpack_from('>I', rom, at(a))[0]
    for zone in range(ZONES):
        for act in range(ACTS):
            times = long(long(LISTS + 4 * zone) + 4 * act)
            yield zone, act, [long(long(times + 4 * t)) for t in range(TIMES)]

def main():
    rom = open(sys.argv[1], 'rb').read()
    seen, where, acts = {}, collections.defaultdict(set), collections.defaultdict(set)
    print('zone act  list    objects by time of day   kinds besides rings')
    for zone, act, lists in stages(rom):
        new = lists[0] not in seen
        if act == 0: print(NAMES[zone])
        for a in lists: seen[a] = objects(rom, a)
        kinds = {o[2] for a in lists for o in seen[a]} - {RING}
        for k in kinds:
            where[k].add(zone)
            if new: acts[k].add((zone, act))
        print(f'{zone:4} {act:3}  {lists[0]:06X}  {" ".join(f"{len(seen[a]):4}" for a in lists)}   {len(kinds):3}  {"" if new else "same list as an earlier act"}')
    count = collections.Counter(o[2] for l in seen.values() for o in l)
    print(f'{len(seen)} different lists, {sum(count.values()):,} entries, {count[RING]:,} of them rings, {len(count) - 1} kinds besides rings')
    long = lambda a: struct.unpack_from('>I', rom, at(a))[0]
    del count[RING]
    print(f'{len({long(ROUTINES + k) for k in count})} different routines')
    for k, n in sorted(count.items()):
        only = f'  only zone {min(acts[k])[0]} act {min(acts[k])[1]}' if len(acts[k]) == 1 else ''
        print(f'  {k:3X} {n:5}  {long(ROUTINES + k):06X}  zones {" ".join(map(str, sorted(where[k])))}{only}')

if __name__ == '__main__':
    main()
