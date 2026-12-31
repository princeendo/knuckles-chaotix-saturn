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
struct cpu cpu; M68C_MEMORY u8 work_ram[65536]; const u8 *game_rom;
u32 io_read(u32 a, int n) { (void)a; (void)n; return 7; }
void io_write(u32 a, u32 v, int n) { (void)a; (void)v; (void)n; }
int main(void) {
    u32 s, t, r, fn, fz, fv, fc, fx, fl;
    s = 1; t = 0x7f; ADD(8);  assert(r == 0x80 && fn && fz && fv && !fc && !fx);        /* signed overflow, no carry */
    s = 1; t = 0xffff; ADD(16); assert(r == 0 && !fn && !fz && !fv && fc && fx);        /* carry to zero */
    s = 1; t = 0x80000000u; SUB(32); assert(r == 0x7fffffff && !fn && fv && !fc);
    s = 2; t = 1; SUB(8); assert(r == 0xff && fn && !fv && fc && fx);
    s = 1; t = 0x8000; CMP(16); assert(fl && !fn == !!fl);  s = 0x80; t = 1; SUB(8); assert(!fl && fn);         /* with sign, where the difference overflows */
    fx = 0; s = 2; t = 1; CMP(16); assert(fc && !fx);                                   /* compare keeps X */
    r = 0x1ff; LOGIC(8); assert(r == 0xff && fn && !fv && !fc);
    W32(0xffffe028u, 0x12345678); assert(work_ram[0xe028] == 0x12 && R16(0xffe02a) == 0x5678 && R8(0xffffe02bu) == 0x78);
    for (volatile u32 a = 0xffffe027u; a < 0xffffe02cu; a++) assert(R8(a) == R8(a & 0xffffff));      /* quick and general path */
    volatile u32 a = 0xffe02c; W32(a,0xcafe0102); a |= 0xff000000; assert(R32(a) == 0xcafe0102 && R16(a) == 0xcafe && work_ram[0xe02f] == 2);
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
#include <stdio.h>
#include "m68c.h"
struct cpu cpu; M68C_MEMORY u8 work_ram[65536]; static u8 rom[0x300000]; const u8 *game_rom = rom;
u32 io_read(u32 a, int n) { (void)a; (void)n; return 0; }
void io_write(u32 a, u32 v, int n) { (void)a; (void)v; (void)n; }
void missing(u32 a) { (void)a; assert(0); }
int main(int argc, char **argv) {
    fread(rom,1,sizeof rom,fopen(argv[1],"rb"));
    cpu.a[7] = 0xff0200; dispatch(0x880400); assert(cpu.d[1] == 8 && (cpu.d[0] & 0xffff) == 0xffff);
    cpu.a[7] = 0xff0200; cpu.d[2] = 0; dispatch(0x880420); assert(cpu.d[2] == 1);              /* flags of a called routine */
    cpu.a[7] = 0xff0200; dispatch(0x880440); assert((cpu.d[3] & 0xffff) == 3);                 /* rts to a pushed address */
    cpu.a[7] = 0xff0200; dispatch(0x880460); assert(cpu.d[4] == 1 && cpu.a[7] == 0xff0204);  /* flags set by hand, pushed, popped */
    cpu.a[7] = 0xff0200; dispatch(0x880480); assert(cpu.d[5] == 0x1234 && cpu.d[6] == 0x5678);  /* movem from a table in the code */
    return 0;
}
'''


class Translator(unittest.TestCase):
    def test_loops_flags_and_pushed_returns(self):
        """Each was translated wrongly once, and host and SH-2 agreed on the wrong result."""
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
        rom[0x420:0x42a] = bytes.fromhex('610a' '6b02' '4e75' '7401' '4e75')        # bsr 42c, bmi +2, rts, d2=1, rts
        rom[0x42c:0x430] = bytes.fromhex('72ff' '4e75')                             # d1=-1, rts
        rom[0x440:0x454] = bytes.fromhex('7600' '5243' '0c430003' '6706' '487afff6' '4e75' '4e75' '0000')   # L: d3+=1, stop at 3, pea L, rts
        rom[0x460:0x476] = bytes.fromhex('7800' '003c0001' '40e7' '023c0000' '46df' '6402' '7801' '4e75' '0000')   # d4=0, set C, push sr, clear, pop, bcc +2, d4=1, rts
        rom[0x480:0x48c] = bytes.fromhex('4cba' '0060' '0004' '4e75' '12345678')    # movem.w table(pc), d5-d6, rts, table
        for k in range(201):
            struct.pack_into('>I', rom, at(ROUTINES + 4 * k), 0x880400)
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'rom').write_bytes(rom)
            (d / 't.c').write_text(LOOP)
            subprocess.run([*tool, ROOT / 'tools/m68c.py', d / 'rom', d / 'code.c', '880400', '880420', '880440', '880460', '880480'], check=True, capture_output=True)
            subprocess.run(['cc', '-w', '-I', ROOT / 'tools', d / 't.c', d / 'code.c', '-o', d / 't'], check=True)
            subprocess.run([d / 't', d / 'rom'], check=True)
