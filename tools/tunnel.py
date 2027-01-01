"""Check tools/sh2.c, the special stage's 3D program on the host, against a recording of the original. Needs
POLYGONS=1 MODE=885850 sh tools/trace.sh ju tests/special.txt x2 1900
The recording's messages with the buttons go in, and every picture's polygons must come out in the same order with the same corners. Then again from the memory
that tools/course.py prepares for the Saturn, with the system's area out of bounds."""
import os
import subprocess
import sys
from pathlib import Path

from course import prepare

ROOT, FIRST = Path(__file__).resolve().parents[1], 436          # the frame whose buttons the first picture uses


def pictures(text):
    now, out = [], []
    for line in text.splitlines():
        value = line.split(',', 1)[1]
        if value == 'shown': out.append(now); now = []
        else: now.append(value)
    return [p for p in out if len(p) > 20]          # without empty ones, and one that is half loaded


def main():
    run = ROOT/'build/x2'
    sent = {}
    for line in (run/'events.csv').open():
        f = line.split(',')
        if f[4] == 'a15122' and f[2] == '0': sent[int(f[0])] = f[5]
    count = (max(sent) - FIRST) // 2 - 4
    (run/'pads.txt').write_text('\n'.join(sent.get(FIRST + 2 * n, '0') for n in range(count)))
    subprocess.run(['cc', '-O2', '-w', 'tools/sh2.c', '-o', 'build/sh2'], cwd=ROOT, check=True)
    prepare('local/ju.32x', 0, 3, run/'course.bin')
    theirs = pictures((run/'polygons.csv').read_text())
    return compare('original', theirs, run, count, {}) | compare('prepared', theirs, run, count, {'LOAD': str(run/'course.bin')})


def compare(name, theirs, run, count, options):
    p = subprocess.run(['build/sh2', 'local/ju.32x', run/'pads.txt', '0', '3', str(count)], cwd=ROOT, capture_output=True, text=True, check=True, env=dict(os.environ, **options))
    ours = pictures(p.stdout)
    same = 0
    while same < min(len(theirs), len(ours)) and theirs[same] == ours[same]: same += 1
    costs = sorted(int(line.split()[1]) for line in p.stderr.splitlines())
    print(f'{name}: {same} of {len(ours)} pictures equal from the first on, {sum(map(len, ours))} polygons; instructions in a picture: median {costs[len(costs) // 2]}, most {costs[-1]}')
    return same != len(ours)


if __name__ == '__main__':
    sys.exit(main())
