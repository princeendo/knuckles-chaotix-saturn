/* Movement checks that need no game data: an empty level, gravity and two pads. Exact replay is in tools/motion.c. */
#include "../saturn/slice/snapshot.h"
#include <assert.h>
#include <stdio.h>

int main(void) {
    static uint8_t constants[1536], level[65536], zero[4096];
    struct tables t;
    motion_tables(&t,constants);
    constants[944+12] = 0x3c;                                   /* gravity 0x3C00 for the first character */
    constants[944+4] = 0x10;                                    /* at most 16 pixels per pass */
    for (int i=0; i<8; i++) constants[880+i] = 0x80>>i;         /* pad bits unchanged */
    struct world w = {.follow = 1, .level = {.layout = level, .chunks = level, .classes = {level,level}, .across = zero,
        .down = zero, .angles = zero, .right = 0x400, .bottom = 0x400, .xmask = 0x7ff, .ymask = 0x7ff}};
    w.body[0] = (struct body){.x = 200<<16, .y = 100<<16, .state = 8, .w = 9, .h = 19};
    w.control[1].source = 0x10;
    struct input in = {.pad = {8,4}};                           /* pad 1 right, pad 2 left */
    int32_t x = w.body[0].x, y = w.body[0].y, vx = 0, vy = 0;
    for (int i=0; i<30; i++) {
        motion_step(&w,&t,&in);
        vx += 0x1000; vy += 0x3c00; x += vx; y += vy;
        assert(w.body[0].vx == vx && w.body[0].vy == vy && w.body[0].x == x && w.body[0].y == y);
    }
    assert(w.control[0].xdir == 1 && w.control[1].xdir == -1 && !w.unported);
    for (int i=0; i<600; i++) motion_step(&w,&t,&in);
    assert(w.body[0].vy == 0x100000 && w.body[0].x>>16 == 0x530);        /* speed cap and right bound */
    uint8_t digest[DIGEST];
    snapshot_digest(digest,&w);
    for (int i=12+32; i<DIGEST; i++) assert(!digest[i]);        /* no partner in solo play */
    w.body[0].state = 0x1a;
    motion_step(&w,&t,&in);
    assert(w.unported == 1);
    puts("motion ok");
}
