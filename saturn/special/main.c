/* Runs the original's special stage program at its own addresses, from the memory that tools/course.py prepares. Only what touched the 32X is
   replaced: polygons become VDP1 commands, registers are ordinary memory. tools/tunnel.py compares memory and polygons with the host.
   See docs/special.md. */
#include <janus.h>
#include <string.h>
#include "../common/disc.h"
#include "../common/pack.h"
#include "planes.h"

#define VDP1REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
#define COMMAND(n) ((volatile uint16_t *)(0x25C00000 + 32 * (n)))
enum { LIST = 1024, FIELDS = 2 };                       /* commands of one picture, and the fields that it stays at least */
struct result {
    uint32_t magic, pal, done, status, pictures, memory, polygons, count, sum_us, worst_us, worst_at, late, most, lost, sprites, other, unpacked, outlines;
} volatile result __attribute__((aligned(16)));

static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
static uint32_t pads[PACK_SECTOR] __attribute__((aligned(16)));          /* count, then a long for each picture */
static uint16_t colours[PACK_SECTOR / 2] __attribute__((aligned(16)));
static union { struct planes data; uint8_t sectors[41 * PACK_SECTOR]; } planes __attribute__((aligned(16)));
static uint8_t registers[0x400] __attribute__((aligned(16)));            /* stands for 0x20004000 */
static uint16_t shown_flag;                                              /* stands for 0x240001FE */
static volatile uint32_t fields;
static uint32_t changed, side, at, hash;
static uint32_t window[3];                              /* what the list has as its window, as at 6003834 */
static cpu_perf_t perf;

static volatile int planes_on;
static void field(void *work)
{
    (void)work;
    fields++;
    if (planes_on) planes_show();
}
static int read_disc(void *context, uint32_t sector, uint32_t count, void *to) { return disc_read(*(uint32_t *)context + sector, count, to); }

static uint32_t crc(const uint8_t *p, const uint8_t *end, uint32_t c) { return pack_crc(c, p, end - p); }

static void report(void)
{
    if (result.pictures) {                              /* the last list is drawn after the change, and seen after another one */
        while (fields == changed) ;
        while (!(VDP1REG(0x10) & 2)) ;
        VDP1REG(4) = 0;
        VDP1REG(2) = 3;
        planes_on = 0;
    }
    result.polygons = hash;
    result.memory = crc((uint8_t *)0x6008000, (uint8_t *)0x603A900, crc((uint8_t *)0x6003800, (uint8_t *)0x6003900, 0));
    result.done = 1;
    for (;;) {                                          /* for emulators that dump video memory only */
        for (unsigned i = 0; i < sizeof result / 2; i++) ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
        vdp2_tvmd_vblank_in_next_wait(1);
    }
}

static volatile uint16_t *command(void)
{
    if (at == LIST - 1) { result.lost++; return 0; }
    return COMMAND(2 + side * LIST + at++);
}

static void begin(void)
{
    static const uint16_t clear[] = {4, 0, 0xC0, 0, 0, 0, 0, 0, 319, 0, 319, 223, 0, 223};      /* colour 0 over everything, in place of an erase */
    at = 0;
    window[2] = 0;
    volatile uint16_t *c = command();
    for (int i = 0; i < 14; i++) c[i] = clear[i];
    static const int16_t edge[4][4] = {{0, 0, 319, 3}, {0, 220, 319, 223}, {0, 4, 15, 219}, {304, 4, 319, 219}};    /* black, sprites of the Genesis there */
    for (int i = 0; i < 4; i++) {
        const int16_t *e = edge[i];
        c = command();
        c[0] = 4;
        c[2] = 0xC0;
        c[3] = 3 << 14 | 63;
        c[6] = c[12] = e[0]; c[7] = c[9] = e[1]; c[8] = c[10] = e[2]; c[11] = c[13] = e[3];
    }
}

/* The list is complete: show it after the one before has been drawn and has stayed long enough. Does not wait for the change itself. */
static void show(void)
{
    *COMMAND(2 + side * LIST + at) = 0x8000;
    if (at > result.most) result.most = at;
    while (fields == changed) ;                         /* the change that the last call asked for */
    while (!(VDP1REG(0x10) & 2)) ;
    if (fields - changed > FIELDS) result.late++;
    while (fields - changed < FIELDS) ;
    COMMAND(1)[1] = (2 + side * LIST) * 4;
    VDP1REG(2) = 3;
    changed = fields;
    side ^= 1;
}

