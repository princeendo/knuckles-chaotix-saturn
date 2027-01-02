/* Runs whole passes of the game from a saved state with recorded pads. With `hold` at 0 it runs as fast as it can and compares
   memory with the host's. Otherwise it draws one pass in each field and stops after that many, for a picture.
   tools/engine.py makes the data and reads the result. */
#include <janus.h>
#include <string.h>
#include "game.h"
#include "picture.h"

enum { EVERY = 16 };                                /* passes between two comparisons */
struct pass { uint8_t pad[2], late, unused; uint32_t ram, cells; };
extern const uint8_t start_ram[65536], start_cells[65536];
extern const struct pass passes[];
extern const uint32_t pass_count, hold, texture_bytes, loaded_bytes;
extern const struct layout layout;
extern const struct art arts[];
extern const uint8_t textures[];
extern const uint16_t start_colours[64], start_scroll[64], start_mars[256];
struct result {
    uint32_t magic, pal, done, count, wrong_ram, wrong_cells, lost, lost_count, worst_us, worst_at, players_us, objects_us, part_us[GAME_PARTS], draw_us, planes_us, unfinished, outside, fields, unknown, no_art, loads;
} volatile result __attribute__((aligned(16)));

uint32_t part_us[GAME_PARTS];
static uint32_t table[256];
static uint32_t crc(uint32_t c, uint32_t v) { return c >> 8 ^ table[(c ^ v) & 255]; }
#define CELLS ((volatile uint16_t *)0x25E00000)
void game_list(u32 a, u32 v) { picture_list(a, v); }
void game_sound(int number) { (void)number; }
void game_pause(int on) { (void)on; }
/* Only for game_run, which this program does not use. */
void game_enter(void) {}
void game_frame(void) {}
void game_planes(void) {}
static uint32_t crc_ram(void)
{
    uint32_t c = ~0u;
    for (int a = STACK; a < 65536; a++) c = crc(c, a == 0xffd1 ? game_ram[a] & 0x7f : game_ram[a]);
    return ~c;
}
static uint32_t crc_cells(void)
{
    uint32_t c = ~0u;
    for (int a = 0; a < 32768; a++) { uint16_t v = CELLS[a]; c = crc(crc(c, v >> 8), v & 255); }
    return ~c;
}

static uint32_t timed(void (*part)(void))
{
    cpu_perf_t perf;
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    part();
    cpu_perf_stop(&perf);
    return cpu_perf_us_get(&perf);
}

static volatile uint32_t fields;
static void field(void *work) { (void)work; fields++; }

static void pass(uint32_t n)
{
    const struct pass *p = passes + n;
    game_held[0] = p->pad[0];
    game_held[1] = p->pad[1];
    game_late = p->late;
    if (hold) vdp2_tvmd_vblank_in_next_wait(1);
    if (hold && n && !(*(volatile uint16_t *)0x25D00010 & 2)) result.unfinished++;
    uint32_t start = timed(game_interrupt), draw = hold ? timed(picture_planes) : 0;
    result.planes_us += draw;
    if (hold && !(*(volatile uint16_t *)VDP2(TVSTAT) & 8)) result.outside++;    /* the video part left vertical blank */
    uint32_t players = start + timed(game_players), objects = timed(game_objects);
    if (hold && n + 2 < hold) draw += timed(picture_sprites);       /* the still keeps the sprites that belong to its planes */
    uint32_t us = players + objects + draw;
    result.players_us += players;
    result.objects_us += objects;
    result.draw_us += draw;
    if (us > result.worst_us) { result.worst_us = us; result.worst_at = n; }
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
    result.magic = 0x4B434547;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.wrong_ram = result.wrong_cells = ~0u;    /* first pass that differs */
    cpu_perf_init();
    if (hold) picture_start(&layout, arts, textures, texture_bytes, memcpy((void *)0x00200000, textures + texture_bytes, loaded_bytes));
    else vdp2_vram_cycp_clear();
    for (unsigned i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
        table[i] = c;
    }
    memcpy(game_ram, start_ram, sizeof game_ram);
    for (int a = 0; a < 32768; a++) video_put(VIDEO_TILES, 2 * a, ((const uint16_t *)start_cells)[a]);
    for (int a = 0; a < 64; a++) { video_put(VIDEO_COLOURS, 2 * a, start_colours[a]); video_put(VIDEO_SCROLL, 2 * a, start_scroll[a]); }
    memcpy(game_colours, start_mars, sizeof game_colours);
    for (uint32_t n = 0; n < pass_count; n++) {
        const struct pass *p = passes + n;
        if (hold && n == hold) break;
        if (n == 1) fields = 0;
        pass(n);
        if (!hold && (n % EVERY == EVERY - 1 || n + 1 == pass_count)) {
            if (!~result.wrong_ram && crc_ram() != p->ram) result.wrong_ram = n;
            if (!~result.wrong_cells && crc_cells() != p->cells) result.wrong_cells = n;
        }
        result.count = n + 1;
        result.lost = game_lost;
        result.lost_count = game_lost_count;
    }
    for (int i = 0; i < GAME_PARTS; i++) result.part_us[i] = part_us[i];
    result.fields = fields + 1;
    result.unknown = picture_unknown;
    result.no_art = picture_no_art;
    result.loads = picture_loads;
    result.done = 1;
    for (;;) {                                      /* for emulators that dump video memory only */
        for (unsigned i = 0; i < sizeof result / 2; i++)
            ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
        vdp2_tvmd_vblank_in_next_wait(1);
    }
}
