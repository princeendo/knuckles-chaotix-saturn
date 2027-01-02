/* Runs the original's special stage program (SH-2 code) on the host, as a reference for the Saturn. Never shipped.
   Usage: sh2 ROM pads.txt course character pictures > polygons.csv
   pads.txt: a hex word pair (the 68000's message at A15122) for each picture. Output as POLYGONS=1 of tools/trace.sh, the picture's number in
   place of the frame, and the instructions each picture took on stderr. SAVE=file: SDRAM at the end, SHOW=file: the last picture.
   START=file: SDRAM and the 256 colours before the first picture, then stop. LOAD=file: begin there instead, with SDRAM below 1000 and the cartridge out of bounds.
   The vertical blank's interrupt (6001280) runs when the program waits for it at 6001234.
   ALL=1: also the polygons that never use the fill register, which the recordings leave out because they are too narrow for it,
   the closed outlines in courses 6 to 11,
   and the sprites: address, x, y, flags, width and height divisors (256 is full size).
   shortcut: instructions are counted, not clocks, so a picture always takes two fields */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef uint8_t u8; typedef uint16_t u16; typedef uint32_t u32; typedef int32_t s32;
static u8 sdram[1 << 18], *rom, frame[2][1 << 17], io[0x400];
static u32 r[16], pc, pr, gbr, vbr, mach, macl, t, q, m, s, imask, dv[8];
static unsigned long long done;
static long rom_size; static int all, guard, shown, blank, corners; static u32 corner[64], picture, pads;

