#include <janus.h>
#include <string.h>
#include "picture.h"
#include "game.h"
#include "layer.h"

#define VDP1REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
#define VDP2REG(a) (*(volatile uint16_t *)(0x25F80000 + (a)))
#define CELLS ((volatile uint16_t *)0x25E00000)             /* bank A0: the game's video memory as it is */
#define MAP(n) VDP2_VRAM_ADDR(2, 0x4000 * (n))
#define LINES(n) VDP2_VRAM_ADDR(3, 0x400 * (n))
#define BACK VDP2_VRAM_ADDR(3, 0x1FFFE)
#define SKY VDP2_VRAM_ADDR(3, 0x1FC00)                      /* or a colour for each line */
#define COLOURS ((volatile uint16_t *)0x25F00000)
/* VDP1 memory: commands, the game's cells again, then 32X art. A Genesis sprite column is 8 dots wide in memory, as a texture is. */
#define COMMANDS ((volatile uint16_t *)0x25C00000)
enum { HALF = 0x4000, TILES = 2 * HALF, TILE_BYTES = 0x10000, SLOTS = TILES + TILE_BYTES, SLOT = 3328, SMALL = 24, BIG_SLOT = 20736, BIG = 5, HUGE_SLOT = 23808,      /* the last big one */
       ART = SLOTS + SLOT * SMALL + BIG_SLOT * (BIG - 1) + HUGE_SLOT, LIST = 512 };    /* two command lists, one is drawn while the other is built */

/* Pictures that are loaded one by one, unpacked. shortcut: 433 KB for the largest pair of characters, pack them as the original does when
   low work RAM gets short */
static const u8 *pictures;
u32 picture_loads, picture_unknown, picture_no_art, picture_wanted;      /* the last picture that is not in the list, or FF and a command that is not known, 1 and a picture without a free place, 2 and the size of a turned one */
static struct { const struct art *art; u32 used; } slot[SMALL + BIG];
static const struct layout *layout;
static const struct art *art;
static u16 scroll[64], list[2][LIST], shown[256];
static struct { const struct art *art; int x, y, flags, gone; } kept;           /* a picture that loses its lowest line in each pass */
static u16 sky[64];                 /* pairs: how many lines, two colours that take turns. 0 lines end it */
static int filling, length[2], building = 1;
static volatile uint16_t *command, *limit;
static u32 lists = 2;               /* counts lists. shortcut: the original counts fields of the 32X, so the blinking may start at another moment */

static u32 sprites_at = 0xF000;     /* the table of sprites in the game's video memory */
static u32 map_bytes = 0x1000;      /* of a map: 64 by 32 cells, or 64 by 64 on the title */
static u16 plane[2], lines_at, line_mask;     /* where the two maps are, and the lines that have their own scroll value. The game changes both in play */

static int mars_first = -1;         /* the 32X's priority bit as the game last set it: the title's menu turns it over. -1: not yet, then as in the layout */
static int invert(void) { return mars_first < 0 ? layout->invert : mars_first; }

static inline void pattern(int which, u32 cell, u32 n)
{
    volatile uint16_t *p = (volatile uint16_t *)MAP(which) + 2 * cell;
    p[0] = (n >> 12 & 1) << 15 | (n >> 11 & 1) << 14 | (n >> 15) << 13 | (n >> 13 & 3);
    p[1] = n & 0x7FF;
    if (map_bytes == 0x1000) { p[4096] = p[0]; p[4097] = p[1]; }            /* the page has 64 by 64 cells, so twice */
}

static void line(u32 word, u32 value)      /* a word of the game's scroll table: plane A and B in turn, the Saturn counts the other way */
{
    volatile uint16_t *p = (volatile uint16_t *)LINES(word & 1);
    u32 y = word >> 1, step = 256 - line_mask;     /* one entry for each line, 8 lines or the whole picture */
    if (y & ~line_mask) return;
    for (u32 end = y + step; y < end; y++) p[2 * y] = -value & 0x1FF;
}

static u16 colour(u32 w)        /* the host emulator's five-bit value of each step */
{
    static const u8 level[] = {0, 6, 10, 14, 17, 21, 25, 29};
    return level[w >> 9 & 7] << 10 | level[w >> 5 & 7] << 5 | level[w >> 1 & 7];
}

void video_put(int kind, u32 at, u32 value)
{
    if (kind == VIDEO_COLOURS) COLOURS[at >> 1] = colour(value);
    else if (kind == VIDEO_SCROLL) scroll[at >> 1] = value;
    else {
        CELLS[at >> 1] = value;
        if (at - plane[1] < map_bytes) {
            pattern(1, (at - plane[1]) >> 1, value);
            if (plane[0] == plane[1]) pattern(0, (at - plane[0]) >> 1, value);
            return;
        }
        if (at - plane[0] < map_bytes) { pattern(0, (at - plane[0]) >> 1, value); return; }
        COMMANDS[(TILES + at) >> 1] = value;
        if (at - lines_at < 896) line((at - lines_at) >> 1, value);
    }
}

