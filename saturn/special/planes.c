#include <janus.h>
#include <string.h>
#include "planes.h"

#define VDP2REG(a) (*(volatile uint16_t *)(0x25F80000 + (a)))
#define CELLS VDP2_VRAM_ADDR(0, 0)
#define MAP(n) VDP2_VRAM_ADDR(2, 0x4000 * (n))
#define COLUMNS VDP2_VRAM_ADDR(1, 0x1F800)
#define LINES VDP2_VRAM_ADDR(3, 0)
enum { B, A };                                      /* plane B is the first screen, which has the column scroll */

static const struct planes *p;
static uint32_t across, down;                       /* FFE204 and FFE208 */
static uint16_t line_wave, column_wave;             /* FFE20C and FFE20E */
static struct cycle { uint16_t sum; uint8_t at, left; } cycle[3];       /* FFE210 */
static uint16_t number, genesis[64];                /* FFFCE4 and FFD460 */
static struct { int16_t x, y, line[224], column[20]; uint16_t colour[64]; } next;

static uint16_t colour(uint32_t w)                  /* as in saturn/engine/picture.c */
{
    static const uint8_t level[] = {0, 6, 10, 14, 17, 21, 25, 29};
    return level[w >> 9 & 7] << 10 | level[w >> 5 & 7] << 5 | level[w >> 1 & 7];
}

static void colours(void)
{
    uint32_t bits = number;
    for (int i = 0; i < 3; i++) {
        struct cycle *c = &cycle[i];
        uint32_t step = bits & 0x60;
        bits >>= 4;
        c->sum = (c->sum + step) & 0xFFF;
        memcpy(genesis + 16 * i + 13, p->cycles + 0x60 * i + 6 * (c->sum >> 8), 6);
        if (--c->left) continue;
        const uint8_t *rows = p->cycles + (const uint16_t[]){0x120, 0x1E2, 0x2A4}[i], *row = rows + 16 * ++c->at;
        if (row[1] & 0x80) { c->at = 0; row = rows; }
        bits = row[1];                              /* the original loses the random bits here */
        c->left = row[1];
        memcpy(genesis + 16 * i + 1, row + 2, 14);
    }
    for (int i = 0; i < 64; i++) next.colour[i] = colour(genesis[i]);
}

/* As 927EE4: every part of every colour goes one step to black or white. */
static uint32_t fading;                             /* FFE21C: 0, 1 to black, 2 to white */
static void fade(void)
{
    uint32_t goal = fading == 2 ? 14 : 0;
    for (int i = 0; i < 64; i++) {
        uint32_t w = genesis[i], out = 0;
        for (int at = 0; at < 12; at += 4) {
            uint32_t v = w >> at & 15;
            out |= (v < goal ? v + 1 : v > goal ? v - 1 : v) << at;
        }
        genesis[i] = out;
        next.colour[i] = colour(out);
    }
}
void planes_fade(int white) { fading = 1 + white; }

/* As 927A46 and 927AC8 */
static void step(void)
{
    next.x = -p->sine[across >> 16 & 0x1FE];
    next.y = p->sine[down >> 16 & 0x1FE];
    for (int y = 0; y < 224; y++) next.line[y] = -(p->sine[line_wave + 4 * y & 0x1FE] >> 3);
    for (int x = 0; x < 20; x++) next.column[x] = p->sine[column_wave + 16 * x & 0x1FE] >> 4;
    across += 0x8000;
    down += 0x8000;
    line_wave += 8;
    column_wave += 8;
    if (fading) fade(); else colours();
}

void planes_show(void)
{
    VDP2REG(0x80) = next.x & 0x7FF;
    VDP2REG(0x84) = next.y & 0x7FF;
    for (int y = 0; y < 224; y++) ((volatile uint16_t *)LINES)[2 * y] = next.line[y] & 0x7FF;
    for (int x = 0; x < 20; x++) ((volatile uint16_t *)COLUMNS)[4 * x] = ((volatile uint16_t *)COLUMNS)[4 * x + 2] = next.column[x] & 0x7FF;
    for (int i = 0; i < 64; i++) ((volatile uint16_t *)VDP2_CRAM_ADDR(0))[i] = next.colour[i];
    *(volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1FFFE) = 0x8000 | next.colour[48];    /* behind everything, register 7 at 885A8A */
    step();
}

static uint16_t chance(void) { return number = -(5 * number + 1); }        /* 8905FA */

static void screen(vdp2_scrn_t scroll, int plane)
{
    const vdp2_scrn_cell_format_t format = {
        .scroll_screen = scroll, .ccc = VDP2_SCRN_CCC_PALETTE_16, .char_size = VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size = 2,
        .plane_size = VDP2_SCRN_PLANE_SIZE_1X1, .cpd_base = CELLS, .palette_base = VDP2_CRAM_ADDR(0),
    };
    const vdp2_scrn_normal_map_t map = {.base_addr = {MAP(plane), MAP(plane), MAP(plane), MAP(plane)}};
    vdp2_scrn_cell_format_set(&format, &map);
    vdp2_scrn_scroll_x_set(scroll, 0);
    vdp2_scrn_scroll_y_set(scroll, 0);
}

void planes_start(const struct planes *from)
{
    p = from;
    memcpy((void *)CELLS, p->cells, sizeof p->cells);
    memcpy((void *)MAP(B), p->map[1], sizeof p->map[1]);
    memcpy((void *)MAP(A), p->map[0], sizeof p->map[0]);
    memset((void *)LINES, 0, 0x400);
    memset((void *)COLUMNS, 0, 0x100);
    screen(VDP2_SCRN_NBG0, B);
    screen(VDP2_SCRN_NBG1, A);
    vdp2_scrn_ls_set(&(vdp2_scrn_ls_format_t){.scroll_screen = VDP2_SCRN_NBG0, .table_base = LINES, .interval = 0, .type = VDP2_SCRN_LS_TYPE_HORZ});
    vdp2_scrn_vcs_set(&(vdp2_scrn_vcs_format_t){.scroll_screen = VDP2_SCRN_NBG0, .table_base = COLUMNS});
    vdp2_scrn_priority_set(VDP2_SCRN_NBG0, 1);
    vdp2_scrn_priority_set(VDP2_SCRN_NBG1, 2);
    /* A0 has the cells, A1 the columns, B0 the names. */
    vdp2_vram_cycp_set(&(vdp2_vram_cycp_t){.pt = {{.raw = 0xFFFF45FF}, {.raw = 0xCFFFFFFF}, {.raw = 0x01FFFFFF}, {.raw = 0xFFFFFFFF}}});
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1);
}

void planes_reset(void)
{
    memcpy(genesis, p->colours, sizeof genesis);
    fading = 0;
    across = 0x800000;
    down = 0;
    line_wave = column_wave = 0;
    /* shortcut: always the same chance. Needs the game's own number when the two programs meet. */
    number = 0;
    cycle[0] = (struct cycle){chance(), 0xFF, 1};
    cycle[1] = (struct cycle){chance(), 0, 1};
    cycle[2] = (struct cycle){chance(), 6, 1};
    step();
}
