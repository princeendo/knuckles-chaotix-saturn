"""Build saturn/slice with a private replay pack and check it in Chevoz and Mednafen. --chevoz skips the Mednafen windows.

Needs JANUS_ROOT and the private captures of `make captures`.
"""
import json
import struct
import subprocess
import sys
from pathlib import Path
from disc import build, chevoz, mednafen

SLOT = 256 * 1024
RUNS = [('m-duo', 745, 676), ('m-swap', 351, 345), ('m-route', 20, 1027)]
FORMAT = '>8I' + '6I' * len(RUNS)

def report(name, data):
    magic, pal, done, status, load, retries, recovered, pads, *runs = struct.unpack_from(FORMAT, data)
    if magic != 0x4B43534C or not done or status or not recovered or pal != name.endswith('pal'):
        raise SystemExit(f'{name}: failed, magic {magic:x} done {done} pack status {status} recovered {recovered} pal {pal}')
    print(f'{name}: load {load} us, {retries} retried reads, damaged transition recovered, pads {pads:04x}')
    for (capture, _, count), r in zip(RUNS, zip(*[iter(runs)] * 6)):
        passes, exact, bad, worst, total, digest = r
        print(f'  {capture}: {exact}/{passes} exact, mean {total/passes:.0f} us, worst {worst} us, digest {digest:08x}')
        if exact != passes or passes != count:
            raise SystemExit(f'{name}: first difference at pass {bad}')
    return pads

def main():
    out = Path('build/slice')
    out.mkdir(parents=True, exist_ok=True)
    subprocess.run(['cc', '-O2', 'tools/motion.c', 'saturn/slice/motion.c', 'saturn/slice/snapshot.c', '-o', 'build/motion'], check=True)
    items = ['TABL=build/tables-ju.bin']
    for i, (capture, first, count) in enumerate(RUNS):
        subprocess.run(['build/motion', 'build/tables-ju.bin', f'build/{capture}', '-e', str(first), str(count), out/f'run{i}'],
                       check=True, stdout=subprocess.DEVNULL)
        items.append(f'RUN{i}={out}/run{i}')
    subprocess.run([sys.executable, 'tools/pack.py', out/'SLICE.PAK', str(SLOT), *items], check=True)
    # Pad 1 holds A and Right, pad 2 holds C and Left. Buttons are active low in SMPC order.
    pads = out/'pads.json'
    pads.write_text(json.dumps([{'frame': 1800, 'set': {'peripheral1': 'pad', 'peripheral2': 'pad', 'pad1a': 0x7b, 'pad2a': 0xbd}}]))
    for region in ('ntsc', 'pal'):
        d = build('slice', region, PACK=out/'SLICE.PAK')
        if region == 'ntsc':
            seen = report('Chevoz ntsc', chevoz(d, 'slice', 2100, '--input', pads, '--png', d/'slice.png'))
            if seen != 0x4824:
                raise SystemExit(f'pads read {seen:04x}')
        if '--chevoz' not in sys.argv:
            report(f'Mednafen {region}', mednafen(d, 'slice', region, FORMAT, 40))

if __name__ == '__main__':
    main()