/* In place of the wait for the vertical blank at 6001232. The original's interrupt runs here, so that each run is the same. */
__attribute__((used)) void special_wait(uint32_t count)
{
    cpu_perf_stop(&perf);
    uint32_t us = cpu_perf_us_get(&perf);
    if (result.pictures) {
        result.sum_us += us;
        if (us > result.worst_us) { result.worst_us = us; result.worst_at = result.pictures; }
    }
    show();
    for (uint32_t i = 0; i < count; i++) ((void (*)(void))0x600128C)();
    *(uint32_t *)0x6003824 = 0;
    if (result.pictures == pads[0]) report();
    memcpy(registers + 0x22, &pads[++result.pictures], 4);
    begin();
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
}

/* In place of the filling at 6004642: the clipped corners, and the colour twice. */
void special_polygon(const int16_t *p, uint32_t colour)
{
    uint32_t n = *(const uint32_t *)p;
    if (!n) return;
    p += 2;
    int low = p[1], high = low;
    for (uint32_t i = 1; i < n; i++) { int y = p[2 * i + 1]; if (y < low) low = y; if (y > high) high = y; }
    if (low == high) return;
    uint32_t h = hash * 31 + (colour & 255);
    for (uint32_t i = 0; i < n; i++) h = h * 31 + ((const uint32_t *)p)[i];
    hash = h;
    result.count++;
    for (uint32_t i = 1; i + 1 < n; i += 2) {
        uint32_t last = i + 2 < n ? i + 2 : n - 1;
        volatile uint16_t *c = command();
        if (!c) return;
        c[0] = 4;
        c[2] = 0xC0;
        c[3] = 3 << 14 | 0x100 | (colour & 255);
        volatile uint32_t *to = (volatile uint32_t *)(c + 6);
        to[0] = *(const uint32_t *)p;
        to[1] = ((const uint32_t *)p)[i];
        to[2] = ((const uint32_t *)p)[i + 1];
        to[3] = ((const uint32_t *)p)[last];
    }
}

/* Pictures are unpacked into video memory the first time and stay there: a course has 71 at most, 54 KB. */
static struct picture { const int16_t *art; int16_t x, y, wide, high; uint32_t at; } pictures[256];
static uint32_t texture;

static const struct picture *unpacked(const int16_t *art)
{
    uint32_t i = (uint32_t)art >> 1 & 255;
    while (pictures[i].art && pictures[i].art != art) i = (i + 1) & 255;
    struct picture *p = &pictures[i];
    if (p->art) return p;
    int x = art[0], y = art[2] >> 8, wide = (art[1] - x + 8) & ~7, high = (art[3] >> 8) - y + 1;
    /* shortcut: never cleared, which is enough for one course. Needs a fresh start with each course. */
    if (wide <= 0 || wide > 504 || high <= 0 || high > 255 || texture + wide * high > 0x80000 || ++result.unpacked > 200) { result.lost++; return 0; }
    *p = (struct picture){art, x, y, wide, high, texture};
    volatile uint8_t *to = (volatile uint8_t *)(0x25C00000 + texture);
    for (int k = 0; k < wide * high / 4; k++) ((volatile uint32_t *)to)[k] = 0;
    const int8_t *run = (const int8_t *)(art + 4);      /* first and last dot, row, dots. Two equal bytes end it */
    while (run[0] != run[1]) {
        int count = (run[1] - run[0]) & 255, at = (run[2] - y) * wide + run[0] - x;
        for (int k = 0; k < count; k++) to[at + k] = run[4 + k];
        run += 4 + ((count + 1) & ~1);
    }
    texture += wide * high;
    return p;
}

static void clip(void)
{
    const uint32_t *w = (const uint32_t *)0x6003834;
    if (w[0] == window[0] && w[1] == window[1] && w[2] == window[2]) return;
    volatile uint16_t *c = command();
    if (!c) return;
    memcpy(window, w, 12);
    c[0] = 8;
    c[6] = w[0] >> 16;
    c[7] = w[1] >> 8;
    c[10] = (w[0] & 0xFFFF) - 1;
    c[11] = w[2] >> 8;
}

/* One side of a picture on the screen, as the original steps through it: 16 bits of fraction, rounded down. */
static int side_of(int at, int first, int size, int scale, int turned, int *last)
{
    int low = turned ? -(first + size) : first;
    *last = (at * 65536 + (low + size) * scale) >> 16;
    return (at * 65536 + low * scale) >> 16;
}

