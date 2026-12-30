/* One captured stage frame drawn with two VDP2 cell screens and VDP1 sprites. tools/scene.py makes the data,
   compares the picture with the original and reads `result`. */
#include <janus.h>
#include <fs/cd/cdfs.h>
#include "../common/pack.h"

#define REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
enum { SLOT = 512*1024, TEXTURES = 0x8000, TRIES = 4 };     /* 1,024 commands before the textures */
#define CELLS VDP2_VRAM_ADDR(0, 0)
#define MAP(n) VDP2_VRAM_ADDR(2, 0x4000 * (n))
#define LINES(n) VDP2_VRAM_ADDR(3, 0x400 * (n))
#define BACK VDP2_VRAM_ADDR(3, 0x1FFFE)
struct result { uint32_t magic, pal, done, status, draw_us; } volatile result __attribute__((aligned(16)));
struct header { uint32_t commands, texture_bytes, y[2], back, unused[3]; };

static uint8_t slot[SLOT] __attribute__((aligned(16), section(".lwram.bss.slot")));
static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));

static int read_disc(void *context, uint32_t sector, uint32_t count, void *to)
{
    int status = cd_block_sectors_read(*(fad_t *)context + sector, to, count * PACK_SECTOR);
    cpu_cache_purge();
    return status;
}

static const uint8_t *copy(uint32_t to, const uint8_t *from, uint32_t bytes)
{
    for (uint32_t i = 0; i < bytes / 2; i++) ((volatile uint16_t *)to)[i] = ((const uint16_t *)from)[i];
    return from + bytes;
}

static void screen(int n, uint32_t y)
{
    const vdp2_scrn_t scroll = n ? VDP2_SCRN_NBG1 : VDP2_SCRN_NBG0;
    const vdp2_scrn_cell_format_t format = {
        .scroll_screen = scroll, .ccc = VDP2_SCRN_CCC_PALETTE_16, .char_size = VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size = 2,
        .plane_size = VDP2_SCRN_PLANE_SIZE_1X1, .cpd_base = CELLS, .palette_base = VDP2_CRAM_ADDR(0),
    };
    const vdp2_scrn_normal_map_t map = {.base_addr = {MAP(n), MAP(n), MAP(n), MAP(n)}};
    const vdp2_scrn_ls_format_t lines = {.scroll_screen = scroll, .table_base = LINES(n), .interval = 0, .type = VDP2_SCRN_LS_TYPE_HORZ};
    vdp2_scrn_cell_format_set(&format, &map);
    vdp2_scrn_ls_set(&lines);
    vdp2_scrn_scroll_x_set(scroll, 0);
    vdp2_scrn_scroll_y_set(scroll, FIX16(1) * y);
    vdp2_scrn_priority_set(scroll, 2);      /* the pattern's priority bit replaces bit 0: 2 or 3 */
    vdp2_scrn_sf_set(scroll, VDP2_SCRN_SF_MODE_1, VDP2_SCRN_SF_TYPE_CELL_PRIORITY, VDP2_SCRN_SF_CODE_A);
}

static uint32_t show(void)
{
    const struct header *h = (const struct header *)slot;
    const uint8_t *p = slot + sizeof *h;
    p = copy(VDP2_CRAM_ADDR(0), p, 1024);
    p = copy(CELLS, p, 0x10000);
    for (int n = 0; n < 2; n++) {
        p = copy(MAP(n), p, 0x4000);
        p = copy(LINES(n), p, 0x400);
        screen(n, h->y[n]);
    }
    vdp2_scrn_back_color_set(BACK, (rgb1555_t){.raw = h->back});
    /* Four of the eight timings of one bank at most: names in B0, cells in A0. */
    const vdp2_vram_cycp_t reads = {.pt = {{.raw = 0xFFFF45FF}, {.raw = 0xFFFFFFFF}, {.raw = 0x01FFFFFF}, {.raw = 0xFFFFFFFF}}};
    vdp2_vram_cycp_set(&reads);
    for (int i = 0; i < 4; i++) vdp2_sprite_priority_set(i, i + 1);
    vdp2_regs_get()->spctl = 0;             /* type 0: two priority bits, 11 colour bits */
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);
    vdp2_sync();
    vdp2_sync_wait();

    volatile uint16_t *c = (volatile uint16_t *)0x25C00000;
    static const uint16_t setup[2][16] = {{9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 319, 223}, {10}};
    for (int i = 0; i < 32; i++) c[i] = setup[i / 16][i % 16];
    uint32_t n = h->commands;
    for (uint32_t i = 0; i < n; i++, p += 32) {
        copy(0x25C00040 + 32 * i, p, 32);
        c[32 + 16 * i + 4] += TEXTURES / 8;
    }
    c[32 + 16 * n] = 0x8000;
    copy(0x25C00000 + TEXTURES, p, h->texture_bytes);

    /* Manual erase and change, so the finished picture stays on screen. */
    REG(0) = 0;
    REG(6) = 0;
    REG(8) = 0;
    REG(10) = 320 / 8 << 9 | 223;
    uint32_t worst = 0;
    for (int i = 0; i < TRIES; i++) {
        cpu_perf_t perf;
        REG(2) = 2;     /* erase the shown side */
        for (int k = 0; k < 2; k++) vdp2_tvmd_vblank_in_next_wait(1);
        REG(2) = 3;     /* and draw into it */
        for (int k = 0; k < 2; k++) vdp2_tvmd_vblank_in_next_wait(1);
        cpu_perf_clear(&perf);
        cpu_perf_start(&perf);
        REG(4) = 1;
        while (!(REG(0x10) & 2)) ;
        cpu_perf_stop(&perf);
        uint32_t us = cpu_perf_us_get(&perf);
        if (us > worst) worst = us;
    }
    REG(2) = 3;
    return worst;
}

void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
    vdp2_vram_control_set(&(vdp2_vram_ctl_t){.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH});
    vdp2_tvmd_display_set();
}

void main(void)
{
    static struct pack pack;
    static fad_t start;
    cdfs_path_entry_t file;
    result.magic = 0x4B435343;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.status = PACK_IO;
    cpu_perf_init();
    if (!cd_block_init() && !cdfs_path_find("/SCENE.PAK", &file)) {
        start = file.starting_fad;
        result.status = pack_open(&pack, read_disc, &start, file.size, directory);
        if (!result.status) result.status = pack_load(&pack, "SCEN", slot, sizeof slot, NULL);
    }
    if (!result.status) result.draw_us = show();
    result.done = 1;
    for (unsigned i = 0; i < sizeof result / 2; i++)
        ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
    for (;;) ;
}