static void polygon(u32 colour)
{
    printf("%u,%u",picture,colour & 255);
    for (int i=0; i+1<corners; i++) printf(",%d,%d",(int16_t)(corner[i] >> 16),(int16_t)corner[i]);
    puts(""); corners = 0;
}
static void die(const char *why, u32 a) { fprintf(stderr,"%s %08x at %08x after %llu\n",why,a,pc,done); exit(2); }
static u32 get16(const u8 *p) { return p[0] << 8 | p[1]; }
static void put16(u8 *p, u32 v) { p[0] = v >> 8; p[1] = v; }
static u8 *plain(u32 a, int write)
{
    u32 b = a & 0x1fffffff;
    if (b >> 24 == 6 && (b & 0x3ffff) < guard) die("system area",a);
    if (b >> 24 == 6) return sdram + (b & 0x3ffff);
    if (b >> 24 == 2 && guard) die("cartridge",a);
    if (b >> 24 == 2 && !write && (b & 0x3fffff) < rom_size) return rom + (b & 0x3fffff);
    if (b >> 24 == 4) return frame[!shown] + (b & 0x1ffff);
    return 0;
}
static u32 rd(u32 a, int n)
{
    if (a & n - 1) die("odd read",a);
    u8 *p = a < 0xc0000000 ? plain(a,0) : 0;
    if (p) return n == 1 ? *p : n == 2 ? get16(p) : get16(p) << 16 | get16(p+2);
    if (a >= 0xffffff00 && a < 0xffffff20 && n == 4) { u32 k = a >> 2 & 7; return dv[k == 6 ? 4 : k == 7 ? 5 : k]; }
    if (a >= 0xfffffe00) return 0;
    a &= 0x1fffffff;
    if (a == 0x410a || a == 0x410b) { blank ^= n != 1 || a == 0x410a; return n == 1 && a == 0x410b ? shown : n == 1 ? blank << 7 : blank << 15 | shown; }
    if (a == 0x4020 && n == 1) return io[0x20] = 0;         /* a sound for the 68000, which clears it when it has played it */
    if (a == 0x4005) return 0;                              /* the second processor clears the picture when it reads 2 here, then writes 0 */
    if (a >= 0x4022 && a < 0x4026) { u32 v = pads; if (n == 4) return v; v = a & 2 && a < 0x4024 ? v >> 16 : v; return n == 2 ? v & 0xffff : a & 1 ? v & 255 : v >> 8 & 255; }
    if (a >= 0x4000 && a < 0x4400) { p = io + (a - 0x4000); return n == 1 ? *p : n == 2 ? get16(p) : get16(p) << 16 | get16(p+2); }
    die("read",a); return 0;
}
static void divide(long long v)
{
    s32 d = dv[0];
    if (!d) { dv[1] = dv[5] = v < 0 ? 0x80000000u : 0x7fffffff; return; }      /* overflow, as the chip gives it */
    long long k = v / d; dv[4] = v % d; dv[1] = dv[5] = k > 0x7fffffff ? 0x7fffffff : k < -0x80000000ll ? 0x80000000u : (u32)k;
}
static u8 touched[1 << 18];
static u32 blanking = 0x6001280;            /* the handler of the vertical blank, which the program sets at 60001F0 */
static void wr(u32 a, u32 v, int n)
{
    if ((a >> 24 & 31) == 6) memset(touched + (a & 0x3ffff),1,n);
    if (a & n - 1) die("odd write",a);
    u32 b = a & 0x1fffffff;
    if (b == 0x60001f0) { blanking = v; return; }
    if (pc == 0x6004654) corners = 0;
    if ((pc == 0x6004654 || pc == 0x600465e) && corners < 64) corner[corners++] = v;
    if (a >= 0xffffff00 && a < 0xffffff20) {
        u32 k = a >> 2 & 7; dv[k] = v;
        if (k == 1) divide((s32)v); else if (k == 5) divide((long long)((unsigned long long)dv[4] << 32 | v));
        return;
    }
    if (a >= 0xfffffe00) return;
    if (b >> 24 == 4 && (b & 0x20000 || n == 1)) {          /* the overwrite image, and bytes: 0 is not written */
        u8 *p = frame[!shown] + (b & 0x1ffff);
        for (int i=0; i<n; i++) { u8 c = v >> 8*(n-1-i); if (c) p[i] = c; }
        return;
    }
    u8 *p = plain(a,1);
    if (!p) {
        if (b < 0x4000 || b >= 0x4400) die("write",a);
        p = io + (b - 0x4000);
        if (b == 0x410a || b == 0x410b) {
            if ((int)(v & 1) != shown) { shown = v & 1; printf("%u,shown\n",picture); }
            return;
        }
    }
    if (n == 1) *p = v; else if (n == 2) put16(p,v); else put16(p,v >> 16), put16(p+2,v);
    if (b == 0x4005 && v == 2) memset(frame[!shown] + 0x200,0,224*512);
    if (b == 0x4108) {
        u32 at = get16(io+0x106);
        for (int i=io[0x105]; i>=0; i--) { put16(frame[!shown] + 2*at,v); at = (at & 0xff00) | (at + 1 & 0xff); }
        put16(io+0x106,at);
        if (corners && !all) polygon(v);
    }
}

