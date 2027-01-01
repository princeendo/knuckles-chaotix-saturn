/* The game's video transfers. The three that copy whole blocks are written by hand and take the place of the routines named here.
   All others write one value after another, which video_port() passes on. The game never reads anything back. */
#include "video.h"
#define VAR(a) (0xffff0000u | (a))
enum { MODE = 0xc1ba, STEP = 0xc1d6, COLOURS = 0xd460, QUEUE = 0xdc74 };     /* what the game notes about its own transfers */

static const u16 kept[] = {0xffff, 0xeee, 0x7ff};           /* bits that each kind of memory has */
static u32 to, step = 2, first;
static int kind, half;

static void put(u32 v)
{
    if (kind < 0) return;
    if (kind == VIDEO_TILES || (to & 0x7f) == to) video_put(kind, to & 0xfffe, v & kept[kind]);
    to = (to + step) & 0xffff;
}

/* A 32-bit command names the place: address bits 13 to 0 in the upper half, 15 and 14 in the lower one, and the kind. */
static void place(u32 high, u32 low)
{
    u32 code = high >> 14 | (low >> 2 & 0x1c);
    to = (high & 0x3fff) | (low & 3) << 14;
    kind = code == 1 ? VIDEO_TILES : code == 3 ? VIDEO_COLOURS : code == 5 ? VIDEO_SCROLL : -1;
}

static __attribute__((noinline)) void control(u32 v)        /* apart, so that video_port() has no registers to save */
{
    if (half) { half = 0; place(first, v); }
    else if ((v & 0xc000) == 0x8000) { if (v >> 8 == 0x8f) step = v & 0xff; else video_mode(v >> 8 & 31,v & 0xff); }
    else { half = 1; first = v; }
}

void video_port(u32 a, u32 v, int size)
{
    if (size != 2) missing(a);
    else if (a & 4) control(v);
    else put(v);
}

static void copy(u32 from, u32 words)
{
    step = 2;
    if (kind == VIDEO_TILES && IS_RAM(from & 0xffffff) && (from & 0xffff) + 2 * words <= 65536 && to + 2 * words <= 65536 && !(to & 1)) {
        video_copy(to,work_ram + (from & 0xffff),words);
        to = (to + 2 * words) & 0xffff;
    } else while (words--) { put(R16(from)); from += 2; }
    W16(VAR(STEP),0x8f02);
}

static void back(void)
{
    cpu.pc = R32(cpu.a[7]);
    cpu.a[7] += 4;
}

void F_8f4000(void)         /* all 64 colours */
{
    kind = VIDEO_COLOURS;
    to = 0;
    copy(VAR(COLOURS),64);
    W16(VAR(MODE),(R16(VAR(MODE)) | 0x8114) & 0xffef);
    back();
}

void F_8f4084(void)         /* the queue: length in words, half the source address, command */
{
    u32 q = VAR(QUEUE), n = R16(q);
    for (q += 2; n--; q += 10) {
        u32 from = (R32(q+2) & 0x7fffff) << 1;
        place(R16(q+6),R16(q+8));
        copy(from,R16(q));
    }
    W16(VAR(STEP),0x8f02);
    W16(VAR(QUEUE),0);
    back();
}

void F_8f41b4(void)         /* D2 words from D0 to D1 */
{
    kind = VIDEO_TILES;
    to = cpu.d[1] & 0xffff;
    copy(cpu.d[0],cpu.d[2] & 0xffff);
    back();
}

/* Unpacks pictures (Nemesis format) from A0 to the place set before. A stage or boss unpacks up to 25 KB in one pass.
   Leaves the code table and the registers as the original does. */
static void stream(const u8 *from, u32 words)
{
    if (kind == VIDEO_TILES && step == 2 && to + 2 * words <= 65536 && !(to & 1)) {
        video_copy(to,from,words);
        to = (to + 2 * words) & 0xffff;
    } else for (; words--; from += 2) put(get16(from));
}

