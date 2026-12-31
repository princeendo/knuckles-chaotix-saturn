import struct
import subprocess
import sys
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


LOOP = r'''
#include <assert.h>
#include "m68c.h"
struct cpu cpu; M68C_MEMORY static u8 ram[65536]; u8 *work_ram = ram; const u8 *game_rom;
u32 io_read(u32 a, int n) { (void)a; (void)n; return 0; }
void io_write(u32 a, u32 v, int n) { (void)a; (void)v; (void)n; }
void missing(u32 a) { (void)a; assert(0); }
int main(void) { cpu.a[7] = 0xff0200; dispatch(0x880400); assert(cpu.d[1] == 8 && (cpu.d[0] & 0xffff) == 0xffff); return 0; }
'''


class Translator(unittest.TestCase):
    def test_counted_loop_runs_every_time(self):
        """dbra once became a loop that ran a single time, and host and SH-2 agreed on the wrong result."""
        tool = ['uv', 'run', '-q', '--offline', '--no-project', '--with', 'capstone', '--python', '3.12', 'python']
        try:
            ready = subprocess.run([*tool, '-c', 'import capstone'], capture_output=True).returncode == 0
        except FileNotFoundError:
            ready = False
        if not ready:
            self.skipTest('capstone is not installed')
        sys.path.insert(0, str(ROOT / 'tools'))
        from contents import ROUTINES, at
        rom = bytearray(0x300000)
        rom[0x400:0x40c] = bytes.fromhex('7007' '7200' '5241' '51c8fffc' '4e75')    # d0=7, d1=0, L: d1+=1, dbra d0,L, rts
        for k in range(201):
            struct.pack_into('>I', rom, at(ROUTINES + 4 * k), 0x880400)
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'rom').write_bytes(rom)
            (d / 't.c').write_text(LOOP)
            subprocess.run([*tool, ROOT / 'tools/m68c.py', d / 'rom', d / 'code.c', '880400'], check=True, capture_output=True)
            subprocess.run(['cc', '-w', '-I', ROOT / 'tools', d / 't.c', d / 'code.c', '-o', d / 't'], check=True)
            subprocess.run([d / 't'], check=True)