static u32 sr(void) { return m << 9 | q << 8 | imask << 4 | s << 1 | t; }
static void set_sr(u32 v) { m = v >> 9 & 1; q = v >> 8 & 1; imask = v >> 4 & 15; s = v >> 1 & 1; t = v & 1; }
static void step(void);
static void slot(u32 to) { u32 at = pc; pc = at + 2; step(); pc = to; }
static void step(void)
{
    u32 o = rd(pc,2), n = o >> 8 & 15, k = o >> 4 & 15, d = o & 15, at = pc; s32 i = (int8_t)o; u32 a, b; long long l;
    done++;
#define NEXT pc = at + 2; return
#define BAD die("instruction",o)
    switch (o >> 12) {
    case 0:
        switch (o & 15) {
        case 2: r[n] = k == 0 ? sr() : k == 1 ? gbr : vbr; NEXT;
        case 3: a = at + 4 + r[n]; if (k == 0) pr = at + 4; else if (k != 2) BAD; slot(a); return;
        case 4: wr(r[0]+r[n],r[k] & 255,1); NEXT;
        case 5: wr(r[0]+r[n],r[k] & 65535,2); NEXT;
        case 6: wr(r[0]+r[n],r[k],4); NEXT;
        case 7: macl = r[n] * r[k]; NEXT;
        case 8: if (k == 0) t = 0; else if (k == 1) t = 1; else if (k == 2) mach = macl = 0; else BAD; NEXT;
        case 9: if (k == 0) NEXT; if (k == 1) { m = q = t = 0; NEXT; } if (k == 2) { r[n] = t; NEXT; } BAD;
        case 10: r[n] = k == 0 ? mach : k == 1 ? macl : pr; NEXT;
        case 11: if (k == 0) { slot(pr); return; } BAD;
        case 12: r[n] = (int8_t)rd(r[0]+r[k],1); NEXT;
        case 13: r[n] = (int16_t)rd(r[0]+r[k],2); NEXT;
        case 14: r[n] = rd(r[0]+r[k],4); NEXT;
        case 15: a = rd(r[n],4); r[n] += 4; b = rd(r[k],4); r[k] += 4;
            l = (long long)((unsigned long long)mach << 32 | macl) + (long long)(s32)a * (s32)b; mach = l >> 32; macl = l; NEXT;
        }
        BAD;
    case 1: wr(r[n]+4*d,r[k],4); NEXT;
    case 2:
        switch (d) {
        case 0: wr(r[n],r[k] & 255,1); NEXT;
        case 1: wr(r[n],r[k] & 65535,2); NEXT;
        case 2: wr(r[n],r[k],4); NEXT;
        case 4: a = r[k]; r[n]--; wr(r[n],a & 255,1); NEXT;
        case 5: a = r[k]; r[n] -= 2; wr(r[n],a & 65535,2); NEXT;
        case 6: a = r[k]; r[n] -= 4; wr(r[n],a,4); NEXT;
        case 7: q = r[n] >> 31; m = r[k] >> 31; t = q != m; NEXT;
        case 8: t = !(r[n] & r[k]); NEXT;
        case 9: r[n] &= r[k]; NEXT;
        case 10: r[n] ^= r[k]; NEXT;
        case 11: r[n] |= r[k]; NEXT;
        case 12: a = r[n] ^ r[k]; t = !(a & 255) || !(a >> 8 & 255) || !(a >> 16 & 255) || !(a >> 24); NEXT;
        case 13: r[n] = r[k] << 16 | r[n] >> 16; NEXT;
        case 14: macl = (r[n] & 65535) * (r[k] & 65535); NEXT;
        case 15: macl = (s32)(int16_t)r[n] * (int16_t)r[k]; NEXT;
        }
        BAD;
    case 3:
        switch (d) {
        case 0: t = r[n] == r[k]; NEXT;
        case 2: t = r[n] >= r[k]; NEXT;
        case 3: t = (s32)r[n] >= (s32)r[k]; NEXT;
        case 4: {
            u32 old = q; q = r[n] >> 31; r[n] = r[n] << 1 | t; a = r[n];
            if (old == m) { r[n] -= r[k]; b = r[n] > a; } else { r[n] += r[k]; b = r[n] < a; }
            q ^= b ^ m; t = q == m; NEXT;
        }
        case 5: { unsigned long long x = (unsigned long long)r[n] * r[k]; mach = x >> 32; macl = x; NEXT; }
        case 6: t = r[n] > r[k]; NEXT;
        case 7: t = (s32)r[n] > (s32)r[k]; NEXT;
        case 8: r[n] -= r[k]; NEXT;
        case 10: a = r[n] - r[k]; b = a - t; t = r[n] < r[k] || a < t; r[n] = b; NEXT;
        case 12: r[n] += r[k]; NEXT;
        case 13: l = (long long)(s32)r[n] * (s32)r[k]; mach = l >> 32; macl = l; NEXT;
        case 14: a = r[n] + r[k]; b = a + t; t = a < r[n] || b < a; r[n] = b; NEXT;
        }
        BAD;
    case 4:
        switch (o & 255) {
        case 0x00: case 0x20: t = r[n] >> 31; r[n] <<= 1; NEXT;
        case 0x01: t = r[n] & 1; r[n] >>= 1; NEXT;
        case 0x21: t = r[n] & 1; r[n] = (s32)r[n] >> 1; NEXT;
        case 0x04: t = r[n] >> 31; r[n] = r[n] << 1 | t; NEXT;
        case 0x05: t = r[n] & 1; r[n] = r[n] >> 1 | t << 31; NEXT;
        case 0x24: a = r[n] >> 31; r[n] = r[n] << 1 | t; t = a; NEXT;
        case 0x25: a = r[n] & 1; r[n] = r[n] >> 1 | t << 31; t = a; NEXT;
        case 0x08: r[n] <<= 2; NEXT;
        case 0x18: r[n] <<= 8; NEXT;
        case 0x28: r[n] <<= 16; NEXT;
        case 0x09: r[n] >>= 2; NEXT;
        case 0x19: r[n] >>= 8; NEXT;
        case 0x29: r[n] >>= 16; NEXT;
        case 0x10: t = !--r[n]; NEXT;
        case 0x11: t = (s32)r[n] >= 0; NEXT;
        case 0x15: t = (s32)r[n] > 0; NEXT;
        case 0x02: r[n] -= 4; wr(r[n],mach,4); NEXT;
        case 0x12: r[n] -= 4; wr(r[n],macl,4); NEXT;
        case 0x22: r[n] -= 4; wr(r[n],pr,4); NEXT;
        case 0x03: r[n] -= 4; wr(r[n],sr(),4); NEXT;
        case 0x13: r[n] -= 4; wr(r[n],gbr,4); NEXT;
        case 0x23: r[n] -= 4; wr(r[n],vbr,4); NEXT;
        case 0x06: mach = rd(r[n],4); r[n] += 4; NEXT;
        case 0x16: macl = rd(r[n],4); r[n] += 4; NEXT;
        case 0x26: pr = rd(r[n],4); r[n] += 4; NEXT;
        case 0x07: set_sr(rd(r[n],4)); r[n] += 4; NEXT;
        case 0x17: gbr = rd(r[n],4); r[n] += 4; NEXT;
        case 0x27: vbr = rd(r[n],4); r[n] += 4; NEXT;
        case 0x0a: mach = r[n]; NEXT;
        case 0x1a: macl = r[n]; NEXT;
        case 0x2a: pr = r[n]; NEXT;
        case 0x0e: set_sr(r[n]); NEXT;
        case 0x1e: gbr = r[n]; NEXT;
        case 0x2e: vbr = r[n]; NEXT;
        case 0x0b: a = r[n]; pr = at + 4; slot(a); return;
        case 0x2b: slot(r[n]); return;
        }
        if (d == 15) {
            a = rd(r[n],2); r[n] += 2; b = rd(r[k],2); r[k] += 2;
            l = (long long)((unsigned long long)mach << 32 | macl) + (s32)(int16_t)a * (int16_t)b; mach = l >> 32; macl = l; NEXT;
        }
        BAD;
    case 5: r[n] = rd(r[k]+4*d,4); NEXT;
    case 6:
        a = r[k];
        switch (d) {
        case 0: r[n] = (int8_t)rd(a,1); NEXT;
        case 1: r[n] = (int16_t)rd(a,2); NEXT;
        case 2: r[n] = rd(a,4); NEXT;
        case 3: r[n] = a; NEXT;
        case 4: b = (int8_t)rd(a,1); r[k]++; r[n] = b; NEXT;
        case 5: b = (int16_t)rd(a,2); r[k] += 2; r[n] = b; NEXT;
        case 6: b = rd(a,4); r[k] += 4; r[n] = b; NEXT;
        case 7: r[n] = ~a; NEXT;
        case 8: r[n] = (a & 0xffff0000) | (a & 255) << 8 | (a >> 8 & 255); NEXT;
        case 9: r[n] = a << 16 | a >> 16; NEXT;
        case 10: b = 0 - a; r[n] = b - t; t = b != 0 || t; NEXT;
        case 11: r[n] = 0 - a; NEXT;
        case 12: r[n] = a & 255; NEXT;
        case 13: r[n] = a & 65535; NEXT;
        case 14: r[n] = (int8_t)a; NEXT;
        case 15: r[n] = (int16_t)a; NEXT;
        }
        BAD;
    case 7: r[n] += i; NEXT;
    case 8:
        switch (n) {
        case 0: wr(r[k]+d,r[0] & 255,1); NEXT;
        case 1: wr(r[k]+2*d,r[0] & 65535,2); NEXT;
        case 4: r[0] = (int8_t)rd(r[k]+d,1); NEXT;
        case 5: r[0] = (int16_t)rd(r[k]+2*d,2); NEXT;
        case 8: t = r[0] == (u32)i; NEXT;
        case 9: if (t) { pc = at + 4 + 2*i; return; } NEXT;
        case 11: if (!t) { pc = at + 4 + 2*i; return; } NEXT;
        case 13: if (t) slot(at + 4 + 2*i); else pc = at + 2; return;
        case 15: if (!t) slot(at + 4 + 2*i); else pc = at + 2; return;
        }
        BAD;
    case 9: r[n] = (int16_t)rd(at + 4 + 2*(o & 255),2); NEXT;
    case 10: case 11: if (o >> 12 == 11) pr = at + 4; slot(at + 4 + 2*((s32)(o << 20) >> 20)); return;
    case 12:
        a = o & 255;
        switch (n) {
        case 0: wr(gbr+a,r[0] & 255,1); NEXT;
        case 1: wr(gbr+2*a,r[0] & 65535,2); NEXT;
        case 2: wr(gbr+4*a,r[0],4); NEXT;
        case 4: r[0] = (int8_t)rd(gbr+a,1); NEXT;
        case 5: r[0] = (int16_t)rd(gbr+2*a,2); NEXT;
        case 6: r[0] = rd(gbr+4*a,4); NEXT;
        case 7: r[0] = (at & ~3u) + 4 + 4*a; NEXT;
        case 8: t = !(r[0] & a); NEXT;
        case 9: r[0] &= a; NEXT;
        case 10: r[0] ^= a; NEXT;
        case 11: r[0] |= a; NEXT;
        }
        BAD;
    case 13: r[n] = rd((at & ~3u) + 4 + 4*(o & 255),4); NEXT;
    case 14: r[n] = i; NEXT;
    }
    BAD;
}