/* At 6001380 in full size, at 6001F18 with two divisors, where 256 is full size. */
__attribute__((used)) void special_shrunk(int x, int y, uint32_t flags, const int16_t *art, uint32_t across, uint32_t down)
{
    result.sprites++;
    if (flags > 3) { result.other++; return; }
    if (x < -1024 || x > 1343 || y < -1024 || y > 1247 || across - 8 > 0x10000 || down - 8 > 0x10000) return;
    const struct picture *p = unpacked(art);
    if (!p) return;
    int right, bottom;
    int left = side_of(x, p->x, p->wide, across == 256 ? 65536 : 0x1000000 / across, flags & 1, &right);
    int top = side_of(y, p->y, p->high, down == 256 ? 65536 : 0x1000000 / down, flags & 2, &bottom);
    if (left >= right || top >= bottom || left >= 320 || top >= 224 || right <= 0 || bottom <= 0) return;
    clip();
    volatile uint16_t *c = command();
    if (!c) return;
    c[0] = 1 | flags << 4;
    c[2] = 0x4A0;
    c[3] = 3 << 14 | 0x100;
    c[4] = p->at >> 3;
    c[5] = (p->wide >> 3) << 8 | p->high;
    c[6] = left;
    c[7] = top;
    c[10] = right - 1;
    c[11] = bottom - 1;
}

/* Moves one end of a line into the numbers that VDP1 can take. Returns 0 when nothing of the line can be seen. */
static int inside(int *x, int *y, int u, int v)
{
    enum { FAR = 1000 };
    for (int i = 0; i < 2; i++) {
        int limit = *x < -FAR ? -FAR : *x > FAR ? FAR : *x;
        if (limit != *x) {
            if (*x < 0 ? u < -FAR : u > FAR) return 0;
            *y += (v - *y) * (limit - *x) / (u - *x);
            *x = limit;
        }
        int t = *x; *x = *y; *y = t;                    /* the same for the other direction */
        t = u; u = v; v = t;
    }
    return 1;
}

/* At 6004ABC: a closed outline, the walls in courses 6 to 11. */
__attribute__((used)) void special_lines(const uint8_t *p, uint32_t colour)
{
    int n = *p++;
    uint32_t h = hash * 31 + (colour & 255);
    int16_t corner[64][2];
    if (n > 64) { result.other++; return; }
    memcpy(corner, p, 4 * n);
    for (int i = 0; i < n; i++) h = h * 31 + *(uint32_t *)corner[i];
    hash = h;
    result.outlines++;
    clip();
    for (int i = 0, k = n - 1; i < n; k = i++) {
        int x = corner[k][0], y = corner[k][1], u = corner[i][0], v = corner[i][1];
        if (x < 16 && u < 16 || x > 303 && u > 303 || y < 4 && v < 4 || y > 219 && v > 219) continue;
        if (!inside(&x, &y, u, v) || !inside(&u, &v, x, y)) continue;
        volatile uint16_t *c = command();
        if (!c) return;
        c[0] = 6;
        c[2] = 0x4C0;
        c[3] = 3 << 14 | 0x100 | (colour & 255);
        c[6] = x; c[7] = y; c[8] = u; c[9] = v;
    }
}
__attribute__((used)) void special_sprite(int x, int y, uint32_t flags, const int16_t *art) { special_shrunk(x, y, flags, art, 256, 256); }
__attribute__((used)) void special_other(void) { result.other++; }
void special_end(void) { report(); }

/* The original's routines keep what ours may change. */
#define KEEP(name, before, after) __asm__(".text\n.align 2\n.global _" #name "_entry\n_" #name "_entry:\n" \
    "sts.l pr,@-r15\nmov.l r1,@-r15\nmov.l r2,@-r15\nmov.l r3,@-r15\nmov.l r4,@-r15\nmov.l r5,@-r15\nmov.l r6,@-r15\nmov.l r7,@-r15\n" before \
    "mov.l 1f,r0\njsr @r0\nnop\n" after \
    "mov.l @r15+,r7\nmov.l @r15+,r6\nmov.l @r15+,r5\nmov.l @r15+,r4\nmov.l @r15+,r3\nmov.l @r15+,r2\nmov.l @r15+,r1\nlds.l @r15+,pr\nrts\nnop\n" \
    ".align 2\n1: .long _" #name "\n"); extern void name##_entry(void)
