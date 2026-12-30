/* Playable solo stage. Pad 1 plays. tools/stage.py makes the data, and can add a recorded pad log that is replayed and checked. */
#include <janus.h>
#include <string.h>
#include "../common/pack.h"
#include "../common/music.h"
#include "../common/disc.h"
#include "stage.h"

#define VDP1REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
#define VDP2REG(a) (*(volatile uint16_t *)(0x25F80000 + (a)))
#define CELLS VDP2_VRAM_ADDR(0, 0)
#define MAP(n) VDP2_VRAM_ADDR(2, 0x4000 * (n))
#define LINES VDP2_VRAM_ADDR(3, 0)
#define BACK VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SECTORS(n) (((n) + PACK_SECTOR - 1) / PACK_SECTOR * PACK_SECTOR)
enum { BUFFER = 320*1024, TEXTURES = 0x1000, FIELD_LINES = 224,
       END = 3152 };        /* the leader's x at which the original starts its partner scene */
struct art { uint16_t texture, size; int16_t x, y; uint16_t width, color; };
struct test { uint16_t passes, prompt;      /* prompt: hold the sprites of the last pass, not the one before */
              uint32_t digest; uint8_t pad[]; };
struct result { uint32_t magic, pal, done, status, passes, digest, worst_us, late, unported, pads; } volatile result __attribute__((aligned(16)));

static uint8_t buffer[BUFFER] __attribute__((aligned(16), section(".lwram.bss.buffer")));
static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
static uint8_t ram[65536] __attribute__((aligned(16)));     /* level data and the opening state, never changed */
static uint8_t tables[SECTORS(9984)] __attribute__((aligned(16)));
static uint8_t script[SECTORS(8192)] __attribute__((aligned(16)));
static uint8_t art[SECTORS(4096)] __attribute__((aligned(16)));
static uint8_t pose[PACK_SECTOR] __attribute__((aligned(16)));
static uint8_t test[SECTORS(4096)] __attribute__((aligned(16)));
static uint8_t song[SECTORS(8192)] __attribute__((aligned(16)));
static uint8_t effect[SECTORS(32768)] __attribute__((aligned(16)));
static struct stage stage;
static struct music music;
static struct effects effects;
static int shown_x, shown_y;                                /* map block at the corner of the drawn part */

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = disc_read(*(uint32_t *)context + sector, count, to);
    cpu_cache_purge();
    return status;
}

static void sample(void *unused)
{
    (void)unused;
    smpc_peripheral_intback_issue();
}

/* Same bit order as the Mega Drive pad byte at FFC13C: Start A C B Right Left Down Up */
static uint8_t pad(uint8_t port)
{
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(port, &d);
    if (!d.connected) return 0;
    return d.pressed.button.start << 7 | d.pressed.button.a << 6 | d.pressed.button.c << 5 | d.pressed.button.b << 4
        | d.pressed.button.right << 3 | d.pressed.button.left << 2 | d.pressed.button.down << 1 | d.pressed.button.up;
}

static void copy(uint32_t to, const uint8_t *from, uint32_t bytes)
{
    for (uint32_t i = 0; i < bytes / 2; i++) ((volatile uint16_t *)to)[i] = ((const uint16_t *)from)[i];
}

/* One 16-pixel map block, as four two-word patterns in a 64 by 64 cell page that wraps */
static void block(int plane, int bx, int by)
{
    int flips;
    const uint16_t *t = (const uint16_t *)stage_block(&stage, ram, plane, bx * 16, by * 16, &flips);
    volatile uint16_t *to = (volatile uint16_t *)MAP(plane);
    for (int i = 0; i < 4; i++) {
        unsigned n = t[i ^ flips] ^ flips << 11;
        volatile uint16_t *p = to + 2 * (((by * 2 + (i >> 1)) & 63) * 64 + ((bx * 2 + (i & 1)) & 63));
        p[0] = (n >> 12 & 1) << 15 | (n >> 11 & 1) << 14 | (n >> 15) << 13 | (n >> 13 & 3);
        p[1] = n & 0x7FF;
    }
}

/* The screen touches at most 21 by 15 blocks. Draw those that were not on screen before. */
static void foreground(int force)
{
    int x = stage.x >> 4, y = stage.y >> 4;
    if (!force && x == shown_x && y == shown_y) return;
    for (int by = y; by < y + 15; by++)
        for (int bx = x; bx < x + 21; bx++)
            if (force || bx < shown_x || bx >= shown_x + 21 || by < shown_y || by >= shown_y + 15) block(0, bx, by);
    shown_x = x;
    shown_y = y;
}