/* What the start of the result page (600038C) unpacks from the cartridge, as address, bytes and data, each to a multiple of 4. An end: address 0. */
static void result(const char *name)
{
    FILE *f = fopen(name,"wb"); u32 end[2] = {0};
    memset(touched,0,sizeof touched);
    wr(0x600381c,0x60111e4,4); pr = 0xbeef0000; pc = 0x600038c;
    while (pc != pr || pr != 0xbeef0000) step();
    for (u32 a=0, b; a<0x3f000; a=b) {          /* above is the stack */
        for (b = a; b < 0x3f000 && (touched[b] | touched[b+1] | touched[b+2] | touched[b+3]); b += 4);
        if (b == a) { b += 4; continue; }
        u8 head[8]; put16(head,0x600 + (a >> 16)); put16(head+2,a); put16(head+4,b-a >> 16); put16(head+6,b-a);
        fwrite(head,8,1,f); fwrite(sdram+a,b-a,1,f);
    }
    fwrite(end,8,1,f); fclose(f);
}
static void load_result(const char *name)
{
    FILE *f = fopen(name,"rb"); u8 head[8];
    while (fread(head,8,1,f) == 1 && head[0]) if (!fread(sdram + ((head[1] & 3) << 16 | get16(head+2)),get16(head+4) << 16 | get16(head+6),1,f)) die("short",0);
    fclose(f);
}

