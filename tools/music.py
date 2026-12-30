"""Record every song of the game alone and find its loop, or every sound effect.

Usage: music.py [effects | number ...], hexadecimal. Needs `make replay`. Writes build/music/NN.wav, cut after one loop, and songs.csv
(number, samples, loop start sample or -1 when the song ends, frames from the request to the first sound). Effects go to build/effects with effects.csv
(number, samples, FM channels, PSG channels and drum voices used, -1 or -2 when it was still sounding). Game music, keep it in build/.
"""
import bisect
import csv
import subprocess
import sys
import wave
import os
import struct
from array import array
from collections import deque
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SONGS = range(1, 0x2A)          # the game's request routine treats higher numbers as effects
START, SECONDS = 1600, 300      # requested in an idle stage
END = START + 60 * SECONDS
SAMPLES = 735                   # the host emulator makes exactly this many per frame
BLEND = 882
OUT = Path('build/music')
EFFECTS, EFFECT_SECONDS = range(0x2A, 0x100), 12

LEVELS = '1bf8', '1bfa', '1bfc', '1bfe'                  # drum mailbox, one level and one number for each voice
DRUMS = dict(zip(('1bf9', '1bfb', '1bfd', '1bff'), LEVELS))    # sample 0 is a drum too

def notes(frames):
    """Per frame, the notes with their pitch and the drums started in it."""
    out, register, pitch, level = [], {}, {}, {}
    for frame in frames:
        found = []
        for address, value in frame:
            if address in ('4000', '4002'): register[address] = value
            elif address in ('4001', '4003'):
                n = register.get('4000' if address == '4001' else '4002', '0')
                if n[0] == 'a': pitch[address, n] = value
                elif n == '28' and address == '4001' and len(value) == 2:
                    c = int(value[1], 16)
                    port, k = '4001' if c < 4 else '4003', c & 3
                    found.append((value, pitch.get((port, f'a{4 + k}')), pitch.get((port, f'a{k}'))))
            elif address in LEVELS: level[address] = value
            elif address in DRUMS and (value, level.get(DRUMS[address], '0')) != ('0', '0'): found.append((address, value, level.get(DRUMS[address])))
        out.append(tuple(found))
    return out