static void screen(int n)
{
    const vdp2_scrn_t scroll = n ? VDP2_SCRN_NBG1 : VDP2_SCRN_NBG0;
    const vdp2_scrn_cell_format_t format = {
        .scroll_screen = scroll, .ccc = VDP2_SCRN_CCC_PALETTE_16, .char_size = VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size = 2,
        .plane_size = VDP2_SCRN_PLANE_SIZE_1X1, .cpd_base = CELLS, .palette_base = VDP2_CRAM_ADDR(0),
    };
    const vdp2_scrn_normal_map_t map = {.base_addr = {MAP(n), MAP(n), MAP(n), MAP(n)}};
    vdp2_scrn_cell_format_set(&format, &map);
    vdp2_scrn_priority_set(scroll, 2);      /* the pattern's priority bit replaces bit 0: 2 or 3 */
    vdp2_scrn_sf_set(scroll, VDP2_SCRN_SF_MODE_1, VDP2_SCRN_SF_TYPE_CELL_PRIORITY, VDP2_SCRN_SF_CODE_A);
}

static void video(void)
{
    screen(0);
    screen(1);
    vdp2_scrn_ls_set(&(vdp2_scrn_ls_format_t){.scroll_screen = VDP2_SCRN_NBG1, .table_base = LINES, .interval = 0, .type = VDP2_SCRN_LS_TYPE_HORZ});
    vdp2_scrn_back_color_set(BACK, (rgb1555_t){.raw = ((const uint16_t *)pose)[1]});
    /* Names in B0, cells in A0, as measured in saturn/scene. */
    const vdp2_vram_cycp_t reads = {.pt = {{.raw = 0xFFFF45FF}, {.raw = 0xFFFFFFFF}, {.raw = 0x01FFFFFF}, {.raw = 0xFFFFFFFF}}};
    vdp2_vram_cycp_set(&reads);
    for (int i = 0; i < 4; i++) vdp2_sprite_priority_set(i, i + 1);
    vdp2_regs_get()->spctl = 0;             /* type 0: two priority bits, 11 colour bits */
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);
    vdp2_sync();
    vdp2_sync_wait();
    /* Swap and erase every field. Each list is started by hand once it is complete. */
    VDP1REG(0) = 0;
    VDP1REG(2) = 0;
    VDP1REG(4) = 0;
    VDP1REG(6) = 0;
    VDP1REG(8) = 0;
    VDP1REG(10) = 320 / 8 << 9 | 223;
    volatile uint16_t *c = (volatile uint16_t *)0x25C00000;
    static const uint16_t setup[2][16] = {{9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 319, 223}, {10}};
    for (int i = 0; i < 32; i++) c[i] = setup[i / 16][i % 16];
}

/* Runs in vertical blank. */
static void show_planes(void)
{
    volatile uint32_t *line = (volatile uint32_t *)LINES;
    uint32_t strips[64];
    VDP2REG(0x70) = stage.x & 0x7FF;
    VDP2REG(0x74) = stage.y & 0x7FF;
    VDP2REG(0x80) = 0;
    VDP2REG(0x84) = stage.backy & 0x7FF;
    for (int i = 0; i < 64; i++) strips[i] = (uint32_t)(-(stage.strip[stage.script->strips[i]] >> 16) & 0x1FF) << 16;
    for (int y = 0; y < FIELD_LINES; y++) line[y] = strips[(stage.backy + y) >> 3 & 63];
    const uint16_t *cycle = (const uint16_t *)stage.script->cycle[stage.cycle];
    for (int i = 0; i < 3; i++) ((volatile uint16_t *)VDP2_CRAM_ADDR(0))[stage.script->cycle_at[i]] = cycle[i];
    foreground(0);
}

