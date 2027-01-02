#include <setjmp.h>
#include <string.h>
#include "game.h"
struct cpu cpu; M68C_MEMORY
#ifdef __sh__
__attribute__((section(".data.kept")))                /* not cleared at the start, see saturn/common/swap.h */
#endif
u8 game_ram[65536] __attribute__((aligned(16)));
u8 game_held[2], game_colours[512] __attribute__((aligned(4)));
int game_late, game_left;
static jmp_buf stage;
u32 game_lost, game_lost_count;
static u8 pad_select[2];
static u16 mars_mode;               /* what the game set in the 32X's bitmap mode register */

/* The game reads its 32X colours back. The pads are three-button pads. Everything else reads 0: buses granted. */
u32 io_read(u32 a, int size)
{
    if (a - 0xa15200 < 512) return size == 1 ? game_colours[a & 511] : get16(game_colours + (a & 511));
    if (size == 1 && (a == 0xa10003 || a == 0xa10005)) {
        int p = a == 0xa10005, b = ~game_held[p];
        return pad_select[p] ? 0x40 | (b & 0x3f) : (b >> 2 & 0x30) | (b & 3);
    }
    return a == 0xa15120 ? game_late : a == 0xa15180 ? mars_mode : 0;
}

void io_write(u32 a, u32 v, int size)
{
    if (a - 0xc00000 < 8) video_port(a,v,size);
    else if (a - 0xa15200 < 512) { if (size == 1) game_colours[a & 511] = v; else put16(game_colours + (a & 511),v); }
    else if (a - 0xa01c0a < 3 && v && size == 1) { if (v >= 0x2a || a == 0xa01c0c) game_sound(v); }     /* a song is written three times */
    else if (a == 0xa01c10 && size == 1) game_pause(v == 1);
    else if (a == 0xa15180 && size == 2) video_mode(32,mars_mode = v);
    else if (a == 0xa15112 || a == 0xa15110) game_list(a,v);
    else if (size == 1 && (a == 0xa10003 || a == 0xa10005)) pad_select[a == 0xa10005] = v >> 6 & 1;
}

#ifndef GAME_MISSING
void missing(u32 a) { game_lost = a; game_lost_count++; }
#endif

#ifndef GAME_CLOCK
#define GAME_CLOCK(n, call) call
#endif
static u32 top = 0xffff0000 + STACK;       /* extended like every other pointer: tools/m68c.h is quick with those only */
static void call(int n, u32 routine)
{
    cpu.a[7] = top;
    GAME_CLOCK(n, dispatch(routine));
}

/* The main loop of the game's modes. The stage jumps here with a new stack when it ends or starts again. */
void F_883262(void) { game_left = 1; longjmp(stage,1); }

/* The game copies a routine here that moves 256 bytes from (8BE392) or to (8BE420) the cartridge, which has them at every other address.
   shortcut: they last until power off. Backup memory comes with the menus (G2). */
u8 game_saved[2][256];
void F_ff0200(void)
{
    u8 *copy = game_saved[cpu.a[1] >> 9 & 1];
    for (int i = 0; i < 256; i++, cpu.a[0]++, cpu.a[1] += 2)
        if (game_ram[0x20b] == 3) W8(cpu.a[0],copy[i]); else copy[i] = R8(cpu.a[0]);
    cpu.d[0] |= 0xffff;
    cpu.pc = R32(cpu.a[7]);
    cpu.a[7] += 4;
}

/* The special stage. The original runs its loop at 885B22 while the SH-2 plays, here another program does that, and what it only unpacks for the
   Genesis planes stays out. The random numbers are taken as there. */
void F_885850(void)
{
    u8 *r = game_ram;
    for (int i = 0; i < 3; i++) {
        unsigned n = -(5 * get16(r+0xfce4) + 1);
        put16(r+0xfce4,n);
    }
    put16(r+0xdfdc,0x40);                               /* width of the planes, stays for the next mode */
    /* Whoever touched the ring plays, with the pad of their control block. A partner without one leaves it to the leader. */
    const u8 *block = r + (get16(r+0xe048) != get16(r+0xe038) && !(r[0xe05c] & 0x80) ? 0xe05c : 0xe04c);
    struct special s = {get16(r+0xe01a), r[0xe049] >> 2 & 7, get16(r+0xe008), block[0] >> 4 & 1};
    game_special(&s);
}

/* On with the game after it, at 927A0E and 885BF0. From course 6 on a won course is worth 50,000 points. */
static int again = -1;
void game_back(int won) { again = won; }
static void special_back(void)
{
    u8 *r = game_ram;
    if (again) {
        unsigned n = get16(r+0xe01a) + 1;
        if (n >= 12) n = 6;
        if (n >= 6) { u32 points = (get16(r+0xe00a) << 16 | get16(r+0xe00c)) + 50000; put16(r+0xe00a,points >> 16); put16(r+0xe00c,points); }
        put16(r+0xe01a,n);
    }
    again = -1;
    dispatch(0x885bf0);
}

