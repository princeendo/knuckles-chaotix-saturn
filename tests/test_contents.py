import struct
import unittest

from tools.contents import at, objects


class Contents(unittest.TestCase):
    def test_list_ends_at_marker_in_both_windows(self):
        rom = bytearray(0x200100)
        rom[0x200000:0x200012] = struct.pack('>3H2B3H2BH', 1, 2, 0x24, 3, 4, 5, 6, 0x10C, 7, 8, 0xFFFF)
        self.assertEqual(objects(rom, 0x900000), [(1, 2, 0x24, 3, 4), (5, 6, 0x10C, 7, 8)])
        self.assertEqual((at(0x880010), at(0x900010)), (0x10, 0x200010))
