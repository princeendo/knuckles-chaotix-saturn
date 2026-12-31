"""Sample every song's FM instruments with short loops, so that its sounds fit sound RAM, and play all songs on Saturn.

Usage: bank.py [--chevoz | --pal] [--effects | number ...], for songs or a test of every effect in both emulators, Chevoz alone or Mednafen in PAL. Mednafen plays in real time. Needs numpy (`make song` supplies it), JANUS_ROOT and the output of `make music`.
Writes the disc to build/song-<region> and one recording per song to build/song. Game music, keep it in build/.
 Every candidate (how long the attack, which pitches share it) is played back on the host
as the SCSP will play it and compared with the original chip's note. The best mix for the budget wins.
"""
import csv
import itertools
import math
import os
import struct
import sys
import wave
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import numpy as np
from audio import load
from disc import build, chevoz, mednafen
from pack import pack
from song import EXECUTE, PSG, Chip, Memory, convert, first_heard, encode, hertz, log, played

RATE = 44100
ATTACKS = (.03, .06, .12, .25, .5, 1.)      # seconds kept before the loop
SPANS = (0, 1, 2, 3, 4, 6)                  # semitones that may share a sample
CYCLES = .045                               # shortest loop in seconds, long enough to keep slow beating bearable
HEARD = 2.5                                 # seconds of a note that are compared
CUT = 4.6                                   # a sample keeps all but this power of ten of the note's energy
FADE = 10                                   # frames of a note's end that release needs
DECAY = [None if r < 1 else t for r, t in enumerate([0, 118200, 88600, 59100, 44300, 29600, 22200, 14800, 11100, 7400, 5500, 3700, 2800,
         1800, 1400, 920, 690, 460, 340, 230, 170, 110, 85, 57, 43, 28, 22, 14, 11, 7.1, 5.4, 3.6])]   # ms for 96 dB, SCSP rate 0 to 31, no key scaling

def slope(rate):
    """dB per second of an SCSP decay rate, as Chevoz and Mednafen play it."""
    return 89600 / DECAY[rate] if rate else 0

