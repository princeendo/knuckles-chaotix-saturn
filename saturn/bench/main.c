/* Composition cost of synthetic scenes sized from the captured layers. No game data.
   Results stay in `result`, read from emulator memory by tools/bench.py. */
#include <janus.h>

#define W 320
#define H 224
#define REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
#define CMDS ((volatile uint16_t *)0x25C00000)
#define TEX 0x10000 /* texture offset in VDP1 VRAM */
#define TRIES 4

enum { SPRITES, ZOOM, ROTATE, FLAT, SOFT_SPRITES, SOFT_ZOOM, SOFT_ROTATE, SOFT_FLAT, SOFT_COPY, LINES, KINDS };

struct result {
    uint32_t magic, pal, done;
    uint32_t us[KINDS]; /* worst of TRIES */
} volatile result __attribute__((aligned(16)));

static uint8_t canvas[W * H] __attribute__((aligned(4)));
static uint8_t texture[64 * 64] __attribute__((aligned(4)));
static uint32_t scroll[2][H];
static unsigned slot;

static void command(unsigned ctrl, unsigned mode, unsigned color, unsigned size, const int16_t *v)
{
    volatile uint16_t *c = CMDS + 16 * slot++;
    c[0] = ctrl; c[1] = 0; c[2] = mode; c[3] = color; c[4] = TEX / 8; c[5] = size;
    for (unsigned i = 0; i < 8; i++) c[6 + i] = v ? v[i] : 0;
    c[14] = 0;
}

static void begin(void)
{
    const int16_t clip[8] = {0, 0, 0, 0, W - 1, H - 1, 0, 0};
    slot = 0;
    command(9, 0, 0, 0, clip);
    command(10, 0, 0, 0, NULL);
}

/* Draw at once and wait for the drawing-end flag. */
static void plot(void)
{
    command(0x8000, 0, 0, 0, NULL);
    REG(4) = 1;
    while (!(REG(0x10) & 2)) ;
}

#define P8 0x00A0 /* 256 colors, transparent index 0, end codes off */
static void quad(unsigned ctrl, int cx, int cy, int half, int s, int c)
{
    int ax = (-c + s) * half >> 8, ay = (-s - c) * half >> 8;
    int bx = (c + s) * half >> 8, by = (s - c) * half >> 8;
    const int16_t v[8] = {cx + ax, cy + ay, cx + bx, cy + by, cx - ax, cy - ay, cx - bx, cy - by};
    command(ctrl, P8, 0, 64 / 8 << 8 | 64, v);
}

static void hud(void)
{
    /* 24 glyphs and tether sparks of 16x16, two 64x64 characters */
    for (int i = 0; i < 24; i++) {
        const int16_t v[8] = {8 + i % 8 * 18, 8 + i / 8 * 18};
        command(0, P8, 0, 16 / 8 << 8 | 16, v);
    }
    for (int i = 0; i < 2; i++) {
        const int16_t v[8] = {80 + i * 96, 120};
        command(0, P8, 0, 64 / 8 << 8 | 64, v);
    }
}

static void soft(int x0, int y0, int w, int h, int32_t u0, int32_t v0, int32_t dux, int32_t dvx, int32_t duy, int32_t dvy)
{
    for (int y = 0; y < h; y++, u0 += duy, v0 += dvy) {
        uint8_t *d = canvas + (y0 + y) * W + x0;
        int32_t u = u0, v = v0;
        for (int x = 0; x < w; x++, d++, u += dux, v += dvx) {
            if (((uint32_t)u | (uint32_t)v) >> 22) continue; /* outside the 64x64 texture */
            uint8_t p = texture[(v >> 16) * 64 + (u >> 16)];
            if (p) *d = p;
        }
    }
}

