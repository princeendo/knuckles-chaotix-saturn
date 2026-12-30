"""Build saturn/audio with synthetic tones, record it and measure sync, seeking and streaming while files load.

--chevoz skips Mednafen. Needs JANUS_ROOT. Recordings stay in build/.
"""
import math
import os
import random
import struct
import subprocess
import sys
import wave
from array import array
from pathlib import Path
from disc import build, chevoz, mednafen

RATE = 44100
FORMAT = '>13I'
FIELDS = 'magic pal done status underruns silent read_again ahead_min update_us load_us start_frames switch_frames retries'.split()
# Lengths are whole periods and whole QOA frames, so a perfect loop has no phase jump.
INTRO, LOOP, OTHER = (96, 92160), (48, 184320), (32, 184320)

def tone(path, *parts):
    data = array('h', (round(8000 * math.sin(2 * math.pi * i / period)) for period, n in parts for i in range(n)))
    if sys.byteorder == 'big':
        data.byteswap()
    with wave.open(str(path), 'wb') as w:
        w.setparams((1, 2, RATE, 0, 'NONE', ''))
        w.writeframes(data.tobytes())

def load(path):
    """Left and right channels as floats, from a 16-bit or 32-bit float stereo WAV."""
    data = Path(path).read_bytes()
    at, kind = 12, None
    while True:
        name, size = struct.unpack_from('<4sI', data, at)
        if name == b'fmt ':
            kind, channels, rate = struct.unpack_from('<HHI', data, at + 8)
            bits = struct.unpack_from('<H', data, at + 22)[0]
        if name == b'data':
            break
        at += 8 + size + size % 2
    if channels != 2 or rate != RATE or bits not in (16, 32):
        raise SystemExit(f'{path}: unexpected format')
    size = min(size, len(data) - at - 8) // (bits // 4) * (bits // 4)      # a killed recorder may leave size 0 or too long
    samples = array('f' if bits == 32 else 'h', data[at + 8:at + 8 + size])
    scale = 1 if bits == 32 else 1 / 32768
    return [x * scale for x in samples[::2]], [x * scale for x in samples[1::2]]

def ticks(right):
    """Start sample of every tick."""
    top = max(map(abs, right))
    found = []
    for i, x in enumerate(right):
        if abs(x) > top / 4 and (not found or i - found[-1] > RATE // 4):
            found.append(i)
    return found

def tones(left):
    """Runs of (period, first sample, samples, worst phase jump in samples). Windows of 96 samples hold whole periods."""
    runs, last = [], None
    table = {p: [(math.cos(2 * math.pi * i / p), math.sin(2 * math.pi * i / p)) for i in range(96)] for p in (96, 48, 32)}
    for at in range(0, len(left) - 96, 96):
        part = left[at:at + 96]
        level = math.sqrt(sum(x * x for x in part) / 96)
        best, phase = None, 0
        for p, t in table.items():
            c, s = sum(x * a for x, (a, _) in zip(part, t)), sum(x * b for x, (_, b) in zip(part, t))
            if level > 0.01 and math.hypot(c, s) / 96 > 0.6 * level:
                best, phase = p, math.atan2(s, c) / (2 * math.pi) * p
        if best and last and best == last[0]:
            runs[-1][3].append(abs((phase - last[1] + best / 2) % best - best / 2))
            runs[-1][2] += 96
        elif best or not runs or runs[-1][0]:
            runs.append([best, at, 96, []])
        else:
            runs[-1][2] += 96
        last = (best, phase) if best else None
    # The first and last window of a run may hold the edge between two sounds.
    return [(p, at, n, max(jumps[1:-1], default=0)) for p, at, n, jumps in runs]

def report(name, region, data, recording):
    r = dict(zip(FIELDS, struct.unpack_from(FORMAT, data)))
    print(name, r)
    if r['magic'] != 0x4B434155 or not r['done'] or r['status'] or r['pal'] != (region == 'pal'):
        raise SystemExit(f'{name}: failed')
    left, right = load(recording)
    runs = [t for t in tones(left) if t[2] > 96 * 4]
    first = next(i for i, t in enumerate(runs) if t[0] == INTRO[0] and t[2] > RATE)     # after the BIOS sound
    runs = runs[first:]
    begin = runs[0][1]
    found = ticks(right[begin:])
    gaps = [b - a for a, b in zip(found, found[1:])]
    usual = sorted(gaps)[len(gaps) // 2]
    near = [g for g in gaps if abs(g - usual) < RATE // 100]
    print(f'  {len(found)} ticks, {len(near)} intervals of 60 frames, {min(near)} to {max(near)} samples, {RATE*60*len(near)/sum(near):.3f} frames/s')
    for period, at, n, jump in runs:
        print(f'  {(at-begin)/RATE:7.3f} s for {n/RATE:7.3f} s: {"silence" if not period else f"{RATE/period:.0f} Hz, worst phase jump {jump:.2f} samples"}')
    # Intro once, then the loop alone, through the pack loads. Silence only between two sounds.
    if [t[0] for t in runs][:7] != [96, 48, None, 32, None, 96, 48] or max(t[3] for t in runs[:7]) > 0.5 \
            or any(abs(runs[i][2] - INTRO[1]) > 200 for i in (0, 5)) or r['underruns'] or r['silent'] or r['read_again'] or r['retries']:
        raise SystemExit(f'{name}: gap, jump or wrong order')

def main():
    os.environ['SDL_AUDIODRIVER'] = 'dummy'     # Mednafen records only with sound on. Keep it off the speakers.
    media = Path('build/audio')
    media.mkdir(parents=True, exist_ok=True)
    tone(media/'a.wav', INTRO, LOOP)
    tone(media/'b.wav', OTHER)
    (media/'data.bin').write_bytes(random.Random(1).randbytes(256 * 1024))
    subprocess.run([sys.executable, 'tools/pack.py', media/'AUDIO.PAK', str(256 * 1024), f'DATA={media}/data.bin'], check=True)
    for region in ('ntsc', 'pal'):
        d = build('audio', region, MEDIA=media)
        if region == 'ntsc':
            report('Chevoz ntsc', region, chevoz(d, 'audio', 3300, '--audio', d/'chevoz.wav'), d/'chevoz.wav')
        if '--chevoz' not in sys.argv:
            wav = (d/'mednafen.wav').resolve()
            wav.unlink(missing_ok=True)
            report(f'Mednafen {region}', region, mednafen(d, 'audio', region, FORMAT, 60,
                   '-sound', '1', '-sound.driver', 'sdl', '-sound.rate', str(RATE), '-soundrecord', str(wav)), wav)

if __name__ == '__main__':
    main()
