import subprocess
import tempfile
import unittest

class StageTest(unittest.TestCase):
    def test_rings_and_score(self):
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(['cc', '-O1', '-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-fno-sanitize-recover=all',
                            'tests/stage.c', 'saturn/slice/motion.c', 'saturn/slice/snapshot.c', '-o', f'{d}/stage'], check=True)
            subprocess.run([f'{d}/stage'], check=True, capture_output=True)

if __name__ == '__main__':
    unittest.main()