static void remap(int n) { for (u32 i = 0; i < map_bytes / 2; i++) pattern(n, i, CELLS[(plane[n] >> 1) + i]); }

void video_mode(u32 reg, u32 v)
{
    static const u8 masks[] = {0, 0, 0xF8, 0xFF};
    if (reg == 2 || reg == 4) {
        int n = reg == 4;
        u32 to = n ? (v & 7) << 13 : (v & 0x38) << 10;
        if (to == plane[n]) return;
        plane[n] = to;
        remap(n);
    } else if (reg == 16 && map_bytes != (v & 0x10 ? 0x2000 : 0x1000)) {
        map_bytes = v & 0x10 ? 0x2000 : 0x1000;
        remap(0);
        remap(1);
    } else if (reg == 13 && lines_at != (u16)((v & 0x3F) << 10)) {
        lines_at = (v & 0x3F) << 10;
        for (u32 i = 0; i < 448; i++) line(i, CELLS[(lines_at >> 1) + i]);
    } else if (reg == 5) sprites_at = (v & 0x7E) << 9;
    else if (reg == 32) mars_first = v >> 7 & 1;
    else if (reg == 11 && masks[v & 3] != line_mask) {
        line_mask = masks[v & 3];
        for (u32 i = 0; i < 448; i++) line(i, CELLS[(lines_at >> 1) + i]);
    }
}

void video_copy(u32 at, const u8 *from, u32 words)
{
    const uint16_t *p = (const uint16_t *)from, *end = p + words;
    if (plane[0] != plane[1]) for (int n = 0; n < 2; n++) {           /* a row of a map */
        u32 cell = at - plane[n];
        if (cell + 2 * words > map_bytes || cell >= map_bytes) continue;
        volatile uint16_t *to = CELLS + (at >> 1);
        for (cell >>= 1; p < end; cell++) { u32 v = *p++; *to++ = v; pattern(n, cell, v); }
        return;
    }
    if (at + 2 * words > plane[0] && at < lines_at) {          /* may touch a map */
        for (; p < end; at += 2) video_put(VIDEO_TILES, at, *p++);
        return;
    }
    if (at == lines_at && words <= 448 && line_mask == 255) {     /* each pass: the short way */
        volatile uint16_t *to = CELLS + (at >> 1), *a = (volatile uint16_t *)LINES(0), *b = (volatile uint16_t *)LINES(1);
        for (; p < end; p += 2, to += 2, a += 2, b += 2) {
            u32 v = p[0], w = p[1];
            to[0] = v; to[1] = w; *a = -v & 0x1FF; *b = -w & 0x1FF;
        }
        return;
    }
    if (at + 2 * words > lines_at && at < lines_at + 896) {
        for (; p < end; at += 2) video_put(VIDEO_TILES, at, *p++);
        return;
    }
    volatile uint16_t *to = CELLS + (at >> 1), *also = COMMANDS + ((TILES + at) >> 1);
    while (p < end) { uint16_t v = *p++; *to++ = v; *also++ = v; }
}

static void screen(int n)
{
    const vdp2_scrn_t which = n ? VDP2_SCRN_NBG1 : VDP2_SCRN_NBG0;
    const vdp2_scrn_cell_format_t format = {
        .scroll_screen = which, .ccc = VDP2_SCRN_CCC_PALETTE_16, .char_size = VDP2_SCRN_CHAR_SIZE_1X1, .pnd_size = 2,
        .plane_size = VDP2_SCRN_PLANE_SIZE_1X1, .cpd_base = VDP2_VRAM_ADDR(0, 0), .palette_base = VDP2_CRAM_ADDR(0),
    };
    const vdp2_scrn_normal_map_t map = {.base_addr = {MAP(n), MAP(n), MAP(n), MAP(n)}};
    vdp2_scrn_cell_format_set(&format, &map);
    vdp2_scrn_ls_set(&(vdp2_scrn_ls_format_t){.scroll_screen = which, .table_base = LINES(n), .interval = 0, .type = VDP2_SCRN_LS_TYPE_HORZ});
    vdp2_scrn_priority_set(which, 2);       /* the pattern's priority bit replaces bit 0: 2 or 3 */
    vdp2_scrn_sf_set(which, VDP2_SCRN_SF_MODE_1, VDP2_SCRN_SF_TYPE_CELL_PRIORITY, VDP2_SCRN_SF_CODE_A);
}

static void shapes_start(void);

void picture_recast(void)
{
    kept.art = 0;
    for (int i = 0; i < SMALL + BIG; i++) slot[i].art = 0;
}

void picture_show(int on)
{
    *(volatile uint16_t *)0x25F80020 = on ? 7 : 0;      /* the three planes */
    if (!on) COMMANDS[0x40 >> 1] = COMMANDS[(0x40 + HALF) >> 1] = 0x8000;
}

void picture_art(const struct layout *l, const struct art *a, const u8 *stay, u32 bytes)
{
    layout = l;
    art = a;
    shapes_start();
    sky[0] = 0;
    picture_recast();
    for (u32 i = 0; i < bytes / 2; i++) COMMANDS[(ART >> 1) + i] = ((const uint16_t *)stay)[i];
}

