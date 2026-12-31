/* Runs whole passes of the game from a saved state with recorded pads, and compares memory with the host's. No picture yet.
   tools/engine.py makes the data and reads the result. */
#include <janus.h>
#include <string.h>
#include "game.h"

enum { EVERY = 16 };                                /* passes between two comparisons */
struct pass { uint8_t pad[2], late, unused; uint32_t ram, cells; };
extern const uint8_t start_ram[65536], start_cells[65536];
extern const struct pass passes[];
extern const uint32_t pass_count;
struct result {
    uint32_t magic, pal, done, count, wrong_ram, wrong_cells, lost, lost_count, worst_us, worst_at, players_us, objects_us, part_us[GAME_PARTS];
} volatile result __attribute__((aligned(16)));

#define CELLS ((volatile uint16_t *)0x25E00000)
uint32_t part_us[GAME_PARTS];
static uint16_t colours[64], scroll[64];

void video_put(int kind, u32 at, u32 value)
{
    if (kind == VIDEO_TILES) CELLS[at >> 1] = value;
    else (kind == VIDEO_COLOURS ? colours : scroll)[at >> 1] = value;
}

void video_copy(u32 at, const u8 *from, u32 words)
{
    volatile uint16_t *to = CELLS + (at >> 1);
    for (const uint16_t *p = (const uint16_t *)from, *end = p + words; p < end; ) *to++ = *p++;
}

static uint32_t table[256];
static uint32_t crc(uint32_t c, uint32_t v) { return c >> 8 ^ table[(c ^ v) & 255]; }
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

void user_init(void) { }

void main(void)
{
    result.magic = 0x4B434547;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    result.wrong_ram = result.wrong_cells = ~0u;    /* first pass that differs */
    cpu_perf_init();
    vdp2_vram_cycp_clear();
    for (unsigned i = 0; i < 256; i++) {
        uint32_t c = i;
        for (int k = 0; k < 8; k++) c = c >> 1 ^ (c & 1 ? 0xedb88320u : 0);
        table[i] = c;
    }
    memcpy(game_ram, start_ram, sizeof game_ram);
    for (int a = 0; a < 32768; a++) CELLS[a] = ((const uint16_t *)start_cells)[a];
    for (uint32_t n = 0; n < pass_count; n++) {
        const struct pass *p = passes + n;
        game_held[0] = p->pad[0];
        game_held[1] = p->pad[1];
        game_late = p->late;
        uint32_t players = timed(game_players), objects = timed(game_objects), us = players + objects;
        result.players_us += players;
        result.objects_us += objects;
        if (us > result.worst_us) { result.worst_us = us; result.worst_at = n; }
        if (n % EVERY == EVERY - 1 || n + 1 == pass_count) {
            if (!~result.wrong_ram && crc_ram() != p->ram) result.wrong_ram = n;
            if (!~result.wrong_cells && crc_cells() != p->cells) result.wrong_cells = n;
        }
        result.count = n + 1;
        result.lost = game_lost;
        result.lost_count = game_lost_count;
    }
    for (int i = 0; i < GAME_PARTS; i++) result.part_us[i] = part_us[i];
    result.done = 1;
    for (;;) {                                      /* for emulators that dump video memory only */
        for (unsigned i = 0; i < sizeof result / 2; i++)
            ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
        vdp2_sync();
        vdp2_sync_wait();
    }
}
