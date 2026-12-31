import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1] / 'tools'))
from budget import TABLE, pictures


class Fake:
    """One group with a hole. The table at 100 ends at 112, where the first picture starts."""
    words = {TABLE: 0x2000100, 0x2000100: 0x200010C, 0x2000104: 0xFFFFFFFF, 0x2000108: 0x2000200, 0x200010C: 0x2000300}

    def long(self, a): return self.words[a]
    def bitmap(self, group, n, flags): return 0, 0, 9, 10, b''


class Budget(unittest.TestCase):
    def test_holes_are_skipped_and_rows_padded(self):
        self.assertEqual(pictures(Fake(), 0), [160, 160])


if __name__ == '__main__':
    unittest.main()
