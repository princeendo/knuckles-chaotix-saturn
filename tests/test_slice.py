import csv
import io
import subprocess
import tempfile
import unittest
from tools.pwm import commands


class Slice(unittest.TestCase):
    def test_motion(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(['cc', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                            'tests/motion.c', 'saturn/slice/motion.c', 'saturn/slice/snapshot.c', '-o', f'{d}/motion'], check=True)
            subprocess.run([f'{d}/motion'], check=True, capture_output=True)

    def test_commands(self):
        """A voice taken one frame later, and a command overwritten before the slave saw it."""
        rows = csv.DictReader(io.StringIO('''frame,kind,cpu,pc,address,value,size
4,w,0,0,a15128,110a0f01,4
4,w,2,0,20004028,0,2
5,w,0,0,a15128,00002202,4
6,w,2,0,2000402a,0,2
'''))
        self.assertEqual(list(commands(rows)), [(4, 0, 0x110a, 0), (4, 1, 0x0f01, None), (5, 1, 0x2202, 1)])


if __name__ == '__main__':
    unittest.main()