static volatile uint16_t *draw(volatile uint16_t *c, const struct piece *piece, int count)
{
    for (int i = 0; i < count; i++) {
        const struct piece *p = piece + i;
        if (!p->shown) continue;
        const struct art *a = (const struct art *)art + p->art;
        int wide = (a->size >> 8) * 8, high = a->size & 255;
        c[0] = (p->flip & 3) << 4;
        c[2] = 0xA0;
        c[3] = a->color;
        c[4] = TEXTURES / 8 + a->texture;
        c[5] = a->size;
        int x = p->flip & 1 ? -a->x - wide : a->x, y = p->flip & 2 ? -a->y - high : a->y;
        if (p->shrink != 256) {
            x = -((-x * 256 + p->shrink - 1) / p->shrink);        /* rounds down, only for the PAUSE word, which starts left of and above its place */
            y = -((-y * 256 + p->shrink - 1) / p->shrink);
            c[0] |= 1;
            c[8] = c[9] = 0;
            c[10] = p->x + x + wide * (a->width * 256 / p->shrink) / a->width - 1;     /* the padding is stretched too */
            c[11] = p->y + y + high * 256 / p->shrink - 1;
        }
        c[6] = p->x + x;
        c[7] = p->y + y;
        c += 16;
    }
    return c;
}

/* Buffers swap at the end of vertical blank. A list started after it is shown one field later, with the planes of `coins`. */
static void show_sprites(const struct piece coins[COINS], const struct piece others[PIECES])
{
    volatile uint16_t *c = (volatile uint16_t *)0x25C00040;
    c = draw(c, coins, COINS);
    c = draw(c, others, PIECES);
    c[0] = 0x8000;
    VDP1REG(4) = 1;
}

static int load(struct pack *pack)
{
    int status = pack_load(pack, "MAP ", ram, sizeof ram, NULL);
    if (!status) status = pack_load(pack, "TABL", tables, sizeof tables, NULL);
    if (!status) status = pack_load(pack, "ANIM", script, sizeof script, NULL);
    if (!status) status = pack_load(pack, "POSE", pose, sizeof pose, NULL);
    if (!status) status = pack_load(pack, "ART ", art, sizeof art, NULL);
    if (!status) status = pack_load(pack, "TILE", buffer, sizeof buffer, NULL);
    if (!status) copy(CELLS, buffer, 0xC000);
    if (!status) status = pack_load(pack, "CRAM", buffer, sizeof buffer, NULL);
    if (!status) copy(VDP2_CRAM_ADDR(0), buffer, 1024);
    uint32_t size = 0;
    if (!status) status = pack_load(pack, "TEXT", buffer, sizeof buffer, &size);
    if (!status) copy(0x25C00000 + TEXTURES, buffer, size);
    uint32_t song_size = 0;
    if (!status) status = pack_load(pack, "FX_D", effect, sizeof effect, NULL);
    if (!status) status = pack_load(pack, "NOTE", song, sizeof song, &song_size);
    if (!status) status = pack_load(pack, "WAVE", buffer, sizeof buffer, &size);
    if (!status && size > EFFECT_RAM) status = PACK_SPACE;
    if (!status) music_start(&music, buffer, size, song, song_size, result.pal);
    if (!status) status = pack_load(pack, "FX_W", buffer, sizeof buffer, &size);
    if (!status) effects_start(&effects, buffer, size, effect, result.pal);
    return status;
}

static void sound(void)
{
    static int muted;
    if (muted != (stage.paused == 1)) music_mute(muted = !muted);
    if (muted) return;
    for (int i = 0; i < stage.world.asks; i++) effects_play(&effects, stage.world.asked[i]);
    music_update(&music);
    effects_update(&effects);
}

static void mirror(void)    /* for emulators that dump video memory only */
{
    for (unsigned i = 0; i < sizeof result / 2; i++)
        ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
}

/* For a photo: after a failed load, or with L, R and Start. Ends the game. */
static void report(void)
{
    const struct disc_fault *a = &disc_faults.first, *b = &disc_faults.last;
    music_mute(1);
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NONE);
    vdp2_vram_cycp_clear();
    *(volatile uint16_t *)0x25C00000 = 0x8000;          /* no sprites */
    VDP1REG(4) = 1;
    vdp2_scrn_back_color_set(BACK, RGB1555(1, 2, 4, 9));
    dbgio_init();
    dbgio_dev_default_init(DBGIO_DEV_VDP2_ASYNC);
    dbgio_dev_font_load();
    for (;;) {
        smpc_peripheral_process();
        dbgio_printf("\x1b[4;5HKC STAGE REPORT  %s\x1b[7;5HSTATUS %u  %s\x1b[10;5HPASSES %u  LATE %u\x1b[12;5HWORST %u US  UNPORTED %u"
            "\x1b[15;5HDISC FAULTS %u WAITS %u LATE %u\x1b[17;5HFIRST %u %04X %04X %u\x1b[19;5HLAST  %u %04X %04X %u\x1b[22;5HPAD 1 %02X  PAD 2 %02X ",
            result.pal ? "PAL" : "NTSC", (unsigned)result.status, result.status ? "THE STAGE DID NOT LOAD" : "OK", (unsigned)result.passes, (unsigned)result.late,
            (unsigned)result.worst_us, (unsigned)result.unported, (unsigned)disc_faults.faults, (unsigned)disc_faults.waits, (unsigned)disc_faults.late,
            a->step, a->answer, a->flags, (unsigned)a->fad, b->step, b->answer, b->flags, (unsigned)b->fad, pad(1), pad(2));
        dbgio_flush();
        mirror();
        vdp2_sync();
        vdp2_sync_wait();
    }
}