KEEP(special_wait, "mov r2,r4\n", "");
KEEP(special_sprite, "mov r4,r7\nmov r1,r4\nmov r2,r5\nmov r3,r6\n", "");
KEEP(special_shrunk, "mov.l r6,@-r15\nmov.l r5,@-r15\nmov r4,r7\nmov r1,r4\nmov r2,r5\nmov r3,r6\n", "add #8,r15\n");
KEEP(special_lines, "mov r1,r4\nmov r13,r5\n", "");
KEEP(special_other, "", "");

static void jump(uint32_t from, void (*to)(void))       /* mov.l to,r0; jmp @r0 */
{
    uint16_t *p = (uint16_t *)from;
    *p++ = 0xD001;
    *p++ = 0x402B;
    *p++ = 9;
    if (!(from & 2)) *p++ = 9;
    *(uint32_t *)p = (uint32_t)to;
}

static void patch(void)
{
    static const uint16_t polygon[] = {0x6483, 0xD002, 0x400B, 0x65D3, 0xA074, 9, 9};     /* special_polygon(r8, r13), then to the end at 6004736 */
    memcpy((void *)0x6004642, polygon, sizeof polygon);
    *(uint32_t *)0x6004650 = (uint32_t)special_polygon;
    jump(0x6001232, special_wait_entry);
    jump(0x6001380, special_sprite_entry);
    jump(0x6001F18, special_shrunk_entry);
    jump(0x6004A82, special_other_entry);               /* dots: no course has them in the runs so far */
    jump(0x6004ABC, special_lines_entry);
    jump(0x6001164, special_end);
    *(uint16_t *)0x6004BA0 = *(uint16_t *)0x6006172 = *(uint16_t *)0x60065E8 = 9;       /* waits for the other processors */
    for (uint32_t *p = (uint32_t *)0x6001000; p < (uint32_t *)0x6008000; p++) {
        if (*p - 0x20004000 < sizeof registers) *p += ((uint32_t)registers | 0x20000000) - 0x20004000;
        if (*p == 0x240001FE) *p = (uint32_t)&shown_flag;
    }
    cpu_cache_purge();
}

void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
    vdp2_vram_control_set(&(vdp2_vram_ctl_t){.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH});
    vdp2_tvmd_display_set();
    vdp_sync_vblank_in_set(field, 0);
}

void main(void)
{
    static struct pack pack;
    static uint32_t start;
    uint32_t bytes;
    result.magic = 0x4B435350;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    disc_init();
    cpu_perf_init();                                    /* after disc_init: the other way round its interrupt was not counted */
    result.status = disc_find("SPECIAL.PAK", &start, &bytes) ? PACK_IO : pack_open(&pack, read_disc, &start, bytes, directory);
    if (!result.status) result.status = pack_load(&pack, "PADS", pads, sizeof pads, NULL);
    if (!result.status) result.status = pack_load(&pack, "COLR", colours, sizeof colours, NULL);
    if (!result.status) result.status = pack_load(&pack, "PLAN", &planes, sizeof planes, NULL);
    if (!result.status) result.status = pack_load(&pack, "COUR", (void *)0x6001000, 0x3F000, NULL);
    if (result.status) report();
    patch();

    planes_start(&planes.data);
    vdp2_sprite_priority_set(3, 4);
    vdp2_regs_get()->spctl = 0;                         /* type 0: two priority bits, 11 colour bits */
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), (rgb1555_t){.raw = 0x8000});
    vdp2_sync();
    vdp2_sync_wait();
    for (int i = 0; i < 256; i++) ((volatile uint16_t *)VDP2_CRAM_ADDR(0x100))[i] = colours[i];
    static const uint16_t setup[2][16] = {{9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 319, 223}, {0x100A}};      /* clip, then local origin and a jump to the list */
    for (int i = 0; i < 32; i++) COMMAND(0)[i] = setup[i / 16][i % 16];
    *COMMAND(2) = *COMMAND(2 + LIST) = 0x8000;
    COMMAND(1)[1] = 2 * 4;
    VDP1REG(0) = VDP1REG(6) = VDP1REG(8) = 0;
    VDP1REG(10) = 320 / 8 << 9 | 223;
    vdp2_tvmd_vblank_in_next_wait(1);
    VDP1REG(4) = 2;                                     /* draw after each change */
    VDP1REG(2) = 3;
    changed = fields;
    planes_on = 1;
    texture = 32 * (2 + 2 * LIST);
    begin();
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    /* Into the original's main loop, on its own stack. It never comes back. */
    __asm__ volatile("mov %0,r15\njmp @%1\nnop" : : "r"(0x603FFBC), "r"(0x6001152));
    for (;;) ;
}