void picture_start(const struct layout *l, const struct art *a, const u8 *stay, u32 bytes, const u8 *loaded)
{
    plane[0] = l->plane[0]; plane[1] = l->plane[1]; lines_at = l->lines; line_mask = l->line_mask;
    picture_art(l, a, stay, bytes);
    pictures = loaded;
    screen(0);
    screen(1);
    layer_start();
    /* Names in B0, cells in A0, as measured in saturn/scene. The layer has both in A1. */
    const vdp2_vram_cycp_t reads = {.pt = {{.raw = 0xFFFF45FF}, {.raw = 0x2FFF66FF}, {.raw = 0x01FFFFFF}, {.raw = 0xFFFFFFFF}}};
    vdp2_vram_cycp_set(&reads);
    for (int i = 0; i < 4; i++) vdp2_sprite_priority_set(i, i < 3 ? i + 1 : 6);     /* 6: drawn after the round opening, which is 5 */
    vdp2_regs_get()->spctl = 0;             /* type 0: two priority bits, 11 colour bits */
    vdp2_scrn_display_set(VDP2_SCRN_DISPTP_NBG0 | VDP2_SCRN_DISPTP_NBG1 | VDP2_SCRN_DISPTP_NBG2);
    vdp2_sync();
    vdp2_sync_wait();
    for (int a = 0; a <= 10; a += 2) VDP1REG(a) = 0;        /* swap and erase every field, each list is started by hand */
    VDP1REG(10) = 320 / 8 << 9 | 223;
    static const uint16_t setup[2][16] = {{9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 319, 223}, {0x100A, 0x40 >> 3}};      /* then jump to a list */
    for (int i = 0; i < 32; i++) COMMANDS[i] = setup[i / 16][i % 16];
    COMMANDS[0x40 >> 1] = 0x8000;
    for (int i = 0; i < 256; i++) COLOURS[256 + i] = shown[i] = 0;
    VDP1REG(4) = 2;                         /* draw from the top after each swap */
}

void picture_list(u32 a, u32 v)
{
    if (a == 0xa15110) length[filling ^= 1] = 0;
    else if (length[filling] < LIST) list[filling][length[filling]++] = v;
}

/* What lies behind everything, as at SDRAM 0x60030A4. shortcut: the mean of the two colours that the original gives to every other dot */
static void back(const uint16_t *mars)
{
    u32 at = sky[0] ? SKY : BACK;
    if (sky[0]) {
        volatile uint16_t *to = (volatile uint16_t *)SKY, *end = to + 224;
        for (const u16 *s = sky; *s; s += 2) {
            u32 a = mars[s[1] >> 8], b = mars[s[1] & 255], c = ((a & 0x7BDE) >> 1) + ((b & 0x7BDE) >> 1) + (a & b & 0x421);
            for (int n = *s; n && to < end; n--) *to++ = c;
        }
    }
    VDP2REG(0xAC) = (sky[0] != 0) << 15 | (at >> 17 & 7);
    VDP2REG(0xAE) = at >> 1;
}

void picture_planes(void)
{
    layer_show();
    VDP2REG(0x70) = VDP2REG(0x80) = 0;
    VDP2REG(0x74) = scroll[0] & (map_bytes / 16 - 1);
    VDP2REG(0x84) = scroll[1] & (map_bytes / 16 - 1);
    const uint16_t *mars = (const uint16_t *)game_colours;
    if (shown[0] != mars[0]) *(volatile uint16_t *)BACK = mars[0] & 0x7FFF;     /* an empty Genesis dot shows this, not the backdrop of the Genesis */
    back(mars);
    for (int i = 0; i < 256; i++) if (shown[i] != mars[i]) COLOURS[256 + i] = (shown[i] = mars[i]) & 0x7FFF;
}

/* The place of a picture in VDP1 memory. A slot is free again two lists after its last use: the one before is still being drawn. */
static u32 slot_at(int i) { return SLOTS + (i < SMALL ? SLOT * i : SLOT * SMALL + BIG_SLOT * (i - SMALL)); }
static u32 place(const struct art *a)
{
    if (!(a->kind & LOADED)) return ART + a->texture;
    u32 bytes = (a->size >> 8) * 8 * (a->size & 255), big = bytes > SLOT;
    int first = bytes > BIG_SLOT ? SMALL + BIG - 1 : big ? SMALL : 0, oldest = first;
    for (int i = first; i < (big ? SMALL + BIG : SMALL); i++) {
        if (slot[i].art == a) { slot[i].used = lists; return slot_at(i); }
        if (slot[i].used < slot[oldest].used && (i < SMALL + BIG - 1 || slot[oldest].used + 2 > lists)) oldest = i;     /* the last is kept for the largest */
    }
    u32 at = slot_at(oldest);
    if (bytes > HUGE_SLOT || slot[oldest].used + 2 > lists) { picture_no_art++; picture_wanted = 0x10000 | a->group << 8 | a->number; return 0; }
    const uint32_t *from = (const uint32_t *)(pictures + a->texture);
    volatile uint32_t *to = (volatile uint32_t *)(COMMANDS + (at >> 1));
    for (u32 n = bytes >> 2; n; n--) *to++ = *from++;       /* textures are 8 dots wide at least */
    slot[oldest].art = a;
    slot[oldest].used = lists;
    picture_loads++;
    return at;
}

