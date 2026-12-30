import io
import struct
import unittest
from pathlib import Path
from tools.catalog import identify
from tools.compare import FIELDS, compare
from tools.ledger import ledger
from tools.state import FIELDS as STATE, rows


def trace(n=30, changed=-1):
    lines = [','.join(FIELDS)]
    for i in range(n):
        row = [str(i), '8' if i >= 8 else '0', 'abcd', '735', 'abcd']
        if i % 30 == 29:
            row += ['12345678'] * 9
        if i == changed:
            row[-1] = '12345679'
        lines.append(','.join(row))
    return io.StringIO('\n'.join(lines))


class Smoke(unittest.TestCase):
    def test_match(self):
        compare(trace(), trace(), 30)

    def test_dram(self):
        with self.assertRaisesRegex(ValueError, 'frame 29, last event 8.*dram'):
            compare(trace(), trace(changed=29), 30)

    def test_short(self):
        with self.assertRaises(ValueError):
            compare(trace(29), trace(29), 30)

    def test_bad_input(self):
        data = bytearray(3145728)
        data[256:272] = b'SEGA 32X        '
        data[496:512] = b'5               '
        with self.assertRaisesRegex(ValueError, 'revision'):
            identify(data)

    def test_route(self):
        events = [line.split() for line in Path('tests/route.txt').read_text().splitlines()]
        frames = [int(f) for f, _ in events]
        self.assertEqual(frames, sorted(set(frames)))
        self.assertTrue(0 <= frames[0] < frames[-1] < 2520)
        self.assertEqual(int(events[-1][1], 16), 0)

    def test_state(self):
        ram = bytearray(65536)
        for a, v in ((0xdfde, 0x58), (0xe034, 0xad88), (0xe008, 11), (0xad90, 0xfffe), (0xad92, 0x8000), (0xc13c, 0x0800)):
            struct.pack_into('<H', ram, a, v)
        row, = rows(struct.pack('<I', 1559) + ram)
        got = dict(zip(STATE, row))
        self.assertEqual(len(row), len(STATE))
        self.assertEqual((got['frame'], got['mode'], got['rings'], got['p1']), (1559, 0x58, 11, 8))
        self.assertEqual(got['x0'], -0x18000)
        self.assertEqual(got['x1'], '')
        with self.assertRaisesRegex(ValueError, 'truncated'):
            list(rows(bytes(65536)))

    def test_overflow(self):
        with self.assertRaisesRegex(ValueError, 'stock RAM'):
            ledger('0x6100001 ___end =\n0x200000 ___lwram_end =\n0x200000 ___lwram_bss_end =')
