#pragma once
/* What the C made by tools/m68c.py needs: registers, memory and flag rules of the 68000. */
#include <stdint.h>
typedef uint32_t u32; typedef uint16_t u16; typedef uint8_t u8;
typedef int32_t s32; typedef int16_t s16; typedef int8_t s8;
struct cpu { u32 d[8], a[8], pc, n, z, v, c, x; };
extern struct cpu cpu;
extern u8 work_ram[65536] __attribute__((aligned(16)));              /* big endian */
extern const u8 *game_rom;              /* 3 MiB */
u32 io_read(u32 a, int size);
void io_write(u32 a, u32 v, int size);
void missing(u32 a);                    /* a routine that was not translated */
void game_bonus(int on);                              /* the bonus stage loads its picture, or the stage's again */
void game_wait(void);                                   /* where the game waits for the next frame */
void game_poll(void);                                   /* where it works on until the next frame */
void dispatch(u32 a);
#ifndef SLOW
#define SLOW __attribute__((section(".lwram.text.loading")))
#endif
struct block { u32 count; struct { u32 at; void (*run)(void); } routine[]; };        /* sorted */
extern const struct block *game_block;  /* routines of the zone that is loaded, saturn/play */

#ifdef M68C_PAGES                       /* only the 4 KiB pages in use are in memory */
extern const u8 *game_page[0x180];
static inline const u8 *rom_ptr(u32 a) { return game_page[(a - 0x880000) >> 12] + (a & 4095); }
#else
static inline const u8 *rom_ptr(u32 a) { return game_rom + (a < 0x900000 ? a - 0x880000 : a - 0x700000); }
#endif
#define IS_RAM(a) (((a) & 0xe00000) == 0xe00000)
#define IS_ROM(a) ((a) - 0x880000 < 0x180000)
static inline u32 R8i(u32 a) { a &= 0xffffff; return IS_RAM(a) ? work_ram[a & 0xffff] : IS_ROM(a) ? *rom_ptr(a) : io_read(a, 1); }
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
static inline u32 R16i(u32 a) { a &= 0xffffff; return IS_RAM(a) ? get16(work_ram + (a & 0xffff)) : IS_ROM(a) ? get16(rom_ptr(a)) : io_read(a, 2); }
static inline u32 R32i(u32 a) { return R16i(a) << 16 | R16i(a + 2); }
static inline void W8i(u32 a, u32 v) { a &= 0xffffff; if (IS_RAM(a)) work_ram[a & 0xffff] = v; else io_write(a, v & 0xff, 1); }
static inline void W16i(u32 a, u32 v) { a &= 0xffffff; if (IS_RAM(a)) put16(work_ram + (a & 0xffff), v); else io_write(a, v & 0xffff, 2); }
static inline void W32i(u32 a, u32 v) { W16i(a, v >> 16); W16i(a + 2, v); }
/* Addresses known when compiling are resolved in place. Others go through one shared routine, which keeps the code small. */
#ifndef __sh__
u32 R8f(u32 a), R16f(u32 a), R32f(u32 a);
void W8f(u32 a, u32 v), W16f(u32 a, u32 v), W32f(u32 a, u32 v);
#else
/* These change r0 and r1 only, where a C function may change eight registers, so the values around an access stay in place. */
#define FAST_READ(S, a) ({ register u32 to_ __asm__("r0"); register u32 at_ __asm__("r4") = (a); \
    __asm__ volatile("jsr @%1\n\tnop" : "=r"(to_) : "r"(R##S##q), "r"(at_) : "r1", "t", "pr", "mach", "macl", "memory"); to_; })
#define FAST_WRITE(S, a, v) ({ u32 value_ = (v), where_ = (a); register u32 at_ __asm__("r4") = where_; register u32 v_ __asm__("r5") = value_; \
    __asm__ volatile("jsr @%0\n\tnop" : : "r"(W##S##q), "r"(at_), "r"(v_) : "r0", "r1", "t", "pr", "mach", "macl", "memory"); })
extern void R8q(void), R16q(void), R32q(void), W8q(void), W16q(void), W32q(void);
#define R8f(a) FAST_READ(8, a)
#define R16f(a) FAST_READ(16, a)
#define R32f(a) FAST_READ(32, a)
#define W8f(a, v) FAST_WRITE(8, a, v)
#define W16f(a, v) FAST_WRITE(16, a, v)
#define W32f(a, v) FAST_WRITE(32, a, v)
/* near: r4 is the address, r0 the start of work RAM less 0xFFFF0000. rom: r1 is the page, r0 the place in it, and
   likewise from 0 on for a 24-bit address of work RAM. Everything else goes to the C function with all registers kept. */
#define FAST(name, near, rom) \
    ".align 2\n.global _" #name "q\n_" #name "q:\n mov.l 8f,r0\n cmp/hi r0,r4\n bf 7f\n mov.l 9f,r0\n" near rom \
    "10: mov.l 11f,r0\n add r4,r0\n extu.w r0,r1\n cmp/eq r0,r1\n bf 5f\n mov.l 12f,r1\n bra 0b\n nop\n" \
    "5: mov.l r2,@-r15\n mov.l r3,@-r15\n mov.l r4,@-r15\n mov.l r5,@-r15\n mov.l r6,@-r15\n mov.l r7,@-r15\n sts.l pr,@-r15\n" \
    " mov.l 6f,r0\n jsr @r0\n nop\n lds.l @r15+,pr\n mov.l @r15+,r7\n mov.l @r15+,r6\n mov.l @r15+,r5\n mov.l @r15+,r4\n mov.l @r15+,r3\n rts\n mov.l @r15+,r2\n" \
    ".align 2\n6: .long _" #name "c\n8: .long 0xfffeffff\n9: .long _work_ram+0x10000\n1: .long -0x880000\n2: .long 0x180000\n3: .long _game_page\n4: .word 4095\n.align 2\n11: .long -0xff0000\n12: .long _work_ram\n"
#define PAGED "7: mov.l 1f,r0\n mov.l 2f,r1\n add r4,r0\n cmp/hs r1,r0\n bt 10f\n shlr8 r0\n shlr2 r0\n mov #-4,r1\n and r1,r0\n mov.l 3f,r1\n mov.l @(r0,r1),r1\n mov.w 4f,r0\n and r4,r0\n"
#define M68C_FAST __asm__(".text\n" \
    FAST(R8, " mov.b @(r0,r4),r0\n rts\n extu.b r0,r0\n", PAGED "0: mov.b @(r0,r1),r0\n rts\n extu.b r0,r0\n") \
    FAST(R16, " mov.w @(r0,r4),r0\n rts\n extu.w r0,r0\n", PAGED "0: mov.w @(r0,r1),r0\n rts\n extu.w r0,r0\n") \
    FAST(R32, " add r4,r0\n mov.w @r0+,r1\n mov.w @r0,r0\n shll16 r1\n extu.w r0,r0\n rts\n or r1,r0\n",     /* two words in two pages: the C function */ \
        "7: mov r4,r0\n add #2,r0\n mov.w 4f,r1\n tst r1,r0\n bt 5f\n" PAGED "0: add r1,r0\n mov.w @r0+,r1\n mov.w @r0,r0\n shll16 r1\n extu.w r0,r0\n rts\n or r1,r0\n") \
    FAST(W8, " rts\n mov.b r5,@(r0,r4)\n", "0: rts\n mov.b r5,@(r0,r1)\n7:\n") \
    FAST(W16, " rts\n mov.w r5,@(r0,r4)\n", "0: rts\n mov.w r5,@(r0,r1)\n7:\n") \
    FAST(W32, " add r4,r0\n mov r5,r1\n shlr16 r1\n mov.w r1,@r0\n add #2,r0\n rts\n mov.w r5,@r0\n", "0: add r1,r0\n mov r5,r1\n shlr16 r1\n mov.w r1,@r0\n add #2,r0\n rts\n mov.w r5,@r0\n7:\n"));
#define KEPT __attribute__((used, externally_visible))      /* only the assembly calls them */
#define M68C_MEMORY M68C_FAST \
    KEPT u32 R8c(u32 a) { return R8i(a); } KEPT u32 R16c(u32 a) { return R16i(a); } KEPT u32 R32c(u32 a) { return R32i(a); } \
    KEPT void W8c(u32 a, u32 v) { W8i(a,v); } KEPT void W16c(u32 a, u32 v) { W16i(a,v); } KEPT void W32c(u32 a, u32 v) { W32i(a,v); }
#endif
#define R8(a) (__builtin_constant_p(a) ? R8i(a) : R8f(a))
#define R16(a) (__builtin_constant_p(a) ? R16i(a) : R16f(a))
#define R32(a) (__builtin_constant_p(a) ? R32i(a) : R32f(a))
#define W8(a, v) (__builtin_constant_p(a) ? W8i(a,v) : W8f(a,v))
#define W16(a, v) (__builtin_constant_p(a) ? W16i(a,v) : W16f(a,v))
#define W32(a, v) (__builtin_constant_p(a) ? W32i(a,v) : W32f(a,v))
/* Nearly all of them are work RAM written as a negative word, so that comes first. */
#define NEAR(a) ((a) >= 0xffe00000u)
#ifndef __sh__
#define M68C_MEMORY \
    u32 R8f(u32 a) { return NEAR(a) ? work_ram[(u16)a] : R8i(a); } u32 R16f(u32 a) { return NEAR(a) ? get16(work_ram + (u16)a) : R16i(a); } \
    u32 R32f(u32 a) { return NEAR(a) ? get16(work_ram + (u16)a) << 16 | get16(work_ram + (u16)(a + 2)) : R32i(a); } \
    void W8f(u32 a, u32 v) { if (NEAR(a)) work_ram[(u16)a] = v; else W8i(a,v); } void W16f(u32 a, u32 v) { if (NEAR(a)) put16(work_ram + (u16)a,v); else W16i(a,v); } \
    void W32f(u32 a, u32 v) { if (NEAR(a)) { put16(work_ram + (u16)a,v >> 16); put16(work_ram + (u16)(a + 2),v); } else W32i(a,v); }
#endif

#define M8 0xffu
#define M16 0xffffu
#define M32 0xffffffffu
#define H8 0x80u
#define H16 0x8000u
#define H32 0x80000000u
#define SX8(v) ((u32)(s32)(s8)(v))
#define SX16(v) ((u32)(s32)(s16)(v))
#define SX32(v) ((u32)(v))
/* S is 8, 16 or 32. s, t: source and old destination. Result in r, flags in fn, fz (nonzero means Z clear), fv, fc, fx.
   fl: less than with sign, for a branch right after it. */
#define LOGIC(S) (r &= M##S, fn = r & H##S, fz = r, fv = 0, fc = 0)
#define ADD(S) (r = (t + s) & M##S, fn = r & H##S, fz = r, fv = (s ^ r) & (t ^ r) & H##S, fx = fc = ((s & t) | ((s | t) & ~r)) & H##S)
#define SUB(S) (r = (t - s) & M##S, fn = r & H##S, fz = r, fv = (s ^ t) & (r ^ t) & H##S, fl = (s32)SX##S(t) < (s32)SX##S(s), fx = fc = t < s)
#define CMP(S) (r = (t - s) & M##S, fn = r & H##S, fz = r, fv = (s ^ t) & (r ^ t) & H##S, fl = (s32)SX##S(t) < (s32)SX##S(s), fc = t < s)
/* The status register, flags only. fz is nonzero when Z is clear. */
#define FLAGS ((fx ? 16u : 0) | (fn ? 8u : 0) | (fz ? 0 : 4u) | (fv ? 2u : 0) | (fc ? 1u : 0))
#define SETFLAGS(s) (fx = (s) & 16, fn = (s) & 8, fz = ~(s) & 4, fv = (s) & 2, fc = (s) & 1)
