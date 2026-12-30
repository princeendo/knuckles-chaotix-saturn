import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).parents[1]
CODE = r'''
#include <assert.h>
#include "m68c.h"
struct cpu cpu; M68C_MEMORY static u8 ram[65536]; u8 *work_ram = ram; const u8 *game_rom;
u32 io_read(u32 a, int n) { (void)a; (void)n; return 7; }
void io_write(u32 a, u32 v, int n) { (void)a; (void)v; (void)n; }
int main(void) {
    u32 s, t, r, fn, fz, fv, fc, fx;
    s = 1; t = 0x7f; ADD(8);  assert(r == 0x80 && fn && fz && fv && !fc && !fx);        /* signed overflow, no carry */
    s = 1; t = 0xffff; ADD(16); assert(r == 0 && !fn && !fz && !fv && fc && fx);        /* carry to zero */
    s = 1; t = 0x80000000u; SUB(32); assert(r == 0x7fffffff && !fn && fv && !fc);
    s = 2; t = 1; SUB(8); assert(r == 0xff && fn && !fv && fc && fx);
    fx = 0; s = 2; t = 1; CMP(16); assert(fc && !fx);                                   /* compare keeps X */
    r = 0x1ff; LOGIC(8); assert(r == 0xff && fn && !fv && !fc);
    W32(0xffffe028u, 0x12345678); assert(ram[0xe028] == 0x12 && R16(0xffe02a) == 0x5678 && R8(0xffffe02bu) == 0x78);
    assert(SX8(0x80) == 0xffffff80u && R16(0xa15120) == 7);
    return 0;
}
'''


class M68c(unittest.TestCase):
    def test_flags_and_memory(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / 't.c').write_text(CODE)
            subprocess.run(['cc', '-Wall', '-I', ROOT / 'tools', Path(d) / 't.c', '-o', Path(d) / 't'], check=True)
            subprocess.run([Path(d) / 't'], check=True)