static int level;       /* of what is drawn before the planes: 2, and 3 after the round opening in the list, which it does not cover */

static void put(u16 control, u16 mode, u16 color, u32 texture, u16 size, int x, int y, int x2, int y2)
{
    if (command >= limit) return;
    volatile uint16_t *c = command;
    c[0] = control; c[2] = mode; c[3] = color; c[4] = texture >> 3; c[5] = size; c[6] = x; c[7] = y;
    if (control & 1) { c[8] = c[9] = 0; c[10] = x2; c[11] = y2; }
    command += 16;
}

static void genesis(void)
{
    struct { u16 y, size, tile, x; } s[80];
    int n = 0;
    const volatile uint16_t *table = sprites_at == 0xF000 ? (const uint16_t *)(game_ram + 0xca9e) : CELLS + (sprites_at >> 1);      /* in an act what the next pass sends to video memory. Title and menus have another place and way */
    u32 k = 0;
    do {
        const volatile uint16_t *p = table + 4 * k;
        s[n].y = p[0]; s[n].size = p[1]; s[n].tile = p[2]; s[n].x = p[3];
        k = s[n].size & 127;
    } while (++n < 80 && k && k < 80);
    while (n--) {                           /* the first is on top */
        int x = (s[n].x & 0x1FF) - 128, y = (s[n].y & 0x3FF) - 128, w = (s[n].size >> 10 & 3) + 1, h = (s[n].size >> 8 & 3) + 1;
        u32 tile = s[n].tile, at = TILES + (tile & 0x7FF) * 32;
        if (x <= -32 || x >= 320 || y <= -32 || y >= 224) continue;
        for (int i = 0; i < w; i++, at += 32 * h)
            put((tile >> 11 & 3) << 4, 0x80, (tile >> 15 ? 2 : 1) << 14 | (tile >> 13 & 3) << 4, at, 1 << 8 | 8 * h,
                x + 8 * (tile & 0x800 ? w - 1 - i : i), y, 0, 0);
    }
}

static const struct art *find(u32 key)
{
    int low = 0, high = layout->count;
    while (low < high) {
        int i = (low + high) >> 1;
        u32 k = art[i].group << 8 | art[i].number;
        if (k == key) return art + i;
        if (k < key) low = i + 1; else high = i;
    }
    if (layout->count) picture_wanted = key;
    picture_no_art += layout->count != 0;                   /* none are expected while a stage loads */
    return 0;
}

static struct picture whole(const struct art *a)
{
    if (!a) return (struct picture){0};
    return (struct picture){a->kind & LOADED ? pictures + a->texture : (volatile u8 *)COMMANDS + ART + a->texture, a->x, a->y, a->width, (a->size >> 8) * 8, a->size & 255};
}

/* The end of a list, as at SDRAM 0x60009EA. */
static void crumble(void)
{
    const struct art *a = kept.art;
    if (!a) return;
    struct picture p = whole(a);
    int up = kept.flags & 2;
    layer_scatter(&p, up ? kept.gone : p.high - 1 - kept.gone, 1, kept.x, kept.y, kept.flags, 1);
    int left = p.high - ++kept.gone;
    u32 at = left ? place(a) : 0;
    if (at) put((kept.flags & 3) << 4, kept.flags & 4 ? 0x98 : 0xA0, level << 14 | 0x100 | (kept.flags & 4) << 5, at + (up ? kept.gone * p.wide : 0),
        (a->size & 0xFF00) | left, kept.x + (kept.flags & 1 ? -p.x - p.wide : p.x), kept.y + (up ? -p.y - p.high : p.y), 0, 0);
    if (!left) kept.art = 0;
}

static void sprite(int front, u32 group, u32 number, u32 flags, int left, int top, int sx, int sy)
{
    const struct art *a = find(group << 8 | number);
    int half = flags >> 2 & 1;
    if (a && a->kind & CUT) sprite(front, group, number + 128, flags, left, top, sx, sy);
    if (!a || (!(a->kind & (half ? FRONT_HALF : FRONT)) ^ invert() ^ layout->invert) == front) return;
    int high = a->size & 255, wide = (a->size >> 8) * 8;
    int x = flags & 1 ? -a->x - a->width : a->x, y = flags & 2 ? -a->y - high : a->y;
    int dw = a->width, dh = high, full = wide;
    if (sx != 256 || sy != 256) {
        if (!sx || !sy) return;
        x = (x * 256 - (x < 0 ? sx - 1 : 0)) / sx;      /* rounds down */
        y = (y * 256 - (y < 0 ? sy - 1 : 0)) / sy;
        dw = dw * 256 / sx; dh = dh * 256 / sy; full = wide * dw / a->width;
    }
    x += left; y += top;
    if (x >= 320 || y >= 224 || x + dw <= 0 || y + dh <= 0) return;
    if (flags & 1) x -= full - dw;                      /* the padding is on the right */
    if (x < -1024 || y < -1024 || x + full > 1024 || y + dh > 1024) return;        /* more than VDP1 can place. The title keeps pictures at 256 times their size until it needs them */
    u32 at = place(a);
    if (!at) return;
    put((dw != a->width || dh != high) | (flags & 3) << 4, half ? 0x98 : 0xA0, (front ? level : 0) << 14 | 0x100 | half << 7,     /* half: 7 bits of the dot and one of the command */
         at, a->size, x, y, x + full - 1, y + dh - 1);
}

