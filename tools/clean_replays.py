"""Drop only redundant second-pass RGB frames after replay comparison."""
import argparse
import hashlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FRAMES = {f'{n:04}.rgb' for n in range(119, 2520, 120)}


def identical(a, b):
    if any(p.is_symlink() or not p.is_file() for p in (a, b)):
        return False
    if a.samefile(b) or b.stat().st_nlink != 1 or a.stat().st_size != b.stat().st_size:
        return False
    return hashlib.sha256(a.read_bytes()).digest() == hashlib.sha256(b.read_bytes()).digest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true')
    args = parser.parse_args()
    total = count = 0
    for run in ('ju', 'eu', 'control-ju'):
        a, b = [ROOT / 'build' / f'{run}-{suffix}' for suffix in 'ab']
        if any(p.resolve() != p or not p.is_dir() for p in (a, b)):
            print(run, 'missing or redirected, skipped')
            continue
        names = {p.name for p in b.iterdir()}
        if names == {'trace.csv'}:
            continue
        if names != FRAMES | {'trace.csv'} or not all(identical(a / n, b / n) for n in names):
            print(run, 'unexpected inventory or mismatch, skipped')
            continue
        for name in sorted(FRAMES):
            size = (b / name).stat().st_size
            if args.apply:
                (b / name).unlink()
            total += size
            count += 1
        print(run, 'matched, keeping both traces')
    print('Removed' if args.apply else 'Would remove', count, 'frames,', total, 'bytes')


if __name__ == '__main__':
    main()
