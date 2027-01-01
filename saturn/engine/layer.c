#include <janus.h>
#include <string.h>
#include "layer.h"

typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32;
#define VDP2REG(a) (*(volatile uint16_t *)(0x25F80000 + (a)))
/* 40 by 28 cells with 256 colours in the otherwise free bank A1. Cells run down the columns, 32 to each, so that an address is quick to make. */
#define LAYER ((volatile u8 *)0x25E20000)
#define MAP VDP2_VRAM_ADDR(1, 0x14000)
#define OPENING VDP2_VRAM_ADDR(3, 0x800)                    /* first and last dot of the opening in each line */
#define AT(x, y) (((x) & ~7) << 8 | (y) << 3 | ((x) & 7))
#define SHARED(p) ((void *)((u32)(p) | 0x20000000))         /* past the cache, for both processors */
enum { BYTES = 40 * 32 * 64, DOTS = 2048, PIECES = 24 };

struct piece { struct picture p; int16_t first, lines, x, y; u8 flags, fall; };
struct job { int x, y, radius, count; struct picture half, sign; struct piece piece[PIECES]; };
static struct job jobs[2] __attribute__((aligned(16)));
static struct shared { u32 asked, done, unused[2]; } shared[1] __attribute__((aligned(16)));
static int turn;

/* From here on only for the second processor */

/* x and y in 64ths, speeds in 1024ths of a dot for each pass */
static struct dot { int16_t x, y, vx, vy, ax, ay; u8 colour, left; } dot[DOTS] __attribute__((aligned(16)));
static u32 drawn[DOTS] __attribute__((section(".lwram.bss.drawn")));                                     /* place and colour << 24 */
static int dots, shown, opened;

static int sine(int angle)                                  /* 256 steps, 16384 is one */
{
    static const int16_t quarter[] = {
    0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897, 6270,
    6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702, 11003, 11297, 11585, 11866,
    12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426,
    15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384};
    int i = angle & 127, v = quarter[i > 64 ? 128 - i : i];
    return angle & 128 ? -v : v;
}

/* As at SDRAM 0x6002ADE (a whole picture at once, the dots slow down) and 0x6002CFE (line by line, they fall). A dot is
   speed * age + pull * age * age / 256 quarter dots away from its start, and age * age / 128 dots lower. */
static void scatter(const struct piece *q)
{
    static u32 seed = 1;
    for (int row = q->first; row < q->first + q->lines; row++) {
        const volatile u8 *p = q->p.texels + row * q->p.wide;
        int y = q->y + (q->flags & 2 ? -q->p.y - 1 - row : q->p.y + row);
        for (int i = 0; i < q->p.width && dots < DOTS; i++) {
            int colour = p[i];
            if (!colour) continue;
            u32 r = (seed = seed * 1103515245 + 12345) >> 8;
            int life, speed, pull, angle = r >> 16;
            if (q->fall) life = (r & 31) + 4, speed = 5, pull = (r >> 8 & 7) + 7, angle = (angle & 63) + 32;
            else life = (r & 63) + 32, speed = r >> 8 & 7, pull = -(speed * 64 / life);
            int down = sine(angle), right = sine(angle + 64), x = q->x + (q->flags & 1 ? -q->p.x - 1 - i : q->p.x + i);
            if (x < -64 || x > 383 || y < -64 || y > 287) continue;
            dot[dots++] = (struct dot){x * 64, y * 64, (speed * 256 + pull) * right >> 14, ((speed * 256 + pull) * down >> 14) + 8,
                pull * right >> 13, (pull * down >> 13) + 16, colour + (q->flags & 4 ? 128 : 0), life + 1};
        }
    }
}

/* Takes the dots of the last pass off the layer, then puts each where it is and moves it on. */
static void put(int x, int y)
{
    u32 *to = drawn;
    for (const u32 *p = drawn, *end = drawn + shown; p < end;) LAYER[*p++] = 0;
    x *= 64; y *= 64;
    for (struct dot *d = dot, *end = dot + dots; d < end;) {
        int nx = d->x, ny = d->y;
        u32 h = nx >> 6, v = ny >> 6;
        if (h < 320 && v < 224) LAYER[*to++ = AT(h, v)] = d->colour;
        nx += x + (d->vx >> 4); ny += y + (d->vy >> 4);
        if (!--d->left || nx + 4096 >= 448u * 64 || ny + 4096 >= 352u * 64) { *d = *--end; dots--; continue; }
        d->x = nx; d->y = ny;
        d->vx += d->ax; d->vy += d->ay;
        d++;
    }
    shown = to - drawn;
}

static void clear(void)
{
    for (int i = 0; i < BYTES / 4; i++) ((volatile u32 *)LAYER)[i] = 0;
    opened = shown = 0;
}