/* A line of the score display, as at SDRAM 0x60004FA: items of x, y and either a picture of group 19 or a number. */
static void display(int front, int left, int y, const signed char *items, const int *value)
{
    static const int unit[] = {1, 10, 100, 1000, 10000, 100000, 1000000, 10000000};
    for (int n = *items++; n--; items += 3) {
        int what = (u8)items[2], x = left + items[0], top = y + items[1];
        if (what < 128) { sprite(front, 19, what, 0, x, top, 256, 256); continue; }
        int digits = what & 7 ? what & 7 : 8, v = *value++, red = what & 32, first = !(what & 16);     /* style 16 leaves out leading zeros */
        if (v < 0) { sprite(front, 19, red ? 62 : 57, 0, x, top, 256, 256); v = -v; x += 8; digits--; }
        for (; digits--; x += 8) {
            int d = v / unit[digits] % 10;
            if (first |= d || !digits) sprite(front, 19, (red ? 47 : 15) + d, 0, x, top, 256, 256);
        }
    }
}

static void score(int front, const u8 *p)
{
    static const signed char points[] = {2, 0, 0, 0x25, 24, 0, -104}, minus[] = {2, 0, 0, 0x3a, 24, 0, -72},
        clock[] = {6, 0, 0, 3, 40, -4, 0x19, 64, -4, 0x1a, 32, 0, -127, 48, 0, -126, 72, 0, -126},
        rings[] = {2, 0, 0, 1, 32, 0, -108}, none[] = {2, 0, 0, 2, 32, 0, -76};
    const int16_t *w = (const int16_t *)p + 1;
    int total = w[0] * 65536 + (u16)w[1];
    display(front, 32, 16, total < 0 ? minus : points, &total);
    w += 2;
    if (!p[1]) {
        u32 t = (u16)*w++;
        u32 rest = t & 63;                                  /* the original's table is not quite even */
        const int part[] = {t >> 12, t >> 6 & 63, rest * 5 / 3 + (rest == 13 || rest == 27 || rest == 46 || rest == 59)};
        display(front, 32, 32, clock, part);
    }
    const int count = *w;
    display(front, 32, p[1] ? 32 : 48, count <= 0 && lists & 32 ? none : rings, &count);
}

/* Small pictures along the lower edge, as at SDRAM 0x600356A: three for each player, then six from the right. */
static void icons(int front, const u8 *p)
{
    static const int16_t place[2][3] = {{56, 40, 24}, {264, 280, 296}};
    static const u8 more[] = {19, 8, 11, 7, 10, 20};
    for (int i = 0; i < 2; i++) {
        if (p[i] & 1) sprite(front, 18, 9, 0, place[i][0], 208, 256, 256);
        if (p[i] >> 1 & 7) sprite(front, 18, 20 + (p[i] >> 1 & 7), 0, place[i][1], 208, 256, 256);
        if (p[i] >> 4 & 3) sprite(front, 18, 13 + (p[i] >> 4 & 3), 0, place[i][2], 208, 256, 256);
    }
    for (int i = 0; i < 6; i++) if (p[2] >> i & 1) sprite(front, 18, more[i], 0, 216 - 16 * i, 208, 256, 256);
}

static int sine(int angle)          /* 256 steps, 256 is one */
{
    static const u16 quarter[65] = {0, 6, 12, 18, 25, 31, 37, 43, 49, 56, 62, 68, 74, 80, 86, 92, 97, 103, 109, 115, 120, 126,
        131, 136, 142, 147, 152, 157, 162, 167, 171, 176, 181, 185, 189, 193, 197, 201, 205, 209, 212, 216, 219, 222,
        225, 228, 231, 234, 236, 238, 241, 243, 244, 246, 248, 249, 251, 252, 253, 254, 254, 255, 255, 255, 256};
    int a = angle & 127, v = quarter[a > 64 ? 128 - a : a];
    return angle & 128 ? -v : v;
}

/* A block of the bonus stage, as at SDRAM 0x6000CD0: the two sides that the eye in the middle sees, then its front.
   shortcut: corners far outside are moved to the edge of what VDP1 takes, which bends a side that is that near */
