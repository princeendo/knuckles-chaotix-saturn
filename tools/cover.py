#!/usr/bin/env python3
"""Lists the routines and game data that a stage can reach, for tools/engine.py and tools/play.py, and finds routines that are not translated yet.

Usage: python3 tools/cover.py OUT recording ... [--seeds N] [--passes N]    e.g. cover.py play act-01 act-02 act-03 act-04 act-05
Runs each recording (made by tools/tours.py) and then made-up buttons from its start. Routines that are missing are added to build/m68c.seeds,
everything is translated again, and it repeats. The result is build/hit/OUT.txt: F and a routine (M if it only runs while a stage loads), D and an address of data, L for data that is only read while a stage loads,
X a group and a picture of a character that they draw, G for a group of pictures that a stage draws, H for one of the World Entrance. B, C and J are F, D and G of the bonus stage, U, V and W those of all modes that are not a stage, R is data that the way back from it reads.
--add NAME ...: instead adds other results to OUT, with their routines as M, because an act's end runs rarely and may be slower.
A recording can be boot-ZA: zone Z act A from its start, on through the World Entrance and back to zone 0, idle-ZA: the same without a button, game-ZA: as a new game enters it, mode-X: one of the game's modes (docs/contents.md), or demo-N: a demo, 0 to 4."""
import argparse
import os
import re
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

HIT, SEEDS, ROM = Path('build/hit'), Path('build/m68c.seeds'), 'local/ju.32x'
PAIRS = '10,8 8,10 0,14 18,1c c,0 14,c 1c,18 8,18'.split()          # characters, FFE039 and FFE03B
SAVE = '''static void save(void) {
    FILE *h = fopen(getenv("HITS"),"w");
    for (u32 a=0; a<0x180000; a++) { if (hits[a] & 11) fprintf(h,"%c %x\\n",hits[a] & 2 ? 'F' : 'M',a+0x880000); if (hits[a] & 4) fprintf(h,"B %x\\n",a+0x880000); if (hits[a] & 16) fprintf(h,"U %x\\n",a+0x880000); }
    for (u32 a=0; a<0x18000; a++) { if (touched[a] & 11) fprintf(h,"%c %x\\n",touched[a] & 2 ? 'D' : 'L',(a<<4)+0x880000); if (touched[a] & 4) fprintf(h,"C %x\\n",(a<<4)+0x880000); if (touched[a] & 16) fprintf(h,"V %x\\n",(a<<4)+0x880000); if (touched[a] & 8) fprintf(h,"R %x\\n",(a<<4)+0x880000); }
    for (int g=0; g<256; g++) for (int k=0; k<4; k++) if (groups[g] >> k & 1) fprintf(h,"%c %x\\n","GHJW"[k],g);
    for (int g=0; g<4096; g++) if (poses[g >> 8][g & 255]) fprintf(h,"X %x %x\\n",g >> 8,g & 255);
    fclose(h);
}
'''


def once(text, old, new):
    assert text.count(old) == 1, old
    return text.replace(old, new)


def build():
    """tools/m68c_check with a mark in every routine and every read of game data."""
    HIT.mkdir(parents=True, exist_ok=True)
    code = re.sub(r'static void F_([0-9a-f]+)\(void\) \{\n', lambda m: m[0] + f'    hits[0x{m[1]} - 0x880000] |= phase;\n', Path('build/objects.c').read_text())
    (HIT/'objects.c').write_text(once(code, '#include "m68c.h"', '#include "m68c.h"\nextern u8 hits[]; extern int phase;'))
    (HIT/'m68c.h').write_text(once(Path('tools/m68c.h').read_text(), '#else\nstatic inline const u8 *rom_ptr(u32 a) {',
                                   '#else\nextern u8 touched[]; extern int phase; static inline const u8 *rom_ptr(u32 a) { touched[(a - 0x880000) >> 4] |= phase;'))
    main = once(Path('tools/m68c_check.c').read_text(), '#include "../saturn/engine/video.c"',
                '#include "m68c.h"\nu8 touched[0x18000], hits[0x180000]; int phase = 2;\n#include "../../saturn/engine/video.c"')
    main = once(main, '"../saturn/engine/game.c"', '"../../saturn/engine/game.c"')
    main = once(main, 'static int phase = 2;', '')
    (HIT/'check.c').write_text(once(main, 'int main(int argc, char **argv) {\n', SAVE + 'int main(int argc, char **argv) {\n    atexit(save);\n'))
    subprocess.run(['cc', '-O1', f'-I{HIT}', '-Itools', '-w', HIT/'objects.c', HIT/'check.c', '-o', HIT/'check'], check=True)


