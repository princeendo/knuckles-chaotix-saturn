"""Turn a song's logged chip writes into SCSP register writes.

The notes come from the Z80's YM2612 and PSG writes and its drum mailbox, logged by tools/music.py. Each FM instrument is sampled
from the host emulator's YM2612 (tools/bank.py chooses the samples), and the SCSP plays those samples. An owner's listening test
rejected imitating the FM with SCSP slots. The original sequencer runs on the host only: the Saturn plays the converted song.
"""
import csv
import ctypes
import math
import struct
from collections import namedtuple
from pathlib import Path
from pwm import BASE

FM, PSG, DRUM = 0, 6, 10        # first SCSP slot of each part
WORDS = 12
FRAME, EXECUTE = 0xFFFF0000, 0xFFFE0000
YM = 7670453 / 144              # YM2612 samples per second
PSG_CLOCK = 3579545 / 32
# Attenuation of each part in 0.376 dB steps, set so the parts match the original's separate recordings.
LEVEL = {'fm': 35, 'psg': 34, 'noise': 66, 'drum': 19}
SLOW = 20                       # attack rates under this take longer than a few frames
SHARPEN = .2                    # of drums, set against the original's separate recording
CARRIERS = ((3,), (3,), (3,), (3,), (1, 3), (1, 2, 3), (1, 2, 3), (0, 1, 2, 3))       # by algorithm, operators 0 to 3

def pitch(ratio):
    """OCT and FNS word for a playback rate relative to 44,100 Hz."""
    if ratio <= 0: return 0x4000            # -8 octaves, as good as stopped
    octave = max(-8, min(7, math.floor(math.log2(ratio))))
    return (octave & 15) << 11 | max(0, min(1023, round((ratio / 2 ** octave - 1) * 1024)))

def rate(r, scale):
    """SCSP rate for a YM2612 one. Both double every four effective steps and SCSP step n takes as long as YM2612 step n + 2."""
    if not r: return 0
    e = min(63, 2 * r + scale)
    # shortcut: half steps are rounded, up to 15% in envelope time. KRS could supply them in a real port.
    return max(1, min(31, 31 if e >= 62 else round((e - 2) / 2)))

class Chip:
    """The host emulator's YM2612, one channel at a time."""
    def __init__(self):
        self.core = ctypes.CDLL(str(Path('build/pico/picodrive_libretro.dylib').resolve()))
        self.core.YM2612Init_(7670453, 44100, 0)

    def write(self, n, value):
        self.core.YM2612Write_(0, n)
        self.core.YM2612Write_(1, value)

    def note(self, patch, frequency, frames):
        """Mono samples of one held note at full volume. Several carriers together would clip there, which the game's volumes avoid,
        so they are rendered 12 dB down and scaled up."""
        carriers = CARRIERS[patch[0] & 7]
        down = 16 if len(carriers) > 1 else 0
        self.core.YM2612ResetChip_()
        self.write(0x2B, 0)
        self.write(0xB0, patch[0])
        self.write(0xB4, 0xC0)
        for op, registers in enumerate(patch[1:]):
            for base, value in zip(range(0x30, 0x90, 0x10), registers):
                self.write(base + (0, 8, 4, 12)[op], min(127, value + down) if base == 0x40 and op in carriers else value)
        self.write(0xA4, frequency >> 8)
        self.write(0xA0, frequency & 255)
        n = frames * 735
        buffer = (ctypes.c_int32 * (2 * n + 64))()
        # The chip works out how the pitch speeds up the attack only when it runs. Without this the fastest attacks never start.
        self.core.YM2612UpdateOne_(buffer, 16, 1, 1)
        self.write(0x28, 0xF0)
        for at in range(0, n, 735):
            self.core.YM2612UpdateOne_(ctypes.byref(buffer, 8 * at), 735, 1, 1)
        return [4 * v for v in buffer[0:2 * n:2]] if down else buffer[0:2 * n:2]

# where a sample is, its loop start or None, its length, playback rate per hertz, peak, decay rate and later loudness changes in dB
Note = namedtuple('Note', 'address start length rate top decay curve bits')

