import sys
import unittest
sys.path.insert(0, 'tools')
from music import loop


class Loop(unittest.TestCase):
    def test_uneven_loop_with_repeating_rhythm(self):
        # 5.4-frame beats: an 8-beat intro, then 96 beats whose rhythm repeats every beat and whose pitch does not.
        frames = [() for _ in range(6000)]
        beat = 0
        while (at := int(beat * 5.4)) < 6000:
            note = 200 + beat if beat < 8 else (beat - 8) % 96
            frames[at] = (('4000', 'a4'), ('4001', '22'), ('4000', 'a0'), ('4001', f'{note:x}'), ('4000', '28'), ('4001', 'f0'))
            beat += 1
        at, period = loop(frames)
        self.assertIn(period, (518, 519))
        self.assertTrue(8 * 5.4 - 40 < at < 8 * 5.4 + 120 + period)
        self.assertTrue(frames[at] and frames[at] == frames[at + period])

    def test_no_loop(self):
        frames = [(('4000', 'a0'), ('4001', f'{i:x}'), ('4000', '28'), ('4001', 'f0')) if i % 5 == 0 else () for i in range(6000)]
        self.assertIsNone(loop(frames))