static void block(int front, const u8 *p)
{
    const int16_t *w = (const int16_t *)p + 2;
    if (w[2] <= 0 || w[2] + w[3] <= 0) return;
    const int scale[2] = {(1 << 24) / w[2], (1 << 24) / (w[2] + w[3])};
    for (int side = 0; side < 2; side++) {                  /* left or right, then top or bottom */
        int at = w[side] - 16, along = w[!side] - 16, k = p[side ? 12 : 14];
        if (at <= 0) { at += 31; k = p[side ? 13 : 15]; if (at > 0) continue; }
        if ((((const u16 *)game_colours)[k] >> 15 ^ invert()) != front || command >= limit) continue;
        int16_t to[4][2];
        for (int i = 0; i < 4; i++) {
            int s = scale[i >> 1], v[2];
            v[side] = s * at; v[!side] = s * along + (i == 1 || i == 2 ? 31 * s : 0);
            for (int j = 0; j < 2; j++) { int c = (v[j] >> 16) + (j ? 112 : 160); to[i][j] = c < -1000 ? -1000 : c > 1000 ? 1000 : c; }
        }
        command[0] = 4; command[2] = 0xC0; command[3] = (front ? level : 0) << 14 | 0x100 | k;
        for (int i = 0; i < 8; i++) command[6 + i] = to[i >> 1][i & 1];
        command += 16;
    }
    sprite(front, p[1], p[2], p[3], (scale[0] * w[0] >> 16) + 160, (scale[0] * w[1] >> 16) + 112, w[2], w[2]);
}

/* Flat shapes for command 12: the number of corners, then x, y and z of each. Title cards use the first twelve, command 11 brings others. */
static int16_t shapes[16][1 + 3 * 10];
static void shapes_start(void)
{
    static const signed char plates[12][4] = {          /* left, top, right, bottom */
        {-19, -20, 19, 20}, {-21, -20, -19, 20}, {19, -20, 21, 20}, {-39, -15, 39, 15}, {-41, -15, -39, 15}, {-41, 15, 39, 17},
        {-60, -8, 60, 8}, {-60, -10, 60, -8}, {-24, -25, 114, 25}, {-24, 25, 24, 101}, {-24, -27, 24, 27}, {-24, 27, 24, 29}};
    memset(shapes, 0, sizeof shapes);
    for (int n = 0; n < 12; n++) {
        shapes[n][0] = 4;
        for (int i = 0; i < 4; i++) { shapes[n][1 + 3 * i] = plates[n][(i + 1) & 2]; shapes[n][2 + 3 * i] = plates[n][1 + (i & 2)]; }
    }
}

/* One of them turned in space, as at SDRAM 0x60042A0. shortcut: not cut off in front of the eye, no card needs it */
static void turned(int front, const u8 *p)
{
    const int16_t *w = (const int16_t *)p, *corner = shapes[p[4] & 15];
    int count = *corner++;
    if (p[4] > 15 || count < 3) { picture_unknown++; picture_wanted = 0xFF00 | p[0]; return; }
    if ((((const u16 *)game_colours)[p[2]] >> 15 ^ invert()) != front) return;
    int sa = sine(p[5]), ca = sine(p[5] + 64), sb = sine(p[6]), cb = sine(p[6] + 64), sg = sine(p[7]), cg = sine(p[7] + 64);
    int plus = p[6] + p[5], minus = p[6] - p[5], ss = (sine(minus + 64) - sine(plus + 64)) >> 1, sc = (sine(plus) - sine(minus)) >> 1;
    const int m[3][3] = {{(cb * cg - ss * sg) >> 8, -ca * sg >> 8, (sb * cg + sc * sg) >> 8}, {(cb * sg + ss * cg) >> 8, ca * cg >> 8, (sb * sg - sc * cg) >> 8},
        {-(sine(plus) + sine(minus)) >> 1, sa, (sine(plus + 64) + sine(minus + 64)) >> 1}};
    int16_t at[10][2];
    for (int i = 0; i < count; i++, corner += 3) {
        int x = corner[0], y = corner[1], d = corner[2], z = ((m[2][0] * x + m[2][1] * y + m[2][2] * d) >> 8) + w[6];
        if (z < 4) return;
        at[i][0] = ((((m[0][0] * x + m[0][1] * y + m[0][2] * d) >> 8) + w[4]) * (65536 / z) >> 8) + 160;
        at[i][1] = ((((m[1][0] * x + m[1][1] * y + m[1][2] * d) >> 8) + w[5]) * (65536 / z) >> 8) + 112;
    }
    for (int first = 0; first < (count > 4 ? count - 2 : 1) && command < limit; first++, command += 16) {     /* more than four: triangles that share the last corner */
        command[0] = 4; command[2] = 0xC0; command[3] = (front ? level : 0) << 14 | 0x100 | p[2];
        for (int i = 0; i < 4; i++) {
            const int16_t *from = at[count > 4 ? (i < 2 ? first + i : count - 1) : i < count ? i : count - 1];
            command[6 + 2 * i] = from[0]; command[7 + 2 * i] = from[1];
        }
    }
}

