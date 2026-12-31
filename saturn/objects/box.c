/* The item box (kind 10C, routine 0x894788) written by hand on the game's own memory layout, for docs/porting.md.
   It replaces the machine-made routine of the same name (HAND=894788 in tools/m68c.py). Rare actions stay machine-made. */
#include "m68c.h"

enum { FLAGS4 = 4, X = 8, Y = 0xc, FRAME = 0x10, HALF_W = 0x22, HALF_H = 0x23, SLOT = 0x24, TIMER = 0x26, STEP = 0x27,
       MODE = 0x28, ITEM = 0x29, OPEN = 0x2c, ITEM4 = 0x2e, SHOWN = 0x34 };
#define VAR(a) (0xffff0000u | (a))
enum { FRAMES = 0x8948de, FIRST = 0x89490a, SCRIPT = 0x894a1e, SCRIPT_CYCLE = 0x894a6e, OPENED = 0x9d9180 };

static void original(u32 routine)
{
    cpu.a[7] -= 4;
    W32(cpu.a[7],0);
    dispatch(routine);
}

/* Steps the script and returns the marks passed on the way. */
static u32 animate(u32 o, u32 script, u32 frames)
{
    u32 mark;
again:
    mark = 0;
    u8 t = R8(o+TIMER) - 1;
    W8(o+TIMER,t);
    if (t & 0x80) W8(o+STEP,0xfe);
    else if (t) return 0;
    for (;;) {
        u32 i = (R8(o+STEP) + 2) & 0xff;
        W8(o+STEP,i);
        t = R8(script+i);
        if (!(t & 0x80)) {
            W8(o+TIMER,t);
            W32(o+FRAME,(R32(o+FRAME) & 0xff000000) | R32(frames + 4*R8(script+i+1)));
            return mark;
        }
        if (t == 0x80) mark = mark << 8 | R8(script+i+1);
        else if (t == 0x81) { W8(o+TIMER,0); goto again; }
        else { missing(0x89ba74); return 0; }       /* the box scripts use no other mark */
    }
}

static int apart(u32 o, u32 p, int pos, int half)
{
    int d = (s16)(R16(p+pos) - R16(o+pos));
    return (d < 0 ? -d : d) >= (int)(R8(p+half) + R8(o+half));
}

static int outside(u32 o)
{
    u32 left = R16(VAR(0xe08c)), top = R16(VAR(0xe08e));
    return (u16)(R16(VAR(0xe090)) - left) < (u16)(R16(o+X) - left) || (u16)(R16(VAR(0xe092)) - top) < (u16)(R16(o+Y) - top);
}

static void touch(u32 o, u32 p)
{
    if (R8(o+OPEN) || (R8(p+5) | R8(o+5)) & 0x20 || apart(o,p,X,HALF_W) || apart(o,p,Y,HALF_H)) return;
    if (R16(p+0x24) & 0x10) { original(0x894af6); return; }         /* rolling: open it */
    cpu.a[0] = p;
    cpu.d[0] = 3;
    original(0x88f980);                                             /* solid from all sides */
}

void F_894788(void)
{
    u32 o = cpu.a[6], kept = VAR(0xe0a2) + SX16(R16(o+SLOT));
    W16(o+FLAGS4,R16(o+FLAGS4) | 0x80);
    if ((R8(o+MODE) & 1) != (R8(VAR(0xc21d)) >> 6 & 1)) {           /* belongs to the other kind of game */
        W16(o+FLAGS4,0x7000);
        if (outside(o)) original(0x8b1852);
        goto out;
    }
    if (!(R8(o+MODE) & 0x80)) {
        W8(o+MODE,R8(o+MODE) | 0x80);
        W16(o+FLAGS4,0x7080);
        W16(o+TIMER,0); W16(o+HALF_W,0x1010); W16(o+0x20,0x1200);
        W32(o+0x18,0); W32(o+0x1c,0);
        W16(o+OPEN,R8(kept) & 0xf0 ? 0x100 : 0);
        W8(o+SHOWN,0);
        W16(o+ITEM4,R8(o+ITEM) * 4 & 0xff);
        W32(o+FRAME,(R8(o+OPEN) ? OPENED : R32(FIRST + R16(o+ITEM4)) & 0xffffff) | 0x1000000);
    }
    if (!R8(o+OPEN)) {
        u32 frames = R32(FRAMES + R16(o+ITEM4));
        u32 mark = animate(o,R8(o+ITEM) == 5 ? SCRIPT_CYCLE : SCRIPT,frames) & 0xffff;
        if (mark) {
            /* never show a character that is already playing */
            while (mark == ((R16(VAR(0xe038)) + 1) & 0xffff) || mark == ((R16(VAR(0xe03a)) + 1) & 0xffff))
                do mark = animate(o,SCRIPT_CYCLE,frames) & 0xffff; while (!mark);
            W8(o+SHOWN,mark);
        }
    }
    touch(o,SX16(R16(VAR(0xe034))));
    touch(o,SX16(R16(VAR(0xe036))));
    if (outside(o)) {
        if (R8(o+OPEN)) W8(kept,R8(kept) | 0x10);
        original(0x8b1852);
    }
out:
    cpu.pc = R32(cpu.a[7]);
    cpu.a[7] += 4;
}
