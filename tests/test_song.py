import struct
import sys
import tempfile
import unittest
sys.path.insert(0, 'tools')
from song import BASE, DRUM, EXECUTE, FRAME, LEVEL, Memory, Note, Player, decode, encode, first_heard, hertz, log, pitch, rate


class Song(unittest.TestCase):
    def test_pitch_and_rate(self):
        self.assertEqual(pitch(1), 0)
        self.assertEqual(pitch(1.5), 512)
        self.assertEqual(pitch(.5), 15 << 11)
        self.assertEqual((rate(0, 5), rate(31, 0), rate(2, 0), rate(31, 31)), (0, 31, 1, 31))

    def test_note_restart_loudness_and_release(self):
        memory = Memory(b'')
        p = Player(memory, ('fm', 'psg', 'drum'))
        p.frame(True)
        def fm(n, v): p.fm(0, n), p.fm(1, v)
        fm(0xB0, 4), fm(0xB4, 0x80), fm(0xA4, 0x24), fm(0xA0, 0x3A)
        fm(0x48, 10), fm(0x4C, 13)          # carriers of algorithm 4
        fm(0x58, 31), fm(0x5C, 31)
        patch, volume = p.patch(0)
        self.assertEqual((volume, patch[2][1], patch[4][1]), (10, 0, 3))
        memory.notes[patch, 0x243A] = Note(0x12346, 100, 500, .5 / hertz(0x243A), 8192, 9, [0, -.5, -3.76], 16)
        fm(0x28, 0xF0)
        out = p.frame()
        self.assertEqual(out[-3:], [0x0800 | 1 << 5 | 1, EXECUTE, FRAME])
        word = p.shadow[0]
        self.assertEqual((word[1], word[2], word[3], word[4], word[6], word[11]), (0x2346, 100, 500, 9 << 11 | 9 << 6 | 31, 20 + LEVEL['fm'], 0xFF00))
        self.assertEqual(word[8], pitch(.5))
        self.assertEqual(p.frame(), [FRAME])                                    # half a dB is not worth a write
        self.assertEqual(p.frame(), [12 << 16 | 30 + LEVEL['fm'], FRAME])       # 3.76 dB is ten steps
        fm(0x28, 0), fm(0x28, 0xF0)
        self.assertEqual(p.frame().count(EXECUTE), 2)   # off, then on again
        fm(0x28, 0)
        self.assertEqual(p.frame().count(EXECUTE), 1)
        self.assertEqual(p.frame(), [FRAME])

    def test_slow_attack_carries_on(self):
        for attack, restarts in ((10, False), (31, True)):
            p = Player(None, ())
            def fm(n, v): p.fm(0, n), p.fm(1, v)
            for n in (0x50, 0x54, 0x58, 0x5C): fm(n, attack)
            fm(0x28, 0xF0)
            self.assertEqual(p.hits, {0})
            p.hits.clear(), p.cut.clear()
            fm(0x28, 0), fm(0x28, 0xF0)
            self.assertEqual((p.hits, p.keys), ({0} if restarts else set(), {0}))
            p.hits.clear(), p.cut.clear()
            fm(0x28, 0)
            p.cut.clear()                   # released a frame earlier: a new note
            fm(0x28, 0xF0)
            self.assertEqual(p.hits, {0})

    def test_drum(self):
        rom = bytearray(BASE + 64)
        struct.pack_into('>4I', rom, BASE, 0x2000100, 4, 0, 0x800)
        rom[0x100:0x104] = bytes([128, 255, 0, 128])
        p = Player(Memory(bytes(rom)), ('fm', 'psg', 'drum'))
        p.frame(True)
        p.drum(2, 0xF700)                   # number 0 is a drum too
        p.frame()
        word = p.shadow[DRUM + 2]
        at = (word[0] & 15) << 16 | word[1]
        # Signed, each sample after its average with the last, then sharpened
        self.assertEqual(list(p.memory.data[at:at + 8]), [0, 243, 63, 127, 255, 128, 192, 13])
        self.assertEqual((word[3], word[11] >> 8), (8, 7 << 5 | 0x12))      # right side 6 dB down

    def test_log_finds_drum_zero(self):
        with tempfile.NamedTemporaryFile('w', suffix='.csv') as f:
            f.write('5,4000,28\n5,1bf8,aa\n5,1bf9,0\n6,1bfa,0\n6,1bfb,0\n7,1bff,3\n9,4001,1\n')
            f.flush()
            self.assertEqual(log(f.name, 9), ({5: [(0x4000, 0x28)]}, {5: [(0, 0xAA00)], 7: [(3, 3)]}))

    def test_encode_repeats_waits_and_loops(self):
        def note(i): return [(i % 14) * 32 + 2 << 16 | i, EXECUTE, (i % 14) * 32 + 12 << 16 | 7]
        phrase = [note(i) for i in range(20)]
        frames = [note(99)] + phrase + [[]] * 300 + phrase + [note(50)] + phrase
        data = encode(frames)
        self.assertEqual(decode(data, 999), frames)
        self.assertLess(len(data), sum(len(f) * 3 for f in phrase) * 1.3)
        for again in (0, 5, 330):
            self.assertEqual(decode(encode(frames, again), 900), (frames + frames[again:] * 99)[:900])


class Order(unittest.TestCase):
    def test_a_sample_counts_from_the_frame_that_names_it(self):
        slot = 3 << 21
        frames = [[slot | 0x801, slot | 1 << 17 | 0x2000], [slot | 2 << 17 | 5], [slot | 1 << 17 | 0x3000, EXECUTE], [slot | 1 << 17 | 0x2000]]
        self.assertEqual(first_heard(frames), {0x12000: 0, 0x13000: 2})
