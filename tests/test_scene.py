import struct
import sys
import unittest
sys.path.insert(0, 'tools')
from scene import Mars, draw, place, W, H


class Scene(unittest.TestCase):
    def test_sprite_list_art_and_flips(self):
        # Group 0, picture 0: 3x2 pixels at (-1, 0), only the last two of row 0 and the first of row 1 drawn.
        m = Mars.__new__(Mars)
        sdram = bytearray(0x40000)
        struct.pack_into('>I', sdram, 0x3614, 0x6010000)
        struct.pack_into('>I', sdram, 0x10000, 0x6010010)
        sdram[0x4B00] = 0x10
        art = struct.pack('>4h', -1, 1, 0, 1 << 8) + bytes([0, 2, 0, 0, 5, 6]) + bytes([255, 0, 1, 0, 7, 0]) + bytes(2)
        sdram[0x10010:0x10010 + len(art)] = art
        m.sdram, m.rom = bytes(sdram), b''
        self.assertEqual(m.bitmap(0, 0, 0), (-1, 0, 3, 2, bytes([0, 0x15, 0x16, 0x17, 0, 0])))
        self.assertEqual(m.bitmap(0, 0, 4)[4][1], 0x95)
        data = struct.pack('>4B2h2H', 1, 0, 0, 0, 10, 20, 256, 128) + bytes([26, 0])
        (sprite,), other, end = m.sprites(None, data)
        self.assertEqual((other, end), ([], 26))
        self.assertEqual(place(sprite, m.bitmap(*sprite[:3])), (9, 20, 3, 4))
        for flags, x, y in ((0, 9, 21), (1, 10, 21), (2, 9, 18), (3, 10, 18)):      # a flip is -x-1
            canvas, s = bytearray(W * H), (0, 0, flags, 10, 20, 256, 256)
            draw(canvas, s, m.bitmap(0, 0, 0))
            spots = [(i % W, i // W) for i, p in enumerate(canvas) if p == 0x17]
            self.assertEqual(spots, [(x, y)])