static void run(unsigned kind)
{
    switch (kind) {
    case SPRITES: begin(); hud(); plot(); break;
    case ZOOM: begin(); hud(); quad(2, 200, 110, 80, 0, 256); plot(); break;
    case ROTATE: begin(); hud(); quad(2, 200, 110, 80, 181, 181); plot(); break;
    case FLAT:
        /* Special stage: 160 flat quads of 28x32 tile the screen exactly twice, less clipping */
        begin();
        for (int i = 0; i < 168; i++) {
            int x = i % 12 * 28, y = i / 12 * 32 % H;
            const int16_t v[8] = {x, y, x + 27, y, x + 27, y + 31, x, y + 31};
            command(4, 0x00C0, 0x8000 | i, 0, v);
        }
        plot();
        break;
    case SOFT_SPRITES:
        for (int i = 0; i < 24; i++) soft(8 + i % 8 * 18, 8 + i / 8 * 18, 16, 16, 0, 0, 65536, 0, 0, 65536);
        for (int i = 0; i < 2; i++) soft(80 + i * 96, 120, 64, 64, 0, 0, 65536, 0, 0, 65536);
        break;
    case SOFT_ZOOM: soft(120, 30, 160, 160, 0, 0, 26214, 0, 0, 26214); break;
    case SOFT_ROTATE: soft(88, 0, 224, 224, 32 << 16, -(32 << 16), 18536, 18536, -18536, 18536); break;
    case SOFT_FLAT:
        for (int i = 0; i < 168; i++) {
            uint8_t *d = canvas + i / 12 * 32 % H * W + i % 12 * 28;
            int w = i % 12 == 11 ? 12 : 28;
            for (int y = 0; y < 32; y++, d += W)
                for (int x = 0; x < w; x += 4) *(uint32_t *)(d + x) = i * 0x01010101u;
        }
        break;
    case SOFT_COPY: {
        /* CPU copy of the finished canvas to VDP2 VRAM */
        volatile uint32_t *d = (volatile uint32_t *)VDP2_VRAM_ADDR(0, 0);
        const uint32_t *s = (const uint32_t *)canvas;
        for (unsigned i = 0; i < sizeof canvas / 4; i++) d[i] = s[i];
        break;
    }
    case LINES: {
        /* Horizontal line scroll for two planes, built and copied each frame */
        volatile uint32_t *d = (volatile uint32_t *)VDP2_VRAM_ADDR(2, 0);
        for (unsigned y = 0; y < H; y++) {
            scroll[0][y] = (result.done + y * 3) << 16;
            scroll[1][y] = (result.done + y) << 15;
        }
        for (unsigned y = 0; y < H; y++) { *d++ = scroll[0][y]; *d++ = scroll[1][y]; }
        break;
    }
    }
}

void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_tvmd_display_set();
}

void main(void)
{
    result.magic = 0x4B434245;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    cpu_perf_init();
    for (unsigned i = 0; i < sizeof texture; i++) texture[i] = (i * 7 >> 3 & 15) ? 1 + (i & 63) : 0;
    for (unsigned i = 0; i < sizeof texture / 2; i++)
        ((volatile uint16_t *)(0x25C00000 + TEX))[i] = ((uint16_t *)texture)[i];
    vdp2_sync();
    vdp2_sync_wait();
    REG(0) = 0;
    REG(2) = 2; /* manual frame change, so a long plot is not cut short */
    for (;;) {
        for (unsigned kind = 0; kind < KINDS; kind++) {
            uint32_t worst = 0;
            for (unsigned i = 0; i < TRIES; i++) {
                cpu_perf_t perf;
                cpu_perf_clear(&perf);
                cpu_perf_start(&perf);
                run(kind);
                cpu_perf_stop(&perf);
                uint32_t us = cpu_perf_us_get(&perf);
                if (us > worst) worst = us;
            }
            result.us[kind] = worst;
        }
        result.done++;
        /* Mirror for emulators that dump video memory only */
        for (unsigned i = 0; i < sizeof result / 2; i++)
            ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
    }
}