def translate():
    subprocess.run(['uv', 'run', '-q', '--offline', '--no-project', '--with', 'capstone', '--python', '3.12', 'python', 'tools/m68c.py', ROM, 'build/objects.c',
                    *SEEDS.read_text().split()], check=True, stdout=subprocess.DEVNULL)


def run(job):
    n, name, env = job
    out = HIT/f'{n}.tmp'
    files = ['/dev/null'] * 2 if name[:5] in ('boot-', 'idle-', 'game-', 'mode-', 'demo-') else [f'build/{name}/mid.bin', f'build/{name}/ram.bin']
    r = subprocess.run([HIT/'check', ROM, *files], env=dict(os.environ, HITS=str(out), **env),
                       capture_output=True, text=True, errors='replace')
    hits = set(out.read_text().splitlines()) if out.exists() else set()      # none after an endless loop, which a missing mode makes
    out.unlink(missing_ok=True)
    if 'endless loop' in r.stdout: print(f'{name} {env}: endless loop')
    return hits, set(re.findall(r'^missing ([0-9a-f]+)$', r.stdout, re.M))


def main():
    p = argparse.ArgumentParser()
    p.add_argument('out')
    p.add_argument('recordings', nargs='+')
    p.add_argument('--add', action='store_true')
    p.add_argument('--seeds', type=int, default=24)
    p.add_argument('--passes', type=int, default=20000)
    a = p.parse_args()
    if a.add:
        lines = lambda name: (HIT/f'{name}.txt').read_text().splitlines()
        have = set(lines(a.out))
        for l in set().union(*map(lines, a.recordings)):
            if l[0] == 'F' and l not in have: l = 'M' + l[1:]
            if l[0] not in 'BCJUVWX': have.add(l)
        (HIT/f'{a.out}.txt').write_text('\n'.join(sorted(have)) + '\n')
        return
    jobs = [(name, env) for name in a.recordings for env in
            ([] if name[:5] in ('boot-', 'idle-', 'game-', 'mode-', 'demo-') else [{}, {'PLAYERS': '1'}]) +
            [dict({'BOOT': '38,7,5', 'DEMO': name[5:]} if name.startswith('demo-') else {'BOOT': f'{name[5:]},0,1', 'START': str((0, 60, 200, 450)[s % 4])} if name.startswith('mode-') else {'GOAL': name.partition('@')[2], 'BOOT': f'{58 if name[0] == "g" else 18},{name[5]},{name[6]}', 'KEEP': name[5], 'PAIR': PAIRS[s % len(PAIRS)], **({'IDLE': '1'} if name[0] == 'i' else {})} if name[:5] in ('boot-', 'idle-', 'game-') else {'FREE': '0'}, ROAM=f'{s},{a.passes}') for s in range(a.seeds)]]
    while True:
        build()
        with ThreadPoolExecutor(6) as pool: found = list(pool.map(run, [(n, *j) for n, j in enumerate(jobs)]))
        have = {s.lower() for s in SEEDS.read_text().split()}
        new = sorted(set().union(*(m for _, m in found)) - have)
        print('not translated yet:', ' '.join(new) or 'none', flush=True)
        if not new: break
        SEEDS.write_text(' '.join([*SEEDS.read_text().split(), *new]))
        translate()
    hits = sorted(set().union(*(h for h, _ in found)))
    (HIT/f'{a.out}.txt').write_text('\n'.join(hits) + '\n')
    play, load = ({int(h[2:], 16) >> 11 for h in hits if h[0] == k} for k in 'DL')
    print(sum(h[0] in 'FM' for h in hits), 'routines,', len(play), 'pages of 2 KB,', len(load - play), 'more while loading')


if __name__ == '__main__':
    sys.exit(main())
