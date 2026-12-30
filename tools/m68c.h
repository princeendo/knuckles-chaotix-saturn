/* What the C made by tools/m68c.py needs: registers, memory and flag rules of the 68000. */
#include <stdint.h>
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
typedef int32_t s32; typedef int16_t s16; typedef int8_t s8;
struct cpu { u32 d[8], a[8], pc, x; };
extern struct cpu cpu;
extern u8 *work_ram;                    /* 64 KiB, big endian */
extern const u8 *game_rom;              /* 3 MiB */
u32 io_read(u32 a, int size);
void io_write(u32 a, u32 v, int size);
void missing(u32 a);                    /* a routine that was not translated */
void dispatch(u32 a);

static inline const u8 *rom_ptr(u32 a) { return game_rom + (a < 0x900000 ? a - 0x880000 : a - 0x700000); }
#define IS_RAM(a) (((a) & 0xe00000) == 0xe00000)
#define IS_ROM(a) ((a) - 0x880000 < 0x180000)
static inline u32 R8(u32 a) { a &= 0xffffff; return IS_RAM(a) ? work_ram[a & 0xffff] : IS_ROM(a) ? *rom_ptr(a) : io_read(a, 1); }
static inline u32 get16(const u8 *p) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    return *(const u16 *)p;
#else
    return p[0] << 8 | p[1];
#endif
}
static inline void put16(u8 *p, u32 v) {
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    *(u16 *)p = v;
#else
    p[0] = v >> 8; p[1] = v;
#endif
}
static inline u32 R16(u32 a) { a &= 0xffffff; return IS_RAM(a) ? get16(work_ram + (a & 0xffff)) : IS_ROM(a) ? get16(rom_ptr(a)) : io_read(a, 2); }
static inline u32 R32(u32 a) { return R16(a) << 16 | R16(a + 2); }
static inline void W8(u32 a, u32 v) { a &= 0xffffff; if (IS_RAM(a)) work_ram[a & 0xffff] = v; else io_write(a, v & 0xff, 1); }
static inline void W16(u32 a, u32 v) { a &= 0xffffff; if (IS_RAM(a)) put16(work_ram + (a & 0xffff), v); else io_write(a, v & 0xffff, 2); }
static inline void W32(u32 a, u32 v) { W16(a, v >> 16); W16(a + 2, v); }

#define M8 0xffu
#define M16 0xffffu
#define M32 0xffffffffu
#define H8 0x80u
#define H16 0x8000u
#define H32 0x80000000u
#define SX8(v) ((u32)(s32)(s8)(v))
#define SX16(v) ((u32)(s32)(s16)(v))
#define SX32(v) ((u32)(v))
/* S is 8, 16 or 32. s, t: source and old destination. Result in r, flags in fn, fz (nonzero means Z clear), fv, fc, fx. */
#define LOGIC(S) (r &= M##S, fn = r & H##S, fz = r, fv = 0, fc = 0)
#define ADD(S) (r = (t + s) & M##S, fn = r & H##S, fz = r, fv = (s ^ r) & (t ^ r) & H##S, fx = fc = ((s & t) | ((s | t) & ~r)) & H##S)
#define SUB(S) (r = (t - s) & M##S, fn = r & H##S, fz = r, fv = (s ^ t) & (r ^ t) & H##S, fx = fc = t < s)
#define CMP(S) (r = (t - s) & M##S, fn = r & H##S, fz = r, fv = (s ^ t) & (r ^ t) & H##S, fc = t < s)