def envelope(x, rate=RATE, step=735):
    """Loudness in dB at every 60th of a second."""
    n = int(rate * .025)
    power = np.concatenate([[0], np.cumsum(np.concatenate([x[:n // 2][::-1], x, np.zeros(n)]) ** 2)])
    at = np.arange(0, len(x), step)
    return 10 * np.log10((power[at + n] - power[at]) / n + 1e-3)

def resample(x, positions):
    """Band-limited enough: x is already oversampled, so cubic interpolation will do."""
    i = np.floor(positions).astype(int)
    f = positions - i
    p = np.concatenate([[0], x, np.zeros(4)])
    i = np.minimum(i, len(x))
    a, b, c, d = p[i], p[i + 1], p[i + 2], p[i + 3]
    return b + .5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)))

def shape(x, rate):
    """Ready x for storing at rate: nothing above its Nyquist limit, and the treble raised by what the SCSP's straight lines
    between samples will take away, up to 6 dB."""
    s = np.fft.rfft(x, 2 * len(x))
    f = np.linspace(0, RATE / 2, len(s)) / rate
    s *= np.clip((.5 - f) / .03, 0, 1) / np.sinc(np.minimum(f, .45)) ** 2
    return np.fft.irfft(s)[:len(x)]

EDGES = np.unique(np.round(np.geomspace(2, 700, 28)).astype(int))
WINDOW = np.hanning(1764)
def picture(x):
    """Loudness in dB per 20 ms and band."""
    x = np.concatenate([x, np.zeros(1764)])
    frames = np.lib.stride_tricks.sliding_window_view(x, 1764)[::882] * WINDOW
    power = np.add.reduceat(np.abs(np.fft.rfft(frames)) ** 2, EDGES, axis=1)
    return 10 * np.log10(power + 1e4)

def difference(a, b):
    """Mean difference in dB between two pictures, counting what lies within 45 dB of the note's loudest band."""
    n = min(len(a), len(b))
    a, b, floor = a[:n], b[:n], a.max() - 45
    weight = np.maximum(0, np.maximum(a, b) - floor)
    return float((weight * abs(np.maximum(a, floor) - np.maximum(b, floor))).sum() / max(1, weight.sum()))

class Sound:
    """One sample as stored: floats, loop start (or None), rate, decay rate and the loudness curve after the loop starts."""
    def __init__(self, x, f0, attack, hold, share=1, bits=16):
        """x is the original note at 44,100 Hz, hold the seconds it is needed for, share how much of its bandwidth to keep."""
        spectrum = np.abs(np.fft.rfft(x[:RATE])) ** 2
        above = np.cumsum(spectrum[::-1])[::-1] / max(1e-9, spectrum.sum())
        quiet = np.flatnonzero(above < 10 ** -CUT)
        top = (quiet[0] / len(spectrum) if len(quiet) else 1) * RATE / 2
        rate = max(4000, min(22050, top * 2.3) * share)
        periods = max(2, 2 * math.ceil(CYCLES * f0 / 2))
        loop = periods / f0
        self.start = None
        self.decay, self.curve = 0, None
        if attack is not None and attack + loop < hold * .9:
            count = max(16, round(loop * rate))
            rate = count / loop                       # whole samples per loop
            self.start = round(attack * rate)
            attack = self.start / rate
            dB = envelope(x)
            at = np.arange(len(dB)) / 60
            after = (at >= attack) & (at <= max(attack + .1, hold))
            fall = 0
            if after.sum() > 2:
                level = np.maximum(dB[after], dB.max() - 60)
                fall = max(0, -np.polyfit(at[after], level, 1)[0])
            # The start is lifted by what the decay takes, and the volume has about 11 dB to spare for that.
            fall = min(fall, 8 / max(attack, .01))
            self.decay = max((r for r in range(32) if slope(r) * attack <= 9), key=lambda r: -abs(slope(r) - fall)) if fall > .8 else 0
            fall = slope(self.decay)
            here = np.interp(attack, at, dB)
            self.curve = np.where(at > attack, np.maximum(dB, dB.max() - 70) - here + fall * (at - attack), 0)     # what the volume must add
            # Flat from the loop start on, and lifted before it by what the decay will take away.
            t = np.arange(len(x)) / RATE
            gain = np.where(t < attack, 0, here - np.interp(t, at, dB)) + fall * np.minimum(t, attack)
            x = x * 10 ** (np.minimum(gain, 60) / 20)
        ratio = RATE / rate
        x = shape(x, rate)
        if self.start is None:
            self.x = resample(x, np.arange(int(min(hold, len(x) / RATE - .001) * rate)) * ratio)
        else:
            y = resample(x, np.arange(self.start + 2 * count) * ratio)
            fade = min(count // 2, self.start)
            mix = np.linspace(0, 1, fade, endpoint=False)
            end = self.start + count
            y[end - fade:end] = y[end - fade:end] * (1 - mix) + y[self.start - fade:self.start] * mix
            self.x = y[:end]
        self.rate, self.f0, self.bits = rate, f0, bits
        if bits == 8:
            step = max(1e-9, abs(self.x).max()) / 127
            self.x = np.round(self.x / step) * step

    def play(self, f, seconds):
        """The note as the SCSP will give it, without the 8 or 16 bit rounding."""
        n = int(seconds * RATE)
        p = np.arange(n) * (self.rate * f / self.f0 / RATE)
        t = np.arange(n) / RATE
        end = len(self.x)
        if self.start is None:
            i = np.minimum(p.astype(int), end - 1)
            y = np.where(p < end - 1, self.x[i] + (self.x[np.minimum(i + 1, end - 1)] - self.x[i]) * (p - i), 0)
            return y
        q = np.where(p < end, p, self.start + (p - self.start) % (end - self.start))
        i = q.astype(int)
        after = np.where(i + 1 < end, i + 1, self.start)
        y = self.x[i] + (self.x[after] - self.x[i]) * (q - i)
        return y * 10 ** ((np.interp(t, np.arange(len(self.curve)) / 60, self.curve) - slope(self.decay) * t) / 20)

def choices(notes, small=False):
    """notes: {(patch, frequency): [longest frames, total frames]}. Per patch, a list of groupings, each a list of
    (frequencies, [(bytes, error weighted by playing time, Sound)]). small also tries 8 bits and lower rates."""
    chip, out = Chip(), []
    patches = {}
    for (patch, f), use in notes.items(): patches.setdefault(patch, {})[f] = use
    for patch, uses in patches.items():
        order = sorted(uses, key=hertz)
        heard = {f: min(HEARD, uses[f][0] / 60 + .05) for f in order}
        true = {f: picture(np.array(chip.note(patch, f, math.ceil(heard[f] * 60)), float)[:int(heard[f] * RATE)]) for f in order}
        groupings, seen = [], {}
        for span in SPANS:
            left, grouping = order, []
            while left:
                group = tuple(f for f in left if hertz(f) <= hertz(left[0]) * 2 ** ((span + .3) / 12))
                left = left[len(group):]
                if group not in seen: seen[group] = candidates(chip, patch, group, uses, true, small)
                grouping.append((group, seen[group]))
            groupings.append(grouping)
        out.append((patch, groupings))
    return out

def candidates(chip, patch, group, uses, true, small):
    root = max(group[len(group) // 3:][:max(1, len(group) // 2)], key=lambda f: uses[f][1])
    hold = max((uses[f][0] + FADE) / 60 * max(1, hertz(f) / hertz(root)) for f in group)
    x = np.array(chip.note(patch, root, min(math.ceil(hold * 60), 60 * 8 + FADE) + 1), float)
    out = []
    for attack, (share, bits) in itertools.product((*ATTACKS, None), ((1, 8), (.7, 8), (.5, 8)) if small else ((1, 16),)):
        s = Sound(x, hertz(root), attack, hold, share, bits)
        if attack is not None and s.start is None or len(s.x) > 0xFFFF: continue          # a slot counts samples in 16 bits
        error = sum(uses[f][1] * difference(true[f], picture(s.play(hertz(f), min(HEARD, uses[f][0] / 60 + .05)))) for f in group)
        out.append((len(s.x) * bits // 8 + 2, error, s))
    return out

def choose(options, budget):
    """[(patch, group, Sound)] with the least total error that fits the budget, or None. Bisects the price of a byte."""
    def at(price):
        picks, size, error = [], 0, 0
        for patch, groupings in options:
            best = min((sum(min(b * price + e for b, e, _ in c) for _, c in g), i) for i, g in enumerate(groupings))[1]
            for group, c in groupings[best]:
                b, e, s = min(c, key=lambda c: c[0] * price + c[1])
                picks.append((patch, group, s))
                size += b
                error += e
        return picks, size, error
    low, high = 1e-9, 1e6
    if at(low)[1] <= budget: return at(low)
    if at(high)[1] > budget: return None
    for _ in range(50):
        middle = math.sqrt(low * high)
        if at(middle)[1] <= budget: high = middle
        else: low = middle
    return at(high)

FIRST = 1600                                # tools/music.py requests the song at this frame
MUSIC = 336 * 1024                          # sound RAM for music. The rest of the 512 KB is for effects.
ROOM = {'28': 508 * 1024}                   # this medley needs nearly all of it
ROOM |= dict.fromkeys(('1b', '20'), 192 * 1024)      # read while the game goes on, and at full size these start late

READ = .8 * 2048                            # bytes a frame that saturn/play surely reads while a song already plays

def song(number, length, start, begin, parts=('fm', 'psg', 'drum')):
    """(samples, song, facts) for one row of build/music/songs.csv."""
    first, last = FIRST + max(0, begin - 2), FIRST + begin + length // 735
    again = FIRST + begin + start // 735 if start >= 0 else None
    writes, drums = log(f'build/n-{number}/sound.csv', last)
    memory = Memory(Path('local/ju.32x').read_bytes())
    for frame, hits in drums.items():
        if frame >= first:
            for _, word in hits: memory.drum(word & 255)
    fixed = len(memory.data)
    uses = played(writes, first, last)
    got = choose(choices(uses), ROOM.get(number, MUSIC) - fixed)
    if not got: raise SystemExit(f'song {number} does not fit')
    picks, _, error = got
    for patch, group, sound in picks: memory.instrument(patch, group, sound)
    # Again with the samples in the order in which they are first heard, so that a song can start before all of it is read.
    heard = first_heard(convert(memory, writes, drums, first, last, again, parts))
    todo = [(heard.get(d[0], last), 1, n, None, None) for n, d in memory.drums.items()]
    todo += [(heard.get(memory.notes[p[0], p[1][0]].address, last), 0, i, *p[1:]) for i, p in enumerate(picks)]
    lost = sum(t[0] == last for t in todo)
    memory = Memory(memory.rom)
    head = len(memory.data)
    for frame, is_drum, i, group, sound in sorted(todo, key=lambda t: t[:3]):
        memory.drum(i) if is_drum else memory.instrument(picks[i][0], group, sound)
        head = max(head, len(memory.data) - int(frame * READ))
    frames = convert(memory, writes, drums, first, last, again, parts)
    data = encode(frames, None if again is None else again - first)
    return memory.data, data, dict(head=head, unheard=lost, error=error / sum(u[1] for u in uses.values()), drums=fixed, samples=len(picks), notes=len(uses),
                                   writes=sum(map(len, frames)), most=max(map(len, frames[1:])))

def turn(frames):
    """The frame a sustained effect returns to: and its period: where its last frames start to repeat. A held tone repeats empty frames."""
    tail = frames[-100:]
    for period in range(1, 51):
        if tail[period:] == tail[:-period]:
            at = len(frames) - period
            while at and frames[at - 1] == frames[at - 1 + period]: at -= 1
            return at, period
    raise SystemExit('a sustained effect does not repeat')

EFFECTS = range(0x2A, 0x6F)
VOICE = 6                                   # slots of one effect

def effects():
    """(samples for sound RAM at MUSIC, table and data for saturn/common/music.c, facts). Every effect at once."""
    with open('build/effects/effects.csv') as f: rows = {int(r[0], 16): list(map(int, r[1:])) for r in csv.reader(f)}
    memory, uses, logs = Memory(b''), {}, {}
    # The square waves and noise lie at the start of every song's samples.
    memory.data = memory.data.ljust(MUSIC, b'\0')
    for n, (length, *_, end) in rows.items():
        last = FIRST + 720 if end == -2 else FIRST + length // 735 + 4
        writes, drums = logs[n] = log(f'build/n-{n:02x}/sound.csv', last)
        if any(f >= FIRST for f in drums): raise SystemExit(f'effect {n:02x} uses drums')
        logs[n] = writes, last
        found = played(writes, FIRST, last)
        for key, (longest, total) in found.items():
            use = uses.setdefault(key, [0, 0])
            use[0], use[1] = max(use[0], min(longest, 150)), use[1] + 60 * total / sum(t for _, t in found.values())    # each effect weighs the same
    picks, _, error = choose(choices(uses, True), 0x80000 - MUSIC)
    for patch, group, sound in picks: memory.instrument(patch, group, sound)
    table, data, most = b'', b'', 0
    for n in EFFECTS:
        if n not in rows:
            table += bytes(8)
            continue
        writes, last = logs[n]
        frames = convert(memory, writes, {}, FIRST, last)
        # Only the slots that sound: FM channels that start a note, PSG channels that are not muted throughout.
        used = {w >> 21 for f in frames[:-1] for w in f if w != EXECUTE and not w >> 17 & 15 and w & 0x800 and w >> 21 < PSG}
        used |= {w >> 21 for f in frames[:-1] for w in f if w != EXECUTE and w >> 17 & 15 == 6 and w >> 21 >= PSG and w & 255 < 255}
        place = {slot: i for i, slot in enumerate(sorted(used))}
        if len(place) > VOICE: raise SystemExit(f'effect {n:02x} needs {len(place)} slots')
        kept = []
        for f in frames:
            g = [w if w == EXECUTE else place[w >> 21] << 21 | w & 0x1FFFFF for w in f if w == EXECUTE or w >> 21 in place]
            kept.append(g if any(w != EXECUTE for w in g) else [])
        while len(kept) > 1 and not kept[0]: kept.pop(0)
        again = None
        if rows[n][-1] == -2:
            kept.pop()                      # the final key off
            again, period = turn(kept)
            kept = kept[:again + period]
        code = encode(kept, again)
        table += struct.pack('>2I', 8 * len(EFFECTS) + len(data), len(code))
        data += code
        most = max(most, len(place))
    return memory.data[MUSIC:], table + data, dict(error=error / sum(u[1] for u in uses.values()), samples=len(picks), slots=most)

MAGIC, HEAD, SONGS = 0x4B43534E, 5, 41
LAYOUT = f'>{HEAD + SONGS + len(EFFECTS)}I'

def bands(x):
    """Loudness in dB per 50 ms in five bands from 60 Hz to 16 kHz."""
    n = 4410
    spectrum = np.abs(np.fft.rfft(np.lib.stride_tricks.sliding_window_view(x, n)[::n // 2] * np.hanning(n))) ** 2
    edges = [int(f * n / RATE) for f in (60, 250, 1000, 4000, 10000, 16000)]
    return np.stack([10 * np.log10(spectrum[:, a:b].sum(1) + 1e-2) for a, b in zip(edges, edges[1:])], 1)

def compare(got, want, lags=range(-12, 13)):
    """(correlation, mean dB per band, lag in 50 ms) of a recording against the original at equal loudness, at the best lag."""
    got = got * math.sqrt((want ** 2).mean() / max(1e-9, (got ** 2).mean()))
    b = bands(want)
    floor = b.max() - 50
    b = np.maximum(b, floor)
    index = np.arange(len(b))
    def at(a, lag):
        j = np.round(index * 60 / 59.923 + lag).astype(int)        # the host recording runs 0.13% fast
        ok = (j >= 0) & (j < len(a))
        return a[j[ok]], b[ok]
    def score(a, lag): return np.corrcoef(*(v.ravel() for v in at(a, lag)))[0, 1]
    whole = np.maximum(bands(got), floor)
    lag = max(lags, key=lambda k: score(whole, k))
    # Notes are sharper than the 50 ms steps, so also try steps that start in between.
    tries = [(np.maximum(bands(got[shift:]), floor), lag - (shift > 1102)) for shift in range(0, 2205, 441)]
    a, k = max(tries, key=lambda t: score(*t))
    x, y = at(a, k)
    return float(np.corrcoef(x.ravel(), y.ravel())[0, 1]), (x - y).mean(0), lag

# Effects that measure worse, reported but not failed: a faint low thump of the original's PSG is missing in the first three,
# the others clip in the original chip or restart a slow note in the middle of its attack.
KNOWN = '2b', '39', '4a', '43', '64', '6e'

def judge(sound, starts, song, rate, media, name):
    """Compare every effect with its recording, save them in a row, and return those that differ too much."""
    with open('build/effects/effects.csv') as f: rows = list(csv.reader(f))
    if starts[0x6A - 0x2A] == 0: raise SystemExit('the test did not run')
    # The program counts from its own start. Take the offset at which the first long effect fits best.
    original = {int(r[0], 16): np.array(load(f'build/effects/{r[0]}.wav'), float) for r in rows}
    mono = sound.mean(1)
    def rough(x): return np.sqrt((x[:len(x) // 735 * 735].reshape(-1, 735) ** 2).mean(1))
    whole, template, places = rough(mono), [], []
    for n in range(0x2A, 0x32):
        part = rough(original[n].mean(0))[:240]
        template.append(part)
        places.append(round(starts[n - 0x2A] / rate * 60))
    def like(x, y): return float(np.corrcoef(x, y)[0, 1]) if x.std() and y.std() else 0.
    def fit(k): return sum(like(whole[p + k:p + k + len(t) + 20], np.pad(t, (0, 20))) for t, p in zip(template, places))
    boot = max(range(0, 1200), key=fit)
    bad, out, found = [], [], []
    for r in rows:
        n = int(r[0], 16)
        want = original[n].mean(0)[:4 * RATE]
        begin = int((boot / 60 + starts[n - 0x2A] / rate) * RATE)
        got = mono[max(0, begin - 2205):begin + len(want) + 4410]
        a, b = (10 * np.log10(np.abs(np.fft.rfft(x, 4 * RATE + 8820)) ** 2 + 1e-3) for x in (got, want))
        def power(x): return np.array([10 * math.log10((10 ** (x[int(p * len(x) / 22050):int(q * len(x) / 22050)] / 10)).sum()) for p, q in zip((60, 250, 1000, 4000), (250, 1000, 4000, 10000))])
        pa, pb = power(a), power(b)
        loud = pb > pb.max() - 20
        gain = 10 * math.log10(max(1e-9, (got ** 2).sum()) / (want ** 2).sum())
        x, y = rough(got), rough(want)
        follow = max(like(np.pad(y, (k, max(0, len(x) - len(y) - k)))[:len(x)], x) for k in range(0, 8))
        found.append((r[0], gain, follow, pa - pb, loud))
        for x in (original[n].T[:3 * RATE], sound[begin:begin + min(len(want), 3 * RATE) + 4410]): out += [x, np.zeros((RATE // 3, 2))]
        out.append(np.zeros((RATE // 2, 2)))
    # The emulators play everything at slightly different levels, music too, so judge against the middle effect.
    level = float(np.median([f[1] for f in found]))
    print(f'  {name} plays {level:+.1f} dB against the recordings')
    for number, gain, follow, off, loud in found:
        good = abs(gain - level) < 5 and abs((off - level)[loud]).max() < 8
        print(f'  {name} effect {number} loudness {gain:+.1f} dB, shape {follow:.2f}, bands', *(f'{v:+.1f}' if l else 'quiet' for v, l in zip(off, loud)),
              '' if good else 'KNOWN' if number in KNOWN else 'POOR')
        if not good and number not in KNOWN: bad.append((name, number))
    begin = int((boot / 60 + song / rate) * RATE)
    for file, x in ((f'effects-{name}.wav', np.concatenate(out)), (f'effects-over-song-{name}.wav', sound[begin:begin + 30 * RATE])):
        with wave.open(str(media/file), 'wb') as w:
            w.setparams((2, 2, RATE, 0, 'NONE', ''))
            w.writeframes((np.clip(x, -1, 1) * 32767).astype('<i2').tobytes())
    return bad

def main():
    os.environ['SDL_AUDIODRIVER'] = 'dummy'
    test = '--effects' in sys.argv
    names = ['01'] if test else [a.lower() for a in sys.argv[1:] if a[0] != '-']
    with open('build/music/songs.csv') as f: rows = [(r[0], *map(int, r[1:])) for r in csv.reader(f) if not names or r[0] in names]
    entries, failed = [], []
    media = Path('build/song')
    media.mkdir(exist_ok=True)
    with ProcessPoolExecutor() as pool:
        for i, (row, (ram, data, facts)) in enumerate(zip(rows, pool.map(song, *zip(*rows)))):
            print(row[0], f'{len(ram) / 1024:4.0f} KB samples, {len(data) / 1024:3.0f} KB song,', ', '.join(f'{k} {round(v, 2)}' for k, v in facts.items()), flush=True)
            entries += [(f'W_{i + 1:02X}', ram), (f'N_{i + 1:02X}', data)]
    ram, data, facts = effects()
    print(f'effects {len(ram) / 1024:.0f} KB samples, {len(data) / 1024:.0f} KB data,', ', '.join(f'{k} {round(v, 2)}' for k, v in facts.items()), flush=True)
    entries += [('FX_W', ram), ('FX_D', data)] + [('TEST', b'1')] * test
    (media/'SONG.PAK').write_bytes(pack(entries, 0x80000))
    pal = '--pal' in sys.argv
    region, rate = ('pal', 49.920) if pal else ('ntsc', 59.826)
    d = build('song', region, MEDIA=media)
    seconds = 69 * 330 / rate + 70 if test else sum(r[1] / RATE + 9 for r in rows) + 30
    runs = {} if pal else {'chevoz': lambda wav: chevoz(d, 'song', int(seconds * 60), '--audio', wav)}
    if '--chevoz' not in sys.argv:
        runs['mednafen'] = lambda wav: mednafen(d, 'song', region, LAYOUT, int(seconds) + 20, '-sound', '1', '-sound.driver', 'sdl',
                                                '-sound.rate', '44100', '-soundrecord', str(wav))
    for name, run in runs.items():
        wav = (d/f'{name}.wav').resolve()
        wav.unlink(missing_ok=True)
        magic, pal_seen, done, status, worst, *starts = struct.unpack_from(LAYOUT, run(wav))
        print(name, dict(done=done, status=status, worst_us=worst))
        if magic != MAGIC or not done or status or pal_seen != pal: raise SystemExit(f'{name}: failed')
        sound = np.array(load(wav), float).T
        if test:
            failed += judge(sound, starts[SONGS:], starts[0], rate, media, name)
            continue
        boot = None             # the program counts from its own start, the recording from power-on
        for row, start in zip(rows, starts):
            want = np.array(load(f'build/music/{row[0]}.wav'), float).mean(0)
            if boot is None: boot = compare(sound[int(start / rate * RATE):][:len(want) + RATE * 30].mean(1), want, range(600))[2] * .05
            begin = int((boot + start / rate) * RATE)
            part = sound[begin:begin + len(want) + RATE * 4]
            score, dB, _ = compare(part.mean(1), want)
            # After one pass the song must go on from its loop point, as the recording does.
            again = ''
            if row[2] >= 0:
                tail = want[row[2]:][:RATE * 4]
                after = compare(sound[begin + int(len(want) * 60 / 59.923):][:len(tail) + RATE].mean(1), tail)[0]
                again = f', after the loop {after:.3f}'
            good = score > .85 and abs(dB[:4]).max() < 6 and (not again or after > .8)
            if not good: failed.append((name, row[0]))
            print(f'  {name} {row[0]} match {score:.3f}{again}, dB by band', *(f'{v:+.1f}' for v in dB), '' if good else 'POOR', flush=True)
            level = 2600 / 32768 / max(1e-9, math.sqrt((part ** 2).mean()))
            with wave.open(str(media/f'{row[0]}-{name}{"-pal" if pal else ""}.wav'), 'wb') as w:
                w.setparams((2, 2, RATE, 0, 'NONE', ''))
                w.writeframes((np.clip(part * level, -1, 1) * 32767).astype('<i2').tobytes())
    if failed: raise SystemExit(f'poor match: {failed}')

if __name__ == '__main__':
    main()