def loop(frames):
    """(loop start frame, period) or None. The tempo is not a whole number of frames, so repeats may be one frame off."""
    started = notes(frames)
    n = len(started)
    events = [(i, e) for i, f in enumerate(started) for e in f]
    known = set(events)
    near = lambda i, e: (i, e) in known or (i - 1, e) in known or (i + 1, e) in known
    sample = [x for x in events if x[0] >= n - 1200][::4]
    if len(sample) < 20: return None
    found, earliest = [], n
    for period in range(300, n - 1200):
        if sum(near(i - period, e) for i, e in sample[:20]) < 17 or sum(near(i - period, e) for i, e in sample) < .95 * len(sample): continue
        # A period that already fails where a better one still holds cannot win.
        early = events[bisect.bisect(events, earliest + 240 + period, key=lambda e: e[0]):][:30] if earliest < n - period - 600 else []
        if early and sum(near(i - period, e) for i, e in early) < .75 * len(early): continue
        # Walk back while the song still agrees with itself one period earlier.
        first, recent, misses = n - period, deque(), 0
        for i, e in reversed(events):
            if i < period: break
            miss = not near(i - period, e)
            recent.append((i, miss))
            misses += miss
            while recent[0][0] >= i + 120: misses -= recent.popleft()[1]
            if misses > max(2, len(recent) // 4): break
            first = i - period
        found.append((first, period))
        earliest = min(earliest, first)
    if not found: return None
    # The true loop explains the song from its earliest point. A phrase that repeats near the end does not.
    period, first = min((p, f) for f, p in found if f <= earliest + 120)
    if n - period - first < 1200: return None
    # Two seconds later the tail of what came before has died away. Cut before the notes that stay on the same frames longest.
    def exact(at):
        return next((k for k in range(n - period - at) if started[at + k] != started[at + period + k]), n - period - at)
    seams = [at for at in range(first + 120, min(first + 120 + period, n - period - 1)) if started[at]]
    at = max(seams, key=lambda at: (min(exact(at), 120), -at), default=None)
    return (at, period) if at is not None else None

def capture(number, seconds=SECONDS):
    name, end = f'n-{number:02x}', START + 60 * seconds
    env = dict(os.environ, SONG=f'{START} {number:x}', SOUND=f'{START},{end}')
    subprocess.run(['sh', 'tools/trace.sh', 'ju', 'tests/idle.txt', name, str(end)], env=env, check=True, capture_output=True)
    frames = [[] for _ in range(end - START)]
    with Path(f'build/{name}/sound.csv').open() as f:
        for frame, address, value in csv.reader(f):
            if int(frame) >= START: frames[int(frame) - START].append((address, value))
    frames = [tuple(f) for f in frames]
    pcm = Path(f'build/{name}/sound.pcm')
    data = pcm.read_bytes()
    pcm.unlink()
    return number, frames, data

def finish(number, frames, data):
    """Cut and write one recording, return its songs.csv row or None for silence."""
    size = 4 * SAMPLES
    level = [max(map(abs, struct.unpack(f'<{size // 2}h', data[i:i + size]))) for i in range(0, len(data), size)]
    sounding = [i for i, x in enumerate(level) if x > 60]
    if not sounding: return None
    begin, end, start = sounding[0], sounding[-1] + 1, -1
    if end > len(level) - 120:
        found = loop(frames)
        if not found: return number, len(level) * SAMPLES, -2, begin       # still playing and no loop found
        first, period = found
        first = max(first, begin)
        end, start = first + period, (first - begin) * SAMPLES
    sound = array('h', data[begin * size:end * size])
    if start >= 0:
        # Blend the last 20 ms into what precedes the loop start, so the jump back is continuous.
        n = 2 * BLEND
        for i in range(n):
            sound[i - n] = round(sound[i - n] + (sound[2 * start - n + i] - sound[i - n]) * (i // 2 + 1) / BLEND)
    with wave.open(str(OUT/f'{number:02x}.wav'), 'wb') as w:
        w.setparams((2, 2, 44100, 0, 'NONE', ''))
        w.writeframes(sound.tobytes())
    return number, (end - begin) * SAMPLES, start, begin

def effect(number):
    _, frames, data = capture(number, EFFECT_SECONDS)
    size = 4 * SAMPLES
    level = [max(map(abs, struct.unpack(f'<{size // 2}h', data[i:i + size]))) for i in range(0, len(data), size)]
    sounding = [i for i, x in enumerate(level) if x > 60]
    if not sounding: return None
    begin, end = sounding[0], sounding[-1] + 1
    fm, drums, psg = set(), set(), set()
    for f in notes(frames):
        for name, *_ in f:
            if name.startswith('1b'): drums.add((int(name, 16) - 0x1BF8) // 2)
            else: fm.add(name[1])
    for address, value in (w for f in frames for w in f):
        value = int(value, 16)
        if address == '7f11' and value & 0x90 == 0x90 and value & 15 != 15: psg.add(value >> 5 & 3)
    with wave.open(str(Path('build/effects')/f'{number:02x}.wav'), 'wb') as w:
        w.setparams((2, 2, 44100, 0, 'NONE', ''))
        w.writeframes(data[begin * size:end * size])
    return f'{number:02x}', (end - begin) * SAMPLES, len(fm), len(psg), len(drums), -2 if end > len(level) - 30 else -1

def effects():
    out = Path('build/effects')
    out.mkdir(exist_ok=True)
    with ThreadPoolExecutor(6) as pool: rows = [r for r in pool.map(effect, EFFECTS) if r]
    with (out/'effects.csv').open('w') as f: csv.writer(f).writerows(rows)
    for r in rows: print(f'{r[0]}: {r[1] / 44100:5.2f} s, {r[2]} FM, {r[3]} PSG, {r[4]} drums{", still sounding" if r[5] == -2 else ""}')

def main():
    capture(0x20, 1)        # alone, so a changed capture tool is built once and not by every job
    if sys.argv[1:] == ['effects']: return effects()
    OUT.mkdir(exist_ok=True)
    numbers = [int(x, 16) for x in sys.argv[1:]] or list(SONGS)
    rows = []
    with ThreadPoolExecutor(6) as pool:
        for got in pool.map(capture, numbers):
            row = finish(*got)
            text = 'silent' if not row else f'{row[1] / 44100:7.2f} s, ' + {-1: 'ends', -2: 'NO LOOP FOUND'}.get(row[2], f'loops to {row[2] / 44100:.2f} s')
            print(f'{got[0]:02x}: {text}', flush=True)
            if row: rows.append(row)
    with (OUT/'songs.csv').open('w') as f:
        csv.writer(f).writerows((f'{n:02x}', *rest) for n, *rest in rows)

if __name__ == '__main__':
    main()
