import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).parents[1] / 'tools'))
from tours import hold


class Tours(unittest.TestCase):
    def test_hold_writes_each_byte_of_both_players(self):
        pokes = hold((0xB308, 0xB408), 0x210, 0x180, 5, 9)
        self.assertEqual(len(pokes), 20)
        self.assertEqual(pokes[:2], ['5-9:ffb310=2', '5-9:ffb311=10'])
        self.assertEqual(pokes[10:12], ['5-9:ffb410=1', '5-9:ffb411=f8'])


if __name__ == '__main__':
    unittest.main()