/* Where each dot of a picture ends up when a wave stretches it, as at SDRAM 0x60025F2. w: shrink factor, first and last phase, height of the wave. */
static int wave(const int16_t *w, int from, int count, int16_t *to)
{
    int full = count * 256 / w[0], step = (w[2] - w[1]) * 256 / count, phase = w[1] * 256 + 127, sum = 0, at = 0x7F00;
    for (int i = 0; i < count; i++, phase += step) sum += to[i] = 256 + (sine((phase >> 8) + 64) * w[3] >> 8);
    if (sum <= 0) return 0;
    int scale = (full << 16) / sum, left = from * 256 / w[0];
    for (int i = 0; i < count; i++) { at += to[i] * scale; to[i] = left + (at >> 16); }     /* where the dot ends */
    return left;
}

/* A title card's name: every line is stretched here, once, and then drawn as high as the wave makes it.
   shortcut: no mirrored or half-bright ones, no card has them */
static void waved(int front, const u8 *p)
{
    static int16_t right[320], under[256];
    static u32 line[320 / 4];
    const int16_t *w = (const int16_t *)p + 2;
    const struct art *a = find(p[1] << 8 | p[2]);
    if (!a || (!(a->kind & FRONT) ^ invert() ^ layout->invert) == front) return;
    struct picture q = whole(a);
    if (q.width > 320 || w[2] <= 0 || w[6] <= 0) return;
    int x0 = w[0] + wave(w + 2, q.x, q.width, right), y0 = w[1] + wave(w + 6, q.y, q.high, under);
    int first = x0 < 0 ? 0 : x0, wide = (w[0] + right[q.width - 1] < 320 ? w[0] + right[q.width - 1] : 320) - first;
    wide = wide + 7 & ~7;
    if (first + wide > 320) first = 320 - wide;
    int oldest = SMALL;
    for (int i = SMALL; i < SMALL + BIG; i++) if (slot[i].used < slot[oldest].used && (i < SMALL + BIG - 1 || slot[oldest].used + 2 > lists)) oldest = i;
    if (wide <= 0 || wide * q.high > BIG_SLOT || slot[oldest].used + 2 > lists) { picture_no_art++; picture_wanted = 0x20000 | wide * q.high >> 4; return; }
    slot[oldest].art = 0;
    slot[oldest].used = lists;
    u32 at = slot_at(oldest);
    for (int y = 0; y < q.high; y++, at += wide) {
        int top = y ? w[1] + under[y - 1] : y0, high = w[1] + under[y] - top;
        if (high <= 0 || top >= 224 || top + high <= 0) continue;
        const volatile u8 *from = q.texels + y * q.wide;
        memset(line, 0, wide);
        for (int i = 0, x = x0 - first; i < q.width; i++) {
            int end = w[0] + right[i] - first, dot = from[i];
            for (; x < end; x++) if ((unsigned)x < (unsigned)wide) ((u8 *)line)[x] = dot;
        }
        volatile u32 *to = (volatile u32 *)(COMMANDS + (at >> 1));
        for (int i = 0; i < wide / 4; i++) to[i] = line[i];
        put(1, 0xA0, (front ? level : 0) << 14 | 0x100, at, wide / 8 << 8 | 1, first, top, first + wide - 1, top + high - 1);
    }
}

/* Drawing since the last window stays inside it. */
static volatile uint16_t *window;
static int16_t bounds[4] = {0, 320, 0, 223};                /* left, right, top, bottom. Lists that follow stay inside too */
static void window_end(void)
{
    if (window) for (volatile uint16_t *c = window; c < command; c += 16) c[2] |= 0x400;
    window = 0;
}
static void window_begin(const int16_t *to)
{
    window_end();
    for (int i = 0; i < 4; i++) bounds[i] = to[i];
    if (command >= limit || (to[0] <= 0 && to[1] >= 319 && to[2] <= 0 && to[3] >= 223)) return;
    command[0] = 8; command[6] = to[0] < 0 ? 0 : to[0]; command[7] = to[2] < 0 ? 0 : to[2];
    command[10] = to[1] > 319 ? 319 : to[1]; command[11] = to[3] > 223 ? 223 : to[3];
    command += 16;
    window = command;
}
/* Rows of a colour that lies before the planes of the Genesis, 0 too: then empty dots hide them. The others are the back screen, see back().
   shortcut: covers the 32X pictures that lie behind the planes too, draw them over it if a scene shows one */
static void rows_front(void)
{
    static const u16 empty[] = {224, 0, 0};
    const u16 *rows = sky[0] ? sky : empty;
    int y = 0;
    for (int i = 0; i < 62 && rows[i]; i += 2) {
        u32 k = rows[i + 1] & 255;
        if (((const u16 *)game_colours)[k] >> 15 != invert() && command < limit) {
            command[0] = 4; command[2] = 0xC0; command[3] = 2 << 14 | 0x100 | k;
            command[6] = command[12] = 0; command[8] = command[10] = 319;
            command[7] = command[9] = y; command[11] = command[13] = y + rows[i] - 1;
            command += 16;
        }
        y += rows[i];
    }
}