class Memory:
    """Sound RAM: square waves, noise, drums and sampled instruments."""
    def __init__(self, rom):
        self.data, self.rom, self.drums, self.notes = b'', rom, {}, {}
        # One 64-sample square per octave, with only the harmonics that fit, so high notes stay clean.
        self.squares = []
        for n in range(8):
            wave = [sum(math.sin(2 * math.pi * h * i / 64) / h * (math.pi * h / 64 / math.sin(math.pi * h / 64)) ** 2     # as SHARPEN
                        for h in range(1, max(2, min(32, 64 >> n)), 2)) for i in range(64)]
            self.squares.append(self.add(struct.pack('>64h', *(round(12000 * x) for x in wave))))
        seed, noise = 0x8000, bytearray()
        for _ in range(2048):               # the PSG's 16-bit register, bits 0 and 3
            noise += bytes([96 if seed & 1 else 160]) * 4
            seed = seed >> 1 | ((seed ^ seed >> 3) & 1) << 15
        self.noise = self.add(bytes(noise))

    def add(self, data):
        at = len(self.data)
        if at + len(data) > 0x80000 or len(data) > 0x1FFFF: raise SystemExit('the samples do not fit sound RAM')
        self.data += data + bytes(len(data) % 2)
        return at

    def drum(self, n):
        """Address, length and step of one sample at twice its rate, averaged as the original mixer and PWM do."""
        if n not in self.drums:
            start, length, _, step = struct.unpack_from('>4I', self.rom, BASE + 16 * n)
            start &= 0x3FFFFF
            same = next((d for d in self.drums.values() if d[3] == (start, length)), None)
            if not same:
                x = [(v ^ 0x80) - 256 * ((v ^ 0x80) > 127) for v in self.rom[start:start + length]]
                x = [0] + [v for a, b in zip([0] + x, x) for v in (a + b >> 1, b)] + [0]
                # Raise the treble that the SCSP's straight lines between samples take away.
                x = [round(b + SHARPEN * (2 * b - a - c)) for a, b, c in zip(x, x[1:], x[2:])]
                shaped = bytes(max(-128, min(127, v)) & 255 for v in x)
                assert len(shaped) < 0x10000
                same = self.add(shaped), len(shaped)
            self.drums[n] = same[0], same[1], step, (start, length)
        return self.drums[n][:3]

    def instrument(self, patch, group, sound):
        """Store a bank.Sound for all the frequencies in group."""
        top = max(1, max(map(abs, sound.x)))
        kind, peak = ('b', 127) if sound.bits == 8 else ('h', 32000)
        at = self.add(struct.pack(f'>{len(sound.x)}{kind}', *(round(float(v) / top * peak) for v in sound.x)))
        curve = [0] if sound.curve is None else [float(v) for v in sound.curve]
        for f in group:
            self.notes[patch, f] = Note(at, sound.start, len(sound.x), sound.rate / sound.f0 / 44100, float(top), sound.decay, curve, sound.bits)

def hertz(frequency):
    return (frequency & 0x7FF) * 2 ** (frequency >> 11) * YM / 2 ** 21

