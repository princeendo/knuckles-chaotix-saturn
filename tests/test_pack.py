import subprocess
import tempfile
import unittest
from pathlib import Path
from tools.pack import SECTOR, pack


class Pack(unittest.TestCase):
    def test_writer(self):
        data = pack([('AAAA', b'12345'), ('BBBB', b'x' * (SECTOR + 1))], 2 * SECTOR)
        self.assertEqual(len(data), 4 * SECTOR)
        self.assertEqual(data[SECTOR:SECTOR+6], b'12345\0')
        for entries, slot in [([], SECTOR), ([('AAAA', b'1')] * 2, SECTOR), ([('AAA', b'1')], SECTOR),
                              ([('AAAA', b'')], SECTOR), ([('AAAA', b'x' * (SECTOR + 1))], SECTOR)]:
            with self.assertRaises(ValueError):
                pack(entries, slot)

    def test_reader(self):
        """The C reader under address and undefined-behavior checks."""
        with tempfile.TemporaryDirectory() as d:
            file = Path(d, 'test.pak')
            file.write_bytes(pack([('AAAA', b'12345'), ('BBBB', bytes(range(256)) * 8 + b'!'), ('CCCC', b'z' * 3 * SECTOR)], 3 * SECTOR))
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                            'tests/pack.c', 'saturn/common/pack.c', '-o', f'{d}/pack'], check=True)
            self.assertIn('pack ok', subprocess.run([f'{d}/pack', file], check=True, capture_output=True, text=True).stdout)


if __name__ == '__main__':
    unittest.main()