static const u8 *source, *source_end;
static void turn_page(void)                                 /* cpu.a[0]: where source_end is for the game */
{
    u32 a = cpu.a[0] & 0xffffff, n = 4096 - (a & 4095);
    R8(a);                                                  /* so that tools/cover.py notes the page */
    source = IS_RAM(a) ? work_ram + (a & 0xffff) : rom_ptr(a);
    source_end = source + n;
    cpu.a[0] += n;
}
#define NEXT(to) do { if (p == end) { turn_page(); p = source; end = source_end; } to = *p++; } while (0)

void F_8f492a(void)
{
    /* The SH-2 cannot shift by a variable in one step, but it can multiply. */
    static const u32 by[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, 1024, 2048, 4096, 8192, 16384, 32768, 65536},
        room[] = {1, 16, 256, 4096, 65536, 1 << 20, 1 << 24, 1 << 28, 0}, alike[] = {0, 1, 0x11, 0x111, 0x1111, 0x11111, 0x111111, 0x1111111, 0x11111111};
    static u8 block[512];
    const u8 *p = 0, *end = 0;
    u32 table = VAR(0xdd56), d0, d1 = 0, d2, d3 = 8, d4 = cpu.d[4], d5 = 0, d6, d7 = cpu.d[7], used = 0, b;
    NEXT(d2); NEXT(b); d2 = d2 << 8 | b;
    u32 mixed = d2 >> 15;                                   /* each row is the difference to the one before */
    u16 rows = d2 << 3;
    d2 = 0;
    W32(cpu.a[7] - 4,0x8f4952);
    NEXT(d0);
    while (d0 != 0xff) {                        /* codes: length and what each stands for */
        u32 value = d0 & 15;
        for (;;) {
            NEXT(d0);
            if (d0 & 0x80) break;
            d7 = (d7 & 0xffff0000) | (d0 >> 4) << 4 | value | (d0 & 15) << 8;
            u32 spare = 8 - (d0 & 15), code;
            NEXT(code);
            for (u32 n = 1 << spare, at = code << spare << 1; n--; at += 2) W16(table + at,d7);
        }
    }
    NEXT(d5); NEXT(b); d5 = d5 << 8 | b;
    const u8 *codes = work_ram + 0xdd56;
    for (d6 = 16;;) {
        d7 = (d7 & 0xffffff00) | (d6 - 8);
        d1 = d5 * by[16 - d6] >> 8 & 0xff;
        if (d1 < 0xfc) { d6 -= codes[2*d1]; d0 = codes[2*d1+1]; }
        else {                                              /* spelled out */
            if (d6 < 15) { d6 += 8; NEXT(b); d5 = (d5 << 8 & 0xff00) | b; }
            d6 -= 13;
            d0 = d5 * by[16 - d6] >> 16 & 0x7f;
        }
        if (d6 < 9) { d6 += 8; NEXT(b); d5 = (d5 << 8 & 0xff00) | b; }
        d1 = d0 & 15;
        for (d0 = (d0 >> 4) + 1; d0;) {                     /* dots that are alike */
            u32 n = d0 < d3 ? d0 : d3;
            d4 = d4 * room[n] | d1 * alike[n];
            d0 -= n;
            if (d3 -= n) continue;
            if (mixed) d4 = d2 ^= d4;
            put16(block + used,d4 >> 16); put16(block + used + 2,d4);
            used += 4;
            rows--;
            if (used == sizeof block || !rows) { stream(block,used >> 1); used = 0; }
            if (!rows) goto done;
            d3 = 8;
        }
    }
done:
    cpu.a[0] -= end - p;
    cpu.d[0] = d0; cpu.d[1] = d1; cpu.d[2] = d2; cpu.d[3] = 0; cpu.d[4] = d4 & 0xffff0000; cpu.d[5] = d5; cpu.d[6] = d6; cpu.d[7] = d7;
    cpu.a[1] = table; cpu.a[3] = mixed ? 0x8f49c2 : 0x8f49b8; cpu.a[4] = 0xc00000; cpu.a[5] = 0;
    back();
}
