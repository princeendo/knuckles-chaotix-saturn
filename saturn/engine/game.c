#include "game.h"
struct cpu cpu; M68C_MEMORY
u8 game_ram[65536] __attribute__((aligned(16))), game_held[2], game_colours[512] __attribute__((aligned(4)));
u8 *work_ram = game_ram;
int game_late;
u32 game_lost, game_lost_count;
static u8 pad_select[2];

/* The game reads its 32X colours back. The pads are three-button pads. Everything else reads 0: buses granted. */
u32 io_read(u32 a, int size)
{
    if (a - 0xa15200 < 512) return size == 1 ? game_colours[a & 511] : get16(game_colours + (a & 511));
    if (size == 1 && (a == 0xa10003 || a == 0xa10005)) {
        int p = a == 0xa10005, b = ~game_held[p];
        return pad_select[p] ? 0x40 | (b & 0x3f) : (b >> 2 & 0x30) | (b & 3);
    }
    return a == 0xa15120 ? game_late : 0;
}

void io_write(u32 a, u32 v, int size)
{
    if (a - 0xc00000 < 8) video_port(a,v,size);
    else if (a - 0xa15200 < 512) { if (size == 1) game_colours[a & 511] = v; else put16(game_colours + (a & 511),v); }
    else if (size == 1 && (a == 0xa10003 || a == 0xa10005)) pad_select[a == 0xa10005] = v >> 6 & 1;
}

#ifndef GAME_MISSING
void missing(u32 a) { game_lost = a; game_lost_count++; }
#endif

static void run(const u32 *c)
{
    for (; *c; c++) {
        /* shortcut: Start does nothing, because the pause waits for interrupts. Needs a pause of our own (E4). */
        if (*c == 0x884dac && (game_ram[0xc13d] | game_ram[0xc14d]) & 0x80) continue;
        cpu.a[7] = 0xff0000 + STACK;
        dispatch(*c);
        game_late = 0;                                  /* ready by the time the main loop needs it */
    }
}

/* The main loop at 884D02 */
void game_players(void)
{
    static const u32 calls[] = {0x884d58, 0x890438, 0x884dac, 0x8910ba, 0x889c10, 0x88804a, 0x8b167c, 0};
    game_ram[0xffd1] &= 0x7f;
    run(calls);
}
void game_objects(void)
{
    static const u32 calls[] = {0x891d2a, 0x8aab82, 0x880e18, 0x8f4b5c, 0};
    run(calls);
}