int main(int argc, char **argv)
{
    int end = getenv("END") ? atoi(getenv("END")) : 0;      /* go on after the course is over: 1, and as if it was won: 3. Needs RESULT then */
    if (argc < 6) return 2;
    FILE *f = fopen(argv[1],"rb"), *in = fopen(argv[2],"r"); if (!f || !in) return 2;
    fseek(f,0,SEEK_END); rom_size = ftell(f); rewind(f); rom = malloc(rom_size); if (fread(rom,1,rom_size,f) != rom_size) return 2;
    memcpy(sdram,rom+0x77800,0x9000);
    all = getenv("ALL") != 0;
    unsigned last = atoi(argv[5]); unsigned long long before = 0;
    for (int i=0; i<2; i++) { put16(frame[i]+0x1f0,atoi(argv[3])); put16(frame[i]+0x1f2,atoi(argv[4])); }
    r[15] = 0x6040000 - 64; pr = 0xdead0000; pc = 0x6001110;
    if (getenv("LOAD")) {
        f = fopen(getenv("LOAD"),"rb"); if (!f || fread(sdram,sizeof sdram,1,f) != 1 || fread(io+0x200,0x200,1,f) != 1) return 2;      /* memory, then the colours, which the end fades from */
        fclose(f); guard = 0x1000; pc = 0x6001152; r[15] -= 4;
    }
    while ((pc != pr || pr != 0xdead0000) && !(guard && !end && pc == 0x6001164)) {       /* 6001164: the course is over */
        if (pc == 0x6001164 && end & 2) for (int i=0; i<2; i++) put16(frame[i]+0x1fe,1);
        if (pc == 0x600038c && guard) { load_result(getenv("RESULT")); pc = pr; }
        if (all && pc == 0x600467a) polygon(r[13]);
        if (all && pc == 0x6004abc) {
            printf("%u,lines,%u",picture,r[13] & 255);
            for (int i=0; i<rd(r[1],1); i++) printf(",%d,%d",(int16_t)rd(r[1]+1+4*i,2),(int16_t)rd(r[1]+3+4*i,2));
            puts("");
        }
        if (all && (pc == 0x6001380 || pc == 0x6001f18)) printf("%u,sprite,%x,%d,%d,%u,%u,%u\n",picture,r[4],(int16_t)r[1],(int16_t)r[2],r[3],pc == 0x6001380 ? 256 : r[5],pc == 0x6001380 ? 256 : r[6]);
        if (pc == 0x6004b10) {
            if (getenv("START")) { f = fopen(getenv("START"),"wb"); fwrite(sdram,sizeof sdram,1,f); fwrite(io+0x200,0x200,1,f); fclose(f); if (getenv("RESULT")) result(getenv("RESULT")); return 0; }
            if (picture) fprintf(stderr,"%u %llu\n",picture,done-before);
            if (picture++ == last) break;
            if (fscanf(in,"%x",&pads) != 1) pads = 0;
            before = done;
        }
        if (pc == 0x6001234) {
            u32 keep[16], back = pr, mh = mach, ml = macl, flags = sr();
            memcpy(keep,r,sizeof r); pr = 0xbeef0000; pc = blanking;
            while (pc != 0xbeef0000) step();
            memcpy(r,keep,sizeof r); pr = back; mach = mh; macl = ml; set_sr(flags); pc = 0x6001234;
        }
        step();
        if (done - before > 50000000) die("stuck",0);
    }
    if (getenv("SAVE")) { f = fopen(getenv("SAVE"),"wb"); fwrite(sdram,sizeof sdram,1,f); fclose(f); }
    if (getenv("SHOW")) { f = fopen(getenv("SHOW"),"wb"); fwrite(frame[shown],sizeof frame[0],1,f); fclose(f); }
}