static void stamp(const struct picture *b, int left, int flip, int y)      /* one line of a picture. flip: upside down and mirrored.
   Before each opening the game has it unpacked with its colours from 187 on (message 7 with 51BC, the same at every end seen) */
{
    int row = flip ? 111 - y - b->y : y - 112 - b->y;
    if (row < 0 || row >= b->high) return;
    const volatile u8 *p = b->texels + row * b->wide;
    for (int k = 0; k < b->width; k++) {
        int x = left + (flip ? -b->x - 1 - k : b->x + k), v = p[k];
        if (v && x >= 0 && x < 320) LAYER[AT(x, y)] = v + 187;
    }
}

/* SDRAM 0x6003340: colour 1, one half of the picture twice, and a sign. Two more lines for each step of the radius.
   shortcut: a true circle, the original's has 32 corners and differs by one dot at most */
static void opening(const struct job *j)
{
    volatile uint16_t *w = (volatile uint16_t *)OPENING;
    for (int d = 0, wide = j->radius; d <= 112; d++) {                 /* lines above and below the middle */
        while (wide && wide * wide + d * d > j->radius * j->radius) wide--;
        int from = wide >= 160 ? 0 : 160 - wide, to = wide >= 160 ? 319 : 159 + wide;
        for (int y = 112 - d; y <= 112 + d; y += d ? 2 * d : 1) if (y < 224) { w[2 * y] = wide ? from * 2 : 2; w[2 * y + 1] = wide ? to * 2 : 0; }
    }
    for (; opened <= j->radius && opened <= 112; opened++) for (int y = 112 - opened; y <= 112 + opened; y += opened ? 2 * opened : 1) {
        if (y >= 224) continue;
        for (int x = 0; x < 320; x += 4) *(volatile u32 *)&LAYER[AT(x, y)] = 0x01010101;
        stamp(&j->half, 80, 0, y);
        stamp(&j->half, 240, 1, y);
        stamp(&j->sign, 160, 0, y);
    }
}

static void work(void)
{
    volatile struct shared *s = SHARED(shared);
    const struct job *j = SHARED(&jobs[s->asked & 1]);
    if (j->radius) opening(j);
    else if (opened) clear();
    if (j->radius) dots = 0;
    else put(j->x, j->y);                                   /* first, while the picture is not being drawn */
    for (int i = 0; i < j->count; i++) scatter(&j->piece[i]);
    s->done = s->asked;
}

/* From here on for the first processor */

void layer_start(void)
{
    vdp2_scrn_cell_format_set(&(vdp2_scrn_cell_format_t){
        .scroll_screen = VDP2_SCRN_NBG2, .ccc = VDP2_SCRN_CCC_PALETTE_256, .char_size = VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size = 2,
        .plane_size = VDP2_SCRN_PLANE_SIZE_1X1, .cpd_base = VDP2_VRAM_ADDR(1, 0), .palette_base = VDP2_CRAM_ADDR(0),
    }, &(vdp2_scrn_normal_map_t){.base_addr = {MAP, MAP, MAP, MAP}});
    vdp2_scrn_priority_set(VDP2_SCRN_NBG2, 5);              /* above all sprites. shortcut: dots of a picture behind the planes are too */
    clear();
    for (int y = 0; y < 28; y++) for (int x = 0; x < 40; x++) ((volatile u32 *)MAP)[y * 64 + x] = 1 << 20 | (0x1000 + 2 * (x * 32 + y));
    memset(SHARED(jobs), 0, sizeof jobs);
    memset(SHARED(shared), 0, sizeof shared);
    cpu_dual_comm_mode_set(CPU_DUAL_ENTRY_ICI);
    cpu_dual_slave_set(work);
}

void layer_show(void)
{
    volatile struct shared *s = SHARED(shared);
    struct job *j = SHARED(&jobs[turn]), *next;
    if (s->done != s->asked) { j->radius = 0; return; }     /* 2,000 dots can take longer than a pass: they stand still for one, the game goes on */
    VDP2REG(0xC0) = VDP2REG(0xC2) = 0; VDP2REG(0xC4) = 319 * 2; VDP2REG(0xC6) = 223;
    VDP2REG(0xD8) = 0x8000 | (OPENING >> 17 & 3); VDP2REG(0xDA) = OPENING >> 1 & 0xFFFE;
    VDP2REG(0xD2) = j->radius ? 3 : 0;                      /* the layer shows only inside of the opening */
    s->asked = (s->asked + 2 & ~1) | turn;
    cpu_dual_slave_notify();
    turn ^= 1;
    next = SHARED(&jobs[turn]);
    next->x = next->y = next->radius = next->count = 0;
}

void layer_move(int x, int y) { struct job *j = SHARED(&jobs[turn]); j->x += x; j->y += y; }

void layer_scatter(const struct picture *p, int first, int lines, int x, int y, int flags, int fall)
{
    struct job *j = SHARED(&jobs[turn]);
    if (j->count < PIECES) j->piece[j->count++] = (struct piece){*p, first, lines, x, y, flags, fall};
}

void layer_open(int radius, const struct picture *half, const struct picture *sign)
{
    struct job *j = SHARED(&jobs[turn]);
    j->radius = radius; j->half = *half; j->sign = *sign;
}