class Player:
    """Follows the original chips' registers and says what each SCSP slot must hold."""
    def __init__(self, memory, parts):
        self.memory, self.parts = memory, parts
        self.r = [[0] * 256, [0] * 256]
        self.latch, self.high, self.frequency = [0, 0], {}, [0] * 6
        self.down = [0] * 6                         # keyed operators of each FM channel
        self.keys, self.hits = set(), set()         # sounding slots, slots to restart now
        self.cut, self.struck = set(), {}           # FM channels released in this frame, instrument each last started
        self.volume, self.tone, self.psg_latch = [15] * 4, [0] * 4, 0
        self.drums, self.sounds, self.shadow = {}, {}, {}

    def fm(self, address, value):
        port = address >> 1 & 1
        if not address & 1:
            self.latch[port] = value
            return
        n = self.latch[port]
        self.r[port][n] = value
        if n == 0x28 and port == 0 and value & 3 != 3:
            channel = (value & 3) + (value >> 2 & 1) * 3
            if value >> 4 & ~self.down[channel] and not self.carries_on(channel): self.hits.add(FM + channel)
            self.down[channel] = value >> 4
            if value >> 4: self.keys.add(FM + channel)
            else:
                if FM + channel in self.keys: self.cut.add(channel)
                self.keys.discard(FM + channel)
                self.hits.discard(FM + channel)
        elif 0xA4 <= n <= 0xA6: self.high[port] = value & 63
        elif 0xA0 <= n <= 0xA2: self.frequency[3 * port + n - 0xA0] = self.high.get(port, 0) << 8 | value

    def carries_on(self, channel):
        """A slow attack starts from the loudness the last note left, so a quick restart does not begin again."""
        patch = self.patch(channel)[0]
        same = channel in self.cut and self.struck.get(channel) == patch and FM + channel not in self.hits
        self.struck[channel] = patch
        return same and all(patch[1 + op][2] & 31 < SLOW for op in CARRIERS[patch[0] & 7])

    def patch(self, channel):
        """The instrument without its volume, and the volume."""
        port, c = divmod(channel, 3)
        r = self.r[port]
        operators = [[r[base + c + (0, 8, 4, 12)[op]] for base in range(0x30, 0x90, 0x10)] for op in range(4)]
        carriers = CARRIERS[r[0xB0 + c] & 7]
        volume = min(operators[op][1] & 127 for op in carriers)
        for op in carriers: operators[op][1] = (operators[op][1] & 127) - volume
        return (r[0xB0 + c] & 63, *map(tuple, operators)), volume

    def psg(self, value):
        if value & 0x80: self.psg_latch = value >> 4 & 7
        n, part = self.psg_latch >> 1, value & (15 if value & 0x80 else 63)
        if self.psg_latch & 1: self.volume[n] = part & 15
        elif n == 3: self.tone[3] = part & 7
        elif value & 0x80: self.tone[n] = self.tone[n] & 0x3F0 | part
        else: self.tone[n] = self.tone[n] & 15 | part << 4

    def drum(self, voice, word):
        self.drums[voice] = word
        self.hits.add(DRUM + voice)
        self.keys.add(DRUM + voice)

    def sampled(self, channel):
        port, c = divmod(channel, 3)
        patch, volume = self.patch(channel)
        slot = FM + channel
        if slot in self.hits: self.sounds[channel] = [self.memory.notes[patch, self.frequency[channel]], 0, 0]
        if channel not in self.sounds: return [0] * WORDS
        sound = self.sounds[channel]
        note, age, lift = sound
        # Follow the note's own loudness where the SCSP's decay does not. Steps under 1 dB are not worth a write.
        now = note.curve[min(age, len(note.curve) - 1)]
        if slot in self.keys:
            if abs(now - lift) > 1 or not age: sound[2] = lift = now
            sound[1] += 1
        side = self.r[port][0xB4 + c] >> 6
        word = self.plain(note.address, note.length, note.start is not None, hertz(self.frequency[channel]) * note.rate,
                          round(2 * volume - (20 * math.log10(note.top / 8192) + lift) / .376) + LEVEL['fm'], {3: 0, 2: 0x1F, 1: 0x0F, 0: 0}[side], note.bits)
        if not side or 'fm' not in self.parts: word[11] = 0
        word[2] = note.start or 0
        word[4] = note.decay << 11 | note.decay << 6 | 31
        operators = [[self.r[port][base + c + (0, 8, 4, 12)[op]] for base in (0x50, 0x80)] for op in CARRIERS[patch[0] & 7]]
        code = self.frequency[channel] >> 9
        slowest = min((release & 15) * 4 + 2 + (code >> 3 - (attack >> 6)) for attack, release in operators)
        word[5] = 15 << 10 | rate(slowest // 2, slowest % 2)
        return word

    def plain(self, address, length, loop, ratio, attenuation, pan, bits=8):
        word = [0] * WORDS
        word[0], word[1], word[3] = loop << 5 | (bits == 8) << 4 | address >> 16, address & 0xFFFF, length
        word[4], word[5], word[6] = 31, 15 << 10 | 31, max(0, min(255, attenuation))
        word[8], word[11] = pitch(ratio), (7 << 5 | pan) << 8
        return word

    def slots(self):
        out = {FM + c: self.sampled(c) for c in range(6)}
        for n in range(4):
            if n < 3:
                ratio, bits, length = PSG_CLOCK / max(1, self.tone[n]) * 64 / 44100, 16, 64
                address = self.memory.squares[max(0, min(7, math.ceil(math.log2(ratio))))]
            else:
                shift = self.tone[3] & 3
                shifts = PSG_CLOCK / (max(1, self.tone[2]) if shift == 3 else 16 << shift)
                address, length, ratio, bits = self.memory.noise, 8192, shifts * 4 / 44100, 8
            quiet = self.volume[n] == 15 or 'psg' not in self.parts
            out[PSG + n] = self.plain(address, length, 1, ratio, 255 if quiet else round(self.volume[n] * 2 / .376) + LEVEL['psg' if n < 3 else 'noise'], 0, bits)
        for voice, word in self.drums.items():
            left, right = (word >> 12) + 1, (word >> 8 & 15) + 1
            loud = max(left, right)
            pan = min(14, round(20 * math.log10(loud / min(left, right)) / 3)) | (0x10 if left > right else 0)
            address, length, step = self.memory.drum(word & 255)
            quiet = 'drum' not in self.parts
            out[DRUM + voice] = self.plain(address, length, 0, 22000 / 44100 * step / 0x800,
                                           255 if quiet else round(-20 * math.log10(loud / 16) / .376) + LEVEL['drum'], pan)
        return out

    def frame(self, first=False):
        """Register writes that bring the SCSP to the current state."""
        if first: self.keys, self.hits = set(range(PSG, DRUM)), set(range(PSG, DRUM))
        want, off, body, on = self.slots(), [], [], []
        for slot, word in want.items():
            old = self.shadow.get(slot, [None] * WORDS)
            at = slot * 32
            was_on = bool((old[0] or 0) & 0x800)
            is_on = slot in self.keys
            if was_on and (not is_on or slot in self.hits): off.append(at << 16 | old[0] & ~0x800)
            body += [at + 2 * i << 16 | w for i, w in enumerate(word) if i and w != old[i]]
            word[0] |= 0x800 if is_on else 0
            if slot in self.hits: on.append(at << 16 | word[0])
            self.shadow[slot] = word
        self.hits.clear()
        self.cut.clear()
        return (off + [EXECUTE] if off else []) + body + (on + [EXECUTE] if on else []) + [FRAME]

def log(path, end):
    """Chip writes and drum commands per frame, before frame end."""
    writes, drums, mailbox = {}, {}, [0] * 8
    with open(path) as f:
        for frame, address, value in csv.reader(f):
            frame, address, value = int(frame), int(address, 16), int(value, 16)
            if frame >= end: break
            if address >= 0x4000: writes.setdefault(frame, []).append((address, value))
            elif address > 0x1BF7:
                n = address - 0x1BF8
                mailbox[n] = value
                if n & 1 and (value or mailbox[n - 1]): drums.setdefault(frame, []).append((n >> 1, mailbox[n - 1] << 8 | value))
    return writes, drums

def played(writes, first, last):
    """{(patch, frequency): [longest, total frames]} of the FM notes between two frames."""
    player, notes, live = Player(None, ()), {}, {}
    def done(c, frame):
        patch, frequency, since = live.pop(c)
        use = notes.setdefault((patch, frequency), [0, 0])
        use[0] = max(use[0], frame - since)
        use[1] += frame - since
    for frame in range(last):
        player.hits.clear()
        player.cut.clear()
        for address, value in writes.get(frame, ()):
            if address != 0x7F11: player.fm(address, value)
        for c in range(6) if frame >= first else ():
            if c in live and (FM + c in player.hits or FM + c not in player.keys): done(c, frame)
            if FM + c in player.hits: live[c] = player.patch(c)[0], player.frequency[c], frame
    for c in list(live): done(c, last)
    return notes

def convert(memory, writes, drums, first, last, again=None, parts=('fm', 'psg', 'drum')):
    """The register writes of each frame. again is the frame the song returns to, for which the last frame prepares."""
    player, out, before = Player(memory, parts), [], None
    for frame in range(last):
        for address, value in writes.get(frame, ()):
            player.psg(value) if address == 0x7F11 else player.fm(address, value)
        if frame < first: continue
        for voice, word in drums.get(frame, ()): player.drum(voice, word)
        if frame == again: before = {slot: list(word) for slot, word in player.shadow.items()}
        out.append(player.frame(frame == first)[:-1])
    if again is None:
        out.append([slot * 32 << 16 for slot in player.shadow] + [EXECUTE])
        return out
    off, body = [], []
    for slot, now in player.shadow.items():
        then = before.get(slot, [0] * WORDS)
        # A note that sounds on both sides of the jump goes on. Any other stops.
        if now[0] & 0x800 and now[:2] != then[:2]: off.append(slot * 32 << 16 | now[0] & ~0x800)
        body += [slot * 32 + 2 * i << 16 | w for i, w in enumerate(then) if i and w != now[i]]
    out[-1] += (off + [EXECUTE] if off else []) + body
    return out

def first_heard(frames):
    """Sample address to the first frame that names it."""
    slots, out = {}, {}
    for i, frame in enumerate(frames):
        for w in frame:
            if w == EXECUTE or w >> 17 & 15 > 1: continue
            slot = slots.setdefault(w >> 21, [0, 0])
            slot[w >> 17 & 15] = w & 0xFFFF
        for w in frame:
            if w != EXECUTE and w >> 17 & 15 < 2: out.setdefault((slots[w >> 21][0] & 15) << 16 | slots[w >> 21][1], i)
    return out

# Song format for saturn/common/music.c: a write is slot * 12 + word, then two value bytes. The rest are commands.
CALL, LOOP, END, WAIT, STEP, KEYS = 0xFA, 0xFB, 0xFC, 0xFD, 0xFE, 0xFF

def encode(frames, again=None):
    """Bytes for the player. Frames that occurred before are played from there: CALL offset (3 bytes), frames (1 byte)."""
    def raw(frame):
        return b''.join(bytes([KEYS]) if w == EXECUTE else struct.pack('>BH', (w >> 21) * 12 + (w >> 17 & 15), w & 0xFFFF) for w in frame) + bytes([STEP])
    raws = [raw(f) for f in frames]
    out, seen, i, target = bytearray(), {}, 0, None          # seen: frame bytes to the literal frames holding them
    at = {}                                                             # literal frame to its offset
    while i < len(raws):
        if i == again: target = len(out)
        limit = min(len(raws), i + 255, *([again] if again is not None and again > i else []))
        quiet = 0
        while i + quiet < limit and len(raws[i + quiet]) == 1: quiet += 1
        best, source, saved = 0, None, 0
        for j in seen.get(raws[i], ()):
            n = 0
            while i + n < limit and j + n in at and j + n < i and raws[j + n] == raws[i + n] and (not n or at[j + n] == at[j + n - 1] + len(raws[j + n - 1])): n += 1
            size = sum(map(len, raws[i:i + n]))
            if size > saved: best, source, saved = n, j, size
        if quiet > 1 and quiet >= best:
            out += bytes([WAIT, quiet])
            i += quiet
        elif saved > 5:
            out += bytes([CALL]) + at[source].to_bytes(3, 'big') + bytes([best])
            i += best
        else:
            at[i] = len(out)
            seen.setdefault(raws[i], []).append(i)
            out += raws[i]
            i += 1
    return bytes(out) + (bytes([END]) if again is None else bytes([LOOP]) + target.to_bytes(3, 'big'))

def decode(data, count):
    """The first count frames as the Saturn plays them, for tests."""
    out, frame, at, back, left = [], [], 0, None, 0
    while len(out) < count:
        c = data[at]
        at += 1
        if c < 168:
            frame.append(c // 12 * 32 + c % 12 * 2 << 16 | data[at] << 8 | data[at + 1])
            at += 2
        elif c == KEYS: frame.append(EXECUTE)
        elif c == STEP:
            out.append(frame)
            frame = []
            if back is not None:
                left -= 1
                if not left: at, back = back, None
        elif c == WAIT:
            out += [[] for _ in range(data[at])]
            at += 1
        elif c == CALL: back, left, at = at + 4, data[at + 3], int.from_bytes(data[at:at + 3], 'big')
        elif c == LOOP: at = int.from_bytes(data[at:at + 3], 'big')
        elif c == END: return out
    return out[:count]