static void mars_list(int front);
static void mars(int front)
{
    static int16_t before[4];
    if (!layout->count) { bounds[0] = bounds[2] = 0; bounds[1] = 320; bounds[3] = 223; return; }     /* a stage loads. Its request to the 32X comes this way too: zone, act, characters */
    if (front) rows_front();
    else for (int i = 0; i < 4; i++) before[i] = bounds[i];
    window_begin(before);
    mars_list(front);
    window_end();
}
static void mars_list(int front)
{
    const u8 *p = (const u8 *)list[filling], *end = p + 2 * length[filling];
    while (p < end) {
        const int16_t *w = (const int16_t *)p;
        switch (p[0]) {
        case 0: return;
        case 1: case 23: sprite(front, p[1], p[2], p[3], w[2], w[3], (u16)w[4], (u16)w[5]); p += 12; break;
        case 6:                                             /* the camera moves, and what is left of pictures with it */
            if (front) { kept.x += w[1]; kept.y += w[2]; layer_move(w[1], w[2]); }
            p += 6;
            break;
        case 7:                                             /* a window: left, right, top, bottom */
            window_begin(w + 1);
            p += 10;
            break;
        case 19:                                            /* pictures to unpack, group and place each. All are ready here */
            for (p++; p < end && *p != 0xFF; p += 2) {}
            p += 2 - ((p - (const u8 *)list[filling]) & 1);
            break;
        case 9:                                             /* a line */
            if ((((const u16 *)game_colours)[p[1]] >> 15 ^ invert()) == front && command < limit) {
                volatile uint16_t *c = command;
                c[0] = 6; c[2] = 0xC0; c[3] = (front ? level : 0) << 14 | 0x100 | p[1];
                for (int i = 0; i < 4; i++) c[6 + i] = w[1 + i];
                command += 16;
            }
            p += 10;
            break;
        case 15:                                            /* colours behind everything, until the next stage */
            for (int i = 0; i < 2 * p[1] && i < 62; i++) sky[i] = w[1 + i];
            p += 2 + 4 * p[1];
            break;
        case 18: block(front, p); p += 16; break;
        case 20: {                                          /* one number: style, x, y, value. The bonuses at the end of an act */
            const signed char item[] = {1, 0, 0, p[1]};
            int value = w[3] * 65536 + (u16)w[4];
            display(front, w[1], w[2], item, &value);
            p += 10;
            break;
        }
        case 21: p += 4; break;                             /* who has which colours: saturn/play loads the characters with them */
        case 12: turned(front, p); p += 14; break;
        case 16: waved(front, p); p += 24; break;
        case 13:                                            /* a picture falls apart at once */
            if (front) { struct picture q = whole(find(p[1] << 8 | p[2])); layer_scatter(&q, 0, q.high, w[2], w[3], p[3], 0); }
            p += 8;
            break;
        case 14:                                            /* or line by line */
            if (front) { kept.art = find(p[1] << 8 | p[2]); kept.flags = p[3]; kept.x = w[2]; kept.y = w[3]; kept.gone = 0; }
            p += 8;
            break;
        case 11:                                            /* a shape for command 12 */
            if (p[2] < 16 && p[3] <= 10) memcpy(shapes[p[2]] + 1, p + 4, 6 * p[3]), shapes[p[2]][0] = p[3];
            else picture_unknown++, picture_wanted = 0xFF00 | p[0];
            p += 4 + 6 * p[3];
            break;
        case 10:                                            /* a filled shape with three or four corners */
            if ((((const u16 *)game_colours)[p[1]] >> 15 ^ invert()) == front && command < limit) {
                volatile uint16_t *c = command;
                c[0] = 4; c[2] = 0xC0; c[3] = (front ? level : 0) << 14 | 0x100 | p[1];
                for (int i = 0; i < 4; i++) { int k = i < p[3] ? i : p[3] - 1; c[6 + 2 * i] = w[2 + 2 * k]; c[7 + 2 * i] = w[3 + 2 * k]; }
                command += 16;
            }
            p += 4 + 4 * p[3];
            break;
        case 17: score(front, p); p += p[1] ? 8 : 10; break;
        case 25:                                            /* the round opening at the end of a stage */
            if (front && p[1]) { struct picture half = whole(find(81 << 8)), sign = whole(find(81 << 8 | 1)); layer_open(p[1], &half, &sign); level = 3; }
            p += 2;
            break;
        case 26: icons(front, p + 1); p += 4; break;
        default: picture_unknown++; picture_wanted = 0xFF00 | p[0]; return;
        }
    }
}

/* Called at the end of a pass. The next swap of buffers starts the list and the one after shows it, over the planes of two passes
   later, as in the original. A pass that takes too long shows the last list again. */
void picture_sprites(void)
{
    u32 start = 0x40 + building * HALF;
    level = 2;
    command = COMMANDS + (start >> 1);
    limit = command + ((HALF - 0x60) >> 1);
    mars(0);
    genesis();
    mars(1);
    crumble();
    command[0] = 0x8000;
    COMMANDS[17] = start >> 3;
    building ^= 1;
    lists++;
}