static int leaving(void)
{
    smpc_peripheral_digital_t d = {0};
    smpc_peripheral_digital_port(1, &d);
    return d.connected && d.pressed.button.l && d.pressed.button.r && d.pressed.button.start;
}

static int start(void)
{
    const uint16_t *p = (const uint16_t *)pose;
    if (!stage_start(&stage, ram, tables, (const struct script *)script, p[0], p[2])) return 0;
    foreground(1);
    return 1;
}

void user_init(void)
{
    smpc_peripheral_init();
    vdp_sync_vblank_out_set(sample, NULL);
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
    vdp2_vram_control_set(&(vdp2_vram_ctl_t){.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH});
    vdp2_tvmd_display_set();
}

void main(void)
{
    static struct pack pack;
    static uint32_t fad;
    uint32_t bytes;
    const struct test *log = NULL;
    result.magic = 0x4B435354;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.status = PACK_IO;
    disc_init();
    cpu_perf_init();
    music_init();
    if (!disc_find("STAGE.PAK", &fad, &bytes)) {
        result.status = pack_open(&pack, read_disc, &fad, bytes, directory);
        if (!result.status) result.status = load(&pack);
        if (!result.status && !pack_load(&pack, "TEST", test, sizeof test, NULL)) log = (const struct test *)test;
    }
    if (!result.status && !start()) result.status = 100;
    if (result.status) report();
    for (int by = 0; by < 32; by++) for (int bx = 0; bx < 32; bx++) block(1, bx, by);
    video();

    static struct piece now[PIECES], before[PIECES], coins[COINS];
    stage_sprites(&stage, now);
    stage_rings(&stage, coins);
    memcpy(before, now, sizeof now);
    show_sprites(coins, now);
    uint32_t passes = 0, digest = 0;
    for (;;) {
        cpu_perf_t perf;
        vdp2_tvmd_vblank_in_next_wait(1);
        cpu_perf_clear(&perf);
        cpu_perf_start(&perf);
        int over = log && passes == log->passes;
        if (passes && !(VDP1REG(0x10) & 3)) result.late++;                  /* the sprites were not finished */
        show_planes();
        if (!(*(volatile uint16_t *)VDP2(TVSTAT) & 8)) result.late++;       /* the video part left vertical blank */
        smpc_peripheral_process();
        uint8_t one = pad(1), two = pad(2);
        result.pads |= one << 8 | two;
        if (!log && leaving()) report();
        if (!over) {
            struct input in = {.pad = {log ? log->pad[passes] : one, log ? 0 : two}};
            if (!log && (uint16_t)(stage.world.body[0].x >> 16) >= END) start();
            stage_step(&stage, &in);
            memcpy(before, now, sizeof now);
            stage_sprites(&stage, now);
            stage_rings(&stage, coins);
            passes++;
            sound();
            if (log) {
                uint8_t d[STAGE_DIGEST];
                stage_digest(d, &stage);
                digest = pack_crc(digest, d, sizeof d);
            }
        }
        cpu_perf_stop(&perf);
        uint32_t us = cpu_perf_us_get(&perf);
        while (*(volatile uint16_t *)VDP2(TVSTAT) & 8) ;
        /* The original shows its big sprites a frame after the planes, and its rings with them. */
        cpu_perf_clear(&perf);
        cpu_perf_start(&perf);
        show_sprites(coins, log && passes == log->passes && log->prompt ? now : before);
        cpu_perf_stop(&perf);
        us += cpu_perf_us_get(&perf);
        if (us > result.worst_us) result.worst_us = us;
        result.passes = passes;
        result.digest = digest;
        result.unported = stage.world.unported;
        result.done = !log || over;
        mirror();
    }
}
