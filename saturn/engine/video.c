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

void video_port(u32 a, u32 v, int size)
{
    if (size != 2) { missing(a); return; }
    if (!(a & 4)) { put(v); return; }
    if (half) { half = 0; place(first, v); }
    else if ((v & 0xc000) == 0x8000) { if (v >> 8 == 0x8f) step = v & 0xff; }        /* the other registers never change in play, except scroll modes */
    else { half = 1; first = v; }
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