/* The interrupt at 884D58 */
static void interrupt(void)
{
    u8 *r = game_ram;
    r[0xffd1] |= 0x80;
    call(0,0x8f6efa);                                   /* sound requests */
    call(1,0x8831ae);                                   /* 32X colours */
    game_late = 0;                                      /* ready by the time the main loop needs it */
    call(2,0x8f4000);                                   /* colours */
    call(3,0x8880d2);
    call(4,0x8f4084);                                   /* queued copies */
    cpu.d[0] = 0xffffca9e;                              /* Genesis sprites */
    cpu.d[1] = get16(r+0xdfd6);
    cpu.d[2] = 0x140;
    call(5,0x8f41b4);
    call(6,0x8f4c2c);                                   /* packed tiles, a few in each pass */
    put16(r+0xe004,get16(r+0xe004) + 1);
}

void game_interrupt(void) { if (!game_left && !setjmp(stage)) interrupt(); }

void game_wait(void)
{
    const struct cpu keep = cpu;
    game_frame();
    u32 handler = R32(0xffc032);
    top = keep.a[7];
    if (handler == 0x884d58) interrupt();
    else { cpu.a[7] = top - 6; dispatch(handler); }
    top = 0xffff0000 + STACK;
    if (handler != 0x8f7066) game_ram[0xffd1] |= 0x80;  /* the developers' stage select waits for 0 */
    game_planes();
    cpu = keep;
}

/* About as many tiles as the original draws in a frame. Counted, not timed, so that the memory is the same everywhere. */
u32 game_tiles;
void game_poll(void) { if (++game_tiles % 10 == 0) game_wait(); }

void game_new(unsigned mode, unsigned zone, unsigned act)
{
    u8 *r = game_ram;
    memset(r,0,65536);
    put16(r+0xdfde,mode); put16(r+0xdff2,zone); put16(r+0xdff4,act); put16(r+0xe038,0x10); put16(r+0xe03a,8);
    memset(r+0xdffe,1,5);                               /* the next act of each zone, as in a new game */
}

/* The modes that are on the disc go on. The others, a developers' menu and ways into the World Entrance, become the World Entrance. */
void game_keep(int only)
{
    u8 *r = game_ram;
    unsigned zone = get16(r+0xdff2);
    if (again >= 0) return;
    unsigned mode = get16(r+0xdfde) & 0x78;
    if (mode < 0x10 || mode == 0x28 || mode == 0x38 || mode == 0x40 || mode == 0x48 || mode == 0x58 || mode == 0x60 || mode == 0x68) return;
    if (mode != 0x18) { put16(r+0xdfde,0x18); put16(r+0xdfe0,0); put16(r+0xdff2,7); put16(r+0xdff4,0); }
    else if (only >= 0 && zone != only && zone != 7) {
        unsigned act = only < 5 ? r[0xdffe + only] : 1;
        put16(r+0xdff2,only); put16(r+0xdff4,act - 1u < 5 ? act : 1);
    }
}

void game_run(void)
{
    setjmp(stage);
    for (;;) {
        game_left = 0;
        cpu.a[7] = 0xffff0000 + STACK;
        game_enter();
        if (again >= 0) special_back();
        dispatch(R32(0x883272 + (get16(game_ram + 0xdfde) & 0x78)));
    }
}

/* The main loop at 884D02 up to the objects */
void game_players(void)
{
    u8 *r = game_ram;
    if (game_left || setjmp(stage)) return;
    call(7,0x890438);
    /* shortcut: no pause here, for the recordings that are stepped pass by pass. In the whole loop (game_run) the translated pause works. */
    if (!((r[0xc13d] | r[0xc14d]) & 0x80)) call(8,0x884dac);
    call(9,0x8910ba);
    call(10,0x889c10);
    call(11,0x88804a);
    call(12,0x8b167c);
}

void game_objects(void)
{
    if (game_left || setjmp(stage)) return;
    call(13,0x891d2a);
    call(14,0x8aab82);
    call(15,0x880e18);
    call(16,0x8f4b5c);
}

void game_goal(u32 pass, u32 x, u32 y)
{
    if (R32(0xffc032) == BONUS) return;
    if (x & 0x8000 && pass < 1180) {                    /* enough rings for the special stage, and its course 4 */
        put16(game_ram + 0xe008,60);
        if (get16(game_ram + 0xdff2) == 2) game_ram[0xc21d] |= 0x20;      /* zone 2 asks for more */
        if (pass == 1) put16(game_ram + 0xe01a,4);
    }
    x &= 0x7fff;
    if (!x || pass < 500 || pass > 1180) return;
    for (int i = 0; i < 2; i++) {
        u8 *p = game_ram + get16(game_ram + 0xe034 + 2 * i);
        put16(p + 8, x - 24 * i); put16(p + 12, y);
        put16(p + 0x18, 0); put16(p + 0x1c, 0); put16(p + 0x2c, 0);
    }
    if (pass >= 1120 && pass < 1123 && get16(game_ram + 0xdff2)) game_ram[0xc21d] = 0x20;
}
