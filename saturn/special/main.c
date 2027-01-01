/* Runs the original's special stage program at its own addresses, from the memory that tools/course.py prepares. Only what touched the 32X is
   replaced: polygons become VDP1 commands, registers are ordinary memory. tools/tunnel.py compares memory and polygons with the host.
   See docs/special.md. */
#include <janus.h>
#include <string.h>
#include "../common/disc.h"
#include "../common/pack.h"

#define VDP1REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
#define COMMAND(n) ((volatile uint16_t *)(0x25C00000 + 32 * (n)))
enum { LIST = 1024, FIELDS = 2 };                       /* commands of one picture, and the fields that it stays at least */
struct result {
    uint32_t magic, pal, done, status, pictures, memory, polygons, count, sum_us, worst_us, worst_at, late, most, lost, sprites, other;
} volatile result __attribute__((aligned(16)));

static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
static uint32_t pads[PACK_SECTOR] __attribute__((aligned(16)));          /* count, then a long for each picture */
static uint16_t colours[PACK_SECTOR / 2] __attribute__((aligned(16)));
static uint8_t registers[0x400] __attribute__((aligned(16)));            /* stands for 0x20004000 */
static uint16_t shown_flag;                                              /* stands for 0x240001FE */
static volatile uint32_t fields;
static uint32_t changed, side, at, hash;
static cpu_perf_t perf;

static void field(void *work) { (void)work; fields++; }
static int read_disc(void *context, uint32_t sector, uint32_t count, void *to) { return disc_read(*(uint32_t *)context + sector, count, to); }

static uint32_t crc(const uint8_t *p, const uint8_t *end, uint32_t c) { return pack_crc(c, p, end - p); }

static void report(void)
{
    result.polygons = hash;
    result.memory = crc((uint8_t *)0x6008000, (uint8_t *)0x603A900, crc((uint8_t *)0x6003800, (uint8_t *)0x6003900, 0));
    memcpy((void *)VDP2_VRAM_ADDR(0, 0), (void *)0x6001000, 0x3A000);       /* to look at after a difference, in the emulators that dump video memory only */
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
    volatile uint16_t *c = command();
    for (int i = 0; i < 14; i++) c[i] = clear[i];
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

/* At 6001380 and 6001F18. */
__attribute__((used)) void special_sprite(int x, int y, uint32_t flags, const void *art) { (void)x; (void)y; (void)flags; (void)art; result.sprites++; }
__attribute__((used)) void special_other(void) { result.other++; }
void special_end(void) { report(); }

/* The original's routines keep what ours may change. */
#define KEEP(name, before) __asm__(".text\n.align 2\n.global _" #name "_entry\n_" #name "_entry:\n" \
    "sts.l pr,@-r15\nmov.l r1,@-r15\nmov.l r2,@-r15\nmov.l r3,@-r15\nmov.l r4,@-r15\nmov.l r5,@-r15\nmov.l r6,@-r15\nmov.l r7,@-r15\n" before \
    "mov.l 1f,r0\njsr @r0\nnop\n" \
    "mov.l @r15+,r7\nmov.l @r15+,r6\nmov.l @r15+,r5\nmov.l @r15+,r4\nmov.l @r15+,r3\nmov.l @r15+,r2\nmov.l @r15+,r1\nlds.l @r15+,pr\nrts\nnop\n" \
    ".align 2\n1: .long _" #name "\n"); extern void name##_entry(void)
KEEP(special_wait, "mov r2,r4\n");
KEEP(special_sprite, "mov r4,r7\nmov r1,r4\nmov r2,r5\nmov r3,r6\n");
KEEP(special_other, "");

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
    jump(0x6001F18, special_sprite_entry);
    jump(0x6004A82, special_other_entry);               /* dots and lines: no course has them in the runs so far */
    jump(0x6004ABC, special_other_entry);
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
    if (!result.status) result.status = pack_load(&pack, "COUR", (void *)0x6001000, 0x3F000, NULL);
    if (result.status) report();
    patch();

    vdp2_vram_cycp_clear();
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
    begin();
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    /* Into the original's main loop, on its own stack. It never comes back. */
    __asm__ volatile("mov %0,r15\njmp @%1\nnop" : : "r"(0x603FFBC), "r"(0x6001152));
    for (;;) ;
}
