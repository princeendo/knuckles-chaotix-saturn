/* Runs the original's special stage program at its own addresses, from the memory that tools/course.py prepares. Only what touched the 32X is
   replaced: polygons become VDP1 commands, registers are ordinary memory. tools/tunnel.py compares memory and polygons with the host.
   See docs/special.md. */
#include <janus.h>
#include <string.h>
#include "../common/disc.h"
#include "../common/pack.h"
#include "../common/music.h"
#include "../common/pad.h"
#include "../common/swap.h"
#include "planes.h"

#define VDP1REG(a) (*(volatile uint16_t *)(0x25D00000 + (a)))
#define COMMAND(n) ((volatile uint16_t *)(0x25C00000 + 32 * (n)))
enum { LIST = 1024, LISTS = 4 };                        /* commands of one picture, and the pictures on their way */
struct result {
    uint32_t magic, pal, done, status, pictures, memory, polygons, count, sum_us, worst_us, worst_at, late, most, lost, sprites, other, unpacked, outlines, between, dropped, slowest, course, over, pads, sounds;
} volatile result __attribute__((aligned(16)));

static uint8_t directory[PACK_SECTOR] __attribute__((aligned(16)));
/* A recorded run from the disc: pictures, course, 1 to go on after the course is over and 2 as if it was won, then a long for each picture.
   Without it the pads are live, and one course follows the other. */
static uint32_t test[PACK_SECTOR] __attribute__((aligned(16)));
static const uint32_t *log;
static int handed;                                      /* started by the game, which goes on after one course */
static uint16_t colours[PACK_SECTOR / 2] __attribute__((aligned(16)));
enum { THROUGH = 1, WON = 2 };
static union { struct planes data; uint8_t sectors[41 * PACK_SECTOR]; } planes __attribute__((aligned(16)));
static uint8_t registers[0x400] __attribute__((aligned(16)));            /* stands for 0x20004000, the colours from 0x200 on */
static uint16_t around[4] __attribute__((aligned(4)));                   /* stands for 0x240001FC on: the program clears a long at 0x24000200 at its end */
#define won (around + 1)                                                 /* 1 if the course was won */
__attribute__((used)) uint32_t special_blank;                                                  /* stands for 0x60001F0, the program's handler of the vertical blank */
#define RAW(p) ((volatile uint8_t *)((uint32_t)(p) | 0x20000000))
#define LOW(name) __attribute__((aligned(16), section(".lwram.bss." name)))
static uint8_t samples[512 * 1024] LOW("samples"), song[96 * 1024] LOW("song"), effect[32 * 1024] LOW("effect"), page[64 * 1024] LOW("page");
static uint32_t notes;                                                   /* bytes of song */
static struct music music;
static struct effects effects;
static volatile uint8_t asked;                                           /* an effect to begin in the next blank */
static volatile int quiet = 1, stop_at;                                  /* stop_at: fields until the song stops */
static struct pack pack;
static int ending;                                                       /* the course is over: no pictures in between, and one in each field */
static volatile uint32_t fields, changed, made, next, drawn;             /* lists made, given to VDP1, and finished by it */
static volatile int pending, drawing;
static uint8_t extra[LISTS];                            /* 1 for a picture between two steps */
static volatile uint32_t stepped;                       /* the field in which the last step's picture was given to VDP1 */
static uint8_t room[LISTS] = {0, 1, 2, 3};              /* where each list is */
static uint32_t side, at, hash;                         /* side: the list in the making */
static int between;                                     /* making a picture between two steps of the game */
static uint32_t window[3];                              /* what the list has as its window, as at 6003834 */
static cpu_perf_t perf;

static volatile int planes_on;

/* Asks for a change at the next blank when a list waits and VDP1 is free. A step's picture comes two fields after the one before, one
   between them only when it is in time: it is left out before the game gets slower.
   Not inside a blank: then it is not clear which one would count. */
static void turn(void)
{
    if (pending || drawing || !(VDP1REG(0x10) & 2) || *(volatile uint16_t *)VDP2(TVSTAT) & 8) return;
    uint32_t since = fields + 1 - stepped;
    while (next != made && extra[next % LISTS] && since > 1) { next++; drawn++; result.dropped++; }
    if (next == made || (!extra[next % LISTS] && since < (ending ? 1 : 2))) return;
    COMMAND(1)[1] = (2 + room[next % LISTS] * LIST) * 4;
    COMMAND(1)[0] = 0x100A;                             /* local origin, and on to the list */
    VDP1REG(2) = 3;
    next++;
    pending = 1;
}
/* The change has come. */
static void change(void)
{
    pending = 0;
    changed = fields;
    if (extra[(next - 1) % LISTS]) return;
    if (result.pictures > 2 && !ending && fields - stepped > 2) result.late++;
    stepped = fields;
}
static void field(void *work)
{
    (void)work;
    fields++;
    if (pending) { change(); drawing = 1; }
    if (planes_on) {
        planes_show();
        for (int i = 0; i < 256; i++) ((volatile uint16_t *)VDP2_CRAM_ADDR(0x100))[i] = ((volatile uint16_t *)RAW(registers + 0x200))[i];
    }
    if (stop_at && !--stop_at) music_stop(&music);
    if (quiet) return;
    if (asked) effects_play(&effects, asked);
    asked = 0;
    music_update(&music);
    effects_update(&effects);
}
static void sample(void *work) { (void)work; smpc_peripheral_intback_issue(); }
static void finished(void)
{
    if (!drawing && !pending) return;
    if (pending) change();                              /* the change came in the blank that had begun already */
    drawing = 0;
    drawn++;
    uint32_t lines = result.pal ? 313 : 263;
    (void)*(volatile uint16_t *)VDP2(EXTEN);            /* holds the counter for reading */
    uint32_t v = vdp2_tvmd_vcount_get();
    if (v > lines) v -= 512 - lines;
    v = (fields - changed) * lines + (v >= 224 ? v - 224 : v + lines - 224);
    if (result.pictures > 2 && v > result.slowest) result.slowest = v;
    turn();
}
static void push(int between_steps)
{
    uint8_t mask = cpu_intc_mask_get();
    cpu_intc_mask_set(15);
    extra[made % LISTS] = between_steps;
    made++;
    turn();
    cpu_intc_mask_set(mask);
}
static int read_disc(void *context, uint32_t sector, uint32_t count, void *to) { return disc_read(*(uint32_t *)context + sector, count, to); }

static uint32_t crc(const uint8_t *p, const uint8_t *end, uint32_t c) { return pack_crc(c, p, end - p); }

static void mirror(void)                                /* for emulators that dump video memory only */
{
    for (unsigned i = 0; i < sizeof result / 2; i++) ((volatile uint16_t *)VDP2_VRAM_ADDR(3, 0x1F000))[i] = ((volatile uint16_t *)&result)[i];
}

static void report(void)
{
    if (result.pictures) {                              /* the last list is drawn after the change, and seen after another one */
        while (drawn != made) ;
        VDP1REG(4) = 0;
        VDP1REG(2) = 3;
        planes_on = 0;
    }
    result.polygons = hash;
    result.memory = crc((uint8_t *)0x6008000, (uint8_t *)0x603A900, crc((uint8_t *)0x6003800, (uint8_t *)0x6003900, 0));
    result.done = 1;
    quiet = 1;
    music_mute(1);
    for (;;) { mirror(); vdp2_tvmd_vblank_in_next_wait(1); }
}

static volatile uint16_t *command(void)
{
    if (at == LIST - 1) { result.lost++; return 0; }
    return COMMAND(2 + room[side % LISTS] * LIST + at++);
}

static void begin(void)
{
    static const uint16_t clear[] = {4, 0, 0xC0, 0, 0, 0, 16, 4, 303, 4, 303, 219, 16, 219};    /* colour 0 over everything, in place of an erase */
    at = 0;
    window[2] = 0;
    volatile uint16_t *c = command();
    for (int i = 0; i < 14; i++) c[i] = clear[i];
}
static void end(void)
{
    *COMMAND(2 + room[side % LISTS] * LIST + at) = 0x8000;
    if (at > result.most) result.most = at;
}

#include "between.h"

/* A byte that the program writes to 0x4020, as the 68000 takes it at 885B90 and 927ACE. */
static void sound(void)
{
    uint32_t number = *RAW(registers + 0x20);
    if (!number) return;
    *RAW(registers + 0x20) = 0;
    result.sounds++;
    if (number < 0x80) asked = number;
    else if (number < 0x82) { planes_fade(number & 1); stop_at = 256; }
    else { quiet = number == 0x82; music_mute(quiet); }      /* pause */
}

/* The buttons as the 68000 sends them at 885B56: held, newly pressed, left or right and up or down as -1, 0 or 1. */
static uint32_t buttons(void)
{
    static uint32_t held;
    smpc_peripheral_process();
    uint32_t now = pad(handed ? 1 + HANDOVER->kept.special.pad : 1), fresh = now & ~held;
    held = now;
    result.pads |= now;
    return now << 24 | fresh << 16 | (now & 4 ? 0xFF : now >> 3 & 1) << 8 | (now & 1 ? 0xFF : now >> 1 & 1);
}

/* In place of the wait for the vertical blank at 6001232. The original's interrupt runs here, so that each run is the same. */
__attribute__((used)) void special_wait(uint32_t count)
{
    cpu_perf_stop(&perf);
    uint32_t us = cpu_perf_us_get(&perf);
    if (result.pictures && !ending) {
        result.sum_us += us;
        if (us > result.worst_us) { result.worst_us = us; result.worst_at = result.pictures; }
    }
    sound();
    int last = log && result.pictures == log[0];
    if (at > 1) {
        end();
        if (last || ending) push(0);
        else special_between();
        while (made - next > 1) ;                       /* not further ahead, the buttons would come late */
    } else {                                            /* only colours change: the picture stays */
        while (made != next) ;
        for (uint32_t from = fields; fields - from < count; ) ;
    }
    for (uint32_t i = 0; i < count; i++) if (special_blank == 0x6001280) ((void (*)(void))0x600128C)();
    *(uint32_t *)0x6003824 = 0;
    if (last) report();
    if (!ending) {
        uint32_t send = !log ? buttons() : result.pictures < PACK_SECTOR - 3 ? log[3 + result.pictures] : 0;
        memcpy(registers + 0x22, &send, 4);
        result.pictures++;
    }
    if (!log || handed) mirror();
    side = made;
    begin();
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
}

struct corner { int16_t x, y; };
struct edge { uint32_t lines, dots; };
static inline struct edge edge(struct corner a, struct corner b)
{
    int x = a.x - b.x, y = a.y - b.y;
    if (x < 0) x = -x;
    if (y < 0) y = -y;
    return (struct edge){x > y ? x : y, x + y};
}
/* Twice the dots that VDP1 writes for a shape of four corners, and what its lines cost: they go from the side da to the side bc. */
enum { LINE_COST = 16 };                                /* in dots, found by trying 8, 16 and 30 in Chevoz */
static inline uint32_t dots(struct edge ab, struct edge bc, struct edge cd, struct edge da)
{
    return ((bc.lines > da.lines ? bc.lines : da.lines) + 1) * (ab.dots + cd.dots + 2 + 2 * LINE_COST);
}
static inline void put(struct corner a, struct corner b, struct corner c, struct corner d, uint32_t colour)
{
    volatile uint16_t *to = command();
    if (!to) return;
    to[0] = 4;
    to[2] = 0xC0;
    to[3] = colour;
    to[6] = a.x; to[7] = a.y; to[8] = b.x; to[9] = b.y; to[10] = c.x; to[11] = c.y; to[12] = d.x; to[13] = d.y;
}

/* Large shapes in slices from corner to corner, level (way 1) or upright (way 0): then the lines have no steps, which VDP1 writes twice,
   and hardly cover each other. Takes the better way, or returns 0 when limit is less. */
enum { LARGE = 4500, COMMAND_COST = 80 };               /* in half dots, as dots() */
static int slices(const struct corner *q, uint32_t n, uint32_t limit, uint32_t colour)
{
    struct slice { int at, low, high; } cut[2][8];
    uint32_t cuts[2], best = 2;
    if (n > 8) return 0;
    for (uint32_t way = 0; way < 2; way++) {
        struct slice *c = cut[way];
        int a[8], x[8];                                 /* along the way of the cuts, and across it */
        uint32_t k = 0, sum = 0;
        for (uint32_t i = 0; i < n; i++) {
            a[i] = way ? q[i].y : q[i].x;
            x[i] = way ? q[i].x : q[i].y;
            uint32_t at = k;
            while (at && c[at - 1].at > a[i]) at--;
            if (at && c[at - 1].at == a[i]) continue;
            for (uint32_t m = k++; m > at; m--) c[m] = c[m - 1];
            c[at] = (struct slice){a[i], 32767, -32768};
        }
        for (uint32_t i = 0, j = n - 1; i < n; j = i++) {
            uint32_t from = a[i] < a[j] ? i : j, to = from == i ? j : i;
            int length = a[to] - a[from];
            for (uint32_t m = 0; m < k; m++) {
                if (c[m].at < a[from] || c[m].at > a[to]) continue;
                int v = c[m].at == a[from] ? x[from] : c[m].at == a[to] ? x[to]
                      : x[from] + ((2 * (x[to] - x[from]) * (c[m].at - a[from]) + length) / length >> 1);
                if (v < c[m].low) c[m].low = v;
                if (v > c[m].high) c[m].high = v;
                if (!length) { if (x[to] < c[m].low) c[m].low = x[to]; if (x[to] > c[m].high) c[m].high = x[to]; }
            }
        }
        for (uint32_t m = 0; m + 1 < k; m++) {
            uint32_t lines = c[m + 1].at - c[m].at, left = c[m].low > c[m + 1].low ? c[m].low - c[m + 1].low : c[m + 1].low - c[m].low,
                     right = c[m].high > c[m + 1].high ? c[m].high - c[m + 1].high : c[m + 1].high - c[m].high;
            if (left > lines) lines = left;
            if (right > lines) lines = right;
            sum += (lines + 1) * (c[m].high - c[m].low + c[m + 1].high - c[m + 1].low + 2 + 2 * LINE_COST) + COMMAND_COST;
        }
        cuts[way] = k;
        if (k > 1 && sum < limit) { limit = sum; best = way; }
    }
    if (best == 2) return 0;
    for (const struct slice *c = cut[best], *end = c + cuts[best] - 1; c < end; c++) {
        struct corner e, f, g, h;
        if (best) { e = (struct corner){c->low, c->at}; f = (struct corner){c->high, c->at}; g = (struct corner){c[1].high, c[1].at}; h = (struct corner){c[1].low, c[1].at}; }
        else { e = (struct corner){c->at, c->low}; f = (struct corner){c->at, c->high}; g = (struct corner){c[1].at, c[1].high}; h = (struct corner){c[1].at, c[1].low}; }
        put(e, f, g, h, colour);
    }
    return 1;
}

/* In place of the filling at 6004642: the clipped corners, and the colour twice. */
void special_polygon(const int16_t *p, uint32_t colour)
{
    uint32_t n = *(const uint32_t *)p;
    if (!n) return;
    p += 2;
    int low = p[1], high = low;
    for (uint32_t i = 1; i < n; i++) { int y = p[2 * i + 1]; if (y < low) low = y; if (y > high) high = y; }
    if (low == high) return;
    if (!between) {
        uint32_t h = hash * 31 + (colour & 255);
        for (uint32_t i = 0; i < n; i++) h = h * 31 + ((const uint32_t *)p)[i];
        hash = h;
        result.count++;
    }
    /* VDP1 draws a shape as lines from one side to the other, over each other where the sides differ. So try each corner as the first
       and both directions, and take what needs the fewest dots: 148,000 a picture instead of 250,000. */
    const struct corner *q = (const struct corner *)p;
    colour = 3 << 14 | 0x100 | (colour & 255);
    if (n == 4) {
        struct edge e = edge(q[0], q[1]), f = edge(q[1], q[2]), g = edge(q[2], q[3]), h = edge(q[3], q[0]);
        uint32_t one = dots(e, f, g, h), two = dots(f, g, h, e), less = one < two ? one : two;
        if (less > LARGE && slices(q, n, less, colour)) return;
        if (one <= two) put(q[0], q[1], q[2], q[3], colour);
        else put(q[1], q[2], q[3], q[0], colour);
        return;
    }
    if (n == 3) {                                       /* one corner twice: lines from a side to the corner, or along a side */
        struct edge e[3] = {edge(q[0], q[1]), edge(q[1], q[2]), edge(q[2], q[0])}, none = {0, 0};
        uint32_t best = ~0u, first = 0;
        for (uint32_t o = 0; o < 6; o++) {
            uint32_t a = o >> 1, b = a == 2 ? 0 : a + 1, c = b == 2 ? 0 : b + 1;
            uint32_t d = o & 1 ? dots(e[b], none, e[c], e[a]) : dots(e[a], e[b], none, e[c]);
            if (d < best) { best = d; first = o; }
        }
        if (best > LARGE && slices(q, n, best, colour)) return;
        uint32_t a = first >> 1, b = a == 2 ? 0 : a + 1, c = b == 2 ? 0 : b + 1;
        if (first & 1) put(q[b], q[c], q[c], q[a], colour); else put(q[a], q[b], q[c], q[c], colour);
        return;
    }
    if (n > 8) { result.lost++; return; }
    struct corner r[16];
    struct edge round[16];
    uint32_t best = ~0u, first = 0, turns = 0;
    for (uint32_t i = 0; i < n; i++) r[i] = r[i + n] = q[i];
    for (uint32_t i = 0; i < n; i++) round[i] = round[i + n] = edge(r[i], r[i + 1]);
    for (uint32_t o = 0; o < n; o++) {
        uint32_t sum = 0, turned = 0;
        struct edge in = round[o];
        for (uint32_t i = 1, k = 0; i + 1 < n; i += 2, k++) {
            uint32_t last = i + 2 < n ? i + 2 : n - 1;
            struct edge bc = round[o + i], cd = last == i + 1 ? (struct edge){0, 0} : round[o + i + 1], da = edge(r[o + last], r[o]);
            uint32_t one = dots(in, bc, cd, da), two = dots(bc, cd, da, in);
            if (two < one) { one = two; turned |= 1 << k; }
            sum += one;
            in = da;
        }
        if (sum < best) { best = sum; first = o; turns = turned; }
    }
    if (best > LARGE && slices(q, n, best, colour)) return;
    const struct corner *f = r + first;
    for (uint32_t i = 1; i + 1 < n; i += 2, turns >>= 1) {
        uint32_t last = i + 2 < n ? i + 2 : n - 1;
        if (turns & 1) put(f[i], f[i + 1], f[last], f[0], colour); else put(f[0], f[i], f[i + 1], f[last], colour);
    }
}

/* Pictures are unpacked into video memory the first time and stay there: a course has 71 at most, 54 KB. */
static struct picture { const int16_t *art; int16_t x, y, wide, high; uint32_t at; } pictures[256];
static uint32_t texture;
static void forget(void) { memset(pictures, 0, sizeof pictures); texture = 32 * (2 + LISTS * LIST); }

static const struct picture *unpacked(const int16_t *art)
{
    uint32_t i = (uint32_t)art >> 1 & 255;
    while (pictures[i].art && pictures[i].art != art) i = (i + 1) & 255;
    struct picture *p = &pictures[i];
    if (p->art) return p;
    int x = art[0], y = art[2] >> 8, wide = (art[1] - x + 8) & ~7, high = (art[3] >> 8) - y + 1;
    if (wide <= 0 || wide > 504 || high <= 0 || high > 255 || texture + wide * high > 0x80000 || ++result.unpacked > 200) { result.lost++; return 0; }
    *p = (struct picture){art, x, y, wide, high, texture};
    volatile uint8_t *to = (volatile uint8_t *)(0x25C00000 + texture);
    for (int k = 0; k < wide * high / 4; k++) ((volatile uint32_t *)to)[k] = 0;
    const int8_t *run = (const int8_t *)(art + 4);      /* first and last dot, row, dots. Two equal bytes end it */
    while (run[0] != run[1]) {
        int count = (run[1] - run[0]) & 255, at = (run[2] - y) * wide + run[0] - x;
        for (int k = 0; k < count; k++) to[at + k] = run[4 + k];
        run += 4 + ((count + 1) & ~1);
    }
    texture += wide * high;
    return p;
}

static void clip(void)
{
    const uint32_t *w = (const uint32_t *)0x6003834;
    if (w[0] == window[0] && w[1] == window[1] && w[2] == window[2]) return;
    volatile uint16_t *c = command();
    if (!c) return;
    memcpy(window, w, 12);
    c[0] = 8;
    c[6] = w[0] >> 16;
    c[7] = w[1] >> 8;
    c[10] = (w[0] & 0xFFFF) - 1;
    c[11] = w[2] >> 8;
}

/* One side of a picture on the screen, as the original steps through it: 16 bits of fraction, rounded down. */
static int side_of(int at, int first, int size, int scale, int turned, int *last)
{
    int low = turned ? -(first + size) : first;
    *last = (at * 65536 + (low + size) * scale) >> 16;
    return (at * 65536 + low * scale) >> 16;
}

/* At 6001380 in full size, at 6001F18 with two divisors, where 256 is full size. */
__attribute__((used)) void special_shrunk(int x, int y, uint32_t flags, const int16_t *art, uint32_t across, uint32_t down)
{
    if (!between) { result.sprites++; note_sprite(x, y, flags, art, across, down); }
    if (flags > 3) { result.other++; return; }
    if (x < -1024 || x > 1343 || y < -1024 || y > 1247 || across - 8 > 0x10000 || down - 8 > 0x10000) return;
    const struct picture *p = unpacked(art);
    if (!p) return;
    int right, bottom;
    int left = side_of(x, p->x, p->wide, across == 256 ? 65536 : 0x1000000 / across, flags & 1, &right);
    int top = side_of(y, p->y, p->high, down == 256 ? 65536 : 0x1000000 / down, flags & 2, &bottom);
    if (left >= right || top >= bottom || left >= 320 || top >= 224 || right <= 0 || bottom <= 0) return;
    clip();
    volatile uint16_t *c = command();
    if (!c) return;
    c[0] = 1 | flags << 4;
    c[2] = 0x4A0;
    c[3] = 3 << 14 | 0x100;
    c[4] = p->at >> 3;
    c[5] = (p->wide >> 3) << 8 | p->high;
    c[6] = left;
    c[7] = top;
    c[10] = right - 1;
    c[11] = bottom - 1;
}

/* Moves one end of a line into the numbers that VDP1 can take. Returns 0 when nothing of the line can be seen. */
static int inside(int *x, int *y, int u, int v)
{
    enum { FAR = 1000 };
    for (int i = 0; i < 2; i++) {
        int limit = *x < -FAR ? -FAR : *x > FAR ? FAR : *x;
        if (limit != *x) {
            if (*x < 0 ? u < -FAR : u > FAR) return 0;
            *y += (v - *y) * (limit - *x) / (u - *x);
            *x = limit;
        }
        int t = *x; *x = *y; *y = t;                    /* the same for the other direction */
        t = u; u = v; v = t;
    }
    return 1;
}

/* At 6004ABC: a closed outline, the walls in courses 6 to 11. */
__attribute__((used)) void special_lines(const uint8_t *p, uint32_t colour)
{
    int n = *p++;
    int16_t corner[64][2];
    if (n > 64) { result.other++; return; }
    memcpy(corner, p, 4 * n);
    if (!between) {
        uint32_t h = hash * 31 + (colour & 255);
        for (int i = 0; i < n; i++) h = h * 31 + *(uint32_t *)corner[i];
        hash = h;
        result.outlines++;
    }
    clip();
    for (int i = 0, k = n - 1; i < n; k = i++) {
        int x = corner[k][0], y = corner[k][1], u = corner[i][0], v = corner[i][1];
        if (x < 16 && u < 16 || x > 303 && u > 303 || y < 4 && v < 4 || y > 219 && v > 219) continue;
        if (!inside(&x, &y, u, v) || !inside(&u, &v, x, y)) continue;
        volatile uint16_t *c = command();
        if (!c) return;
        c[0] = 6;
        c[2] = 0x4C0;
        c[3] = 3 << 14 | 0x100 | (colour & 255);
        c[6] = x; c[7] = y; c[8] = u; c[9] = v;
    }
}
__attribute__((used)) void special_sprite(int x, int y, uint32_t flags, const int16_t *art) { special_shrunk(x, y, flags, art, 256, 256); }
__attribute__((used)) void special_other(void) { result.other++; }

/* At 6001164: the course is over, and the program fades out. Then it shows a page if the course was won. */
__attribute__((used)) void special_end(void)
{
    if (log && !(log[2] & THROUGH)) report();
    if (log && log[2] & WON) *(volatile uint16_t *)RAW(won) = 1;
    ending = 1;
}
/* In place of 600038C: what it unpacks for that page is on the disc. Address, bytes, data, and a 0 at the end. */
__attribute__((used)) void special_page(void)
{
    for (const uint32_t *p = (const uint32_t *)page; p[0]; p += 2 + p[1] / 4) memcpy((void *)p[0], p + 2, p[1]);
    forget();                                           /* other pictures at the same addresses */
}
static void get(const char *name, uint32_t number, void *to, uint32_t space, uint32_t *size);
/* Back to the game with the result. */
static void leave(void)
{
    uint32_t size;
    quiet = 1;
    music_mute(1);
    while (drawn != made) ;
    get("GAME", ~0u, samples, sizeof samples, &size);
    HANDOVER->kept.passed = *(volatile uint16_t *)RAW(won);
    HANDOVER->kept.magic = TO_GAME;
    swap_run(samples, HANDOVER);
}
/* The program comes back. What it did last it did on its own stack, which the next course replaces. */
extern void special_restart(uint32_t course) __attribute__((noreturn));
__attribute__((used)) void special_over(void)
{
    result.over++;
    if (handed) leave();
    if (log) report();
    uint32_t number = result.course;
    if (*(volatile uint16_t *)RAW(won) && ++number == 12) number = 6;       /* as at 927A16 */
    special_restart(number);
}

/* The original's routines keep what ours may change. */
#define KEEP(name, before, after) __asm__(".text\n.align 2\n.global _" #name "_entry\n_" #name "_entry:\n" \
    "sts.l pr,@-r15\nmov.l r1,@-r15\nmov.l r2,@-r15\nmov.l r3,@-r15\nmov.l r4,@-r15\nmov.l r5,@-r15\nmov.l r6,@-r15\nmov.l r7,@-r15\n" before \
    "mov.l 1f,r0\njsr @r0\nnop\n" after \
    "mov.l @r15+,r7\nmov.l @r15+,r6\nmov.l @r15+,r5\nmov.l @r15+,r4\nmov.l @r15+,r3\nmov.l @r15+,r2\nmov.l @r15+,r1\nlds.l @r15+,pr\nrts\nnop\n" \
    ".align 2\n1: .long _" #name "\n"); extern void name##_entry(void)
KEEP(special_wait, "mov r2,r4\n", "");
KEEP(special_sprite, "mov r4,r7\nmov r1,r4\nmov r2,r5\nmov r3,r6\n", "");
KEEP(special_shrunk, "mov.l r6,@-r15\nmov.l r5,@-r15\nmov r4,r7\nmov r1,r4\nmov r2,r5\nmov r3,r6\n", "add #8,r15\n");
KEEP(special_lines, "mov r1,r4\nmov r13,r5\n", "");
KEEP(special_other, "", "");
KEEP(special_page, "", "");
/* The first instructions at 6001164, then back behind them. */
__asm__(".text\n.align 2\n.global _special_end_entry\n_special_end_entry:\nmov.l 1f,r0\njsr @r0\nnop\nmov.l 2f,r1\nmov.l 3f,r2\nmov.l r1,@r2\nmov #1,r1\nmov #-1,r2\nextu.b r2,r2\nmov #18,r3\nmov.l 4f,r0\njmp @r0\nnop\n"
    ".align 2\n1: .long _special_end\n2: .long 0x6001314\n3: .long _special_blank\n4: .long 0x6001172\n");
extern void special_end_entry(void);
/* On a stack above everything: the program's own lies in the memory that a course replaces. */
__asm__(".text\n.align 2\n.global _special_restart\n_special_restart:\nmov.l 1f,r15\nmov.l 2f,r0\njmp @r0\nnop\n.align 2\n1: .long 0x6100000\n2: .long _special_play\n");
/* On the way into 6005E40 and 6005E4C: the walls are in the list of shapes and objects follow, and flat sprites follow. */
__asm__(".text\n.align 2\n.global _special_objects_entry\n_special_objects_entry:\nsts.l pr,@-r15\nmov.l 1f,r0\njsr @r0\nmov r14,r4\nlds.l @r15+,pr\nmov.l 2f,r0\njmp @r0\nnop\n.align 2\n1: .long _special_seen\n2: .long 0x6005E40\n"
    ".global _special_flat_entry\n_special_flat_entry:\nmov.l 1f,r0\nmov.l r0,@r0\nmov.l 2f,r0\njmp @r0\nnop\n.align 2\n1: .long _special_flat\n2: .long 0x6005E4C\n");
extern void special_objects_entry(void), special_flat_entry(void);

static void jump(uint32_t from, void (*to)(void))       /* mov.l to,r0; jmp @r0 */
{
    uint16_t *p = (uint16_t *)from;
    *p++ = 0xD001;
    *p++ = 0x402B;
    *p++ = 9;
    if (!(from & 2)) *p++ = 9;
    *(uint32_t *)p = (uint32_t)to;
}

static void patch(void)
{
    static const uint16_t polygon[] = {0x6483, 0xD002, 0x400B, 0x65D3, 0xA074, 9, 9};     /* special_polygon(r8, r13), then to the end at 6004736 */
    memcpy((void *)0x6004642, polygon, sizeof polygon);
    *(uint32_t *)0x6004650 = (uint32_t)special_polygon;
    jump(0x6001232, special_wait_entry);
    jump(0x6001380, special_sprite_entry);
    jump(0x6001F18, special_shrunk_entry);
    jump(0x6004A82, special_other_entry);               /* dots: no course has them in the runs so far */
    jump(0x6004ABC, special_lines_entry);
    jump(0x6001164, special_end_entry);
    jump(0x6004690, special_page_entry);
    jump(0x6004670, special_objects_entry);             /* room in the filling that is not used any more */
    jump(0x6004680, special_flat_entry);
    static const uint16_t objects[] = {0xB000 | ((0x4670 - 0x4B34) / 2 & 0xFFF), 9, 9}, flat[] = {0xB000 | ((0x4680 - 0x4B4C) / 2 & 0xFFF), 9, 9};
    memcpy((void *)0x6004B30, objects, 6);
    memcpy((void *)0x6004B48, flat, 6);
    *(uint16_t *)0x6004BA0 = *(uint16_t *)0x6006172 = *(uint16_t *)0x60065E8 = 9;       /* waits for the other processors */
    for (uint32_t *p = (uint32_t *)0x6001000; p < (uint32_t *)0x6008000; p++) {
        if (*p - 0x20004000 < sizeof registers) *p += ((uint32_t)registers | 0x20000000) - 0x20004000;
        if (*p == 0x240001FE) *p = (uint32_t)RAW(won);
        if (*p == 0x60001F0) *p = (uint32_t)&special_blank;
    }
    *(uint32_t *)0x600762C = (uint32_t)RAW(won + 1);
    *(uint16_t *)0x6007614 = 0x4690 - 0x75F2;           /* the distance to 600038C */
    *(uint32_t *)0x603FFBC = (uint32_t)special_over;
    cpu_cache_purge();
}

void user_init(void)
{
    vdp2_tvmd_display_res_set(VDP2_TVMD_INTERLACE_NONE, VDP2_TVMD_HORZ_NORMAL_A, VDP2_TVMD_VERT_224);
    vdp2_cram_mode_set(VDP2_CRAM_MODE_1);
    vdp2_vram_control_set(&(vdp2_vram_ctl_t){.vram_mode = VDP2_VRAM_CTL_MODE_PART_BANK_BOTH});
    vdp2_tvmd_display_set();
    vdp_sync_vblank_in_set(field, 0);
    smpc_peripheral_init();
    vdp_sync_vblank_out_set(sample, 0);
}

static void need(int status) { if (status) { result.status = status; report(); } }
static void get(const char *name, uint32_t number, void *to, uint32_t space, uint32_t *size)
{
    char id[5] = {name[0], name[1], name[2], name[3], 0};
    if (number != ~0u) { id[2] = "0123456789ABCDEF"[number >> 4]; id[3] = "0123456789ABCDEF"[number & 15]; }
    need(pack_load(&pack, id, to, space, size));
}

/* One course from its start. Never comes back: the end is special_over. */
__attribute__((used, noreturn)) void special_play(uint32_t number)
{
    quiet = 1;
    stop_at = 0;
    music_stop(&music);
    if (result.over) {                                  /* an empty picture, drawn and then shown */
        for (int i = 0; i < 2; i++) { side = made; begin(); end(); push(0); while (drawn != made) ; }
        planes_on = 0;
        *(volatile uint16_t *)0x25F80020 = 0;           /* the planes off. Not with vdp2_sync, which also takes VDP1 over */
    }
    result.course = number;
    get("P_00", number, colours, sizeof colours, NULL);
    get("C_00", number, (void *)0x6001000, 0x3F000, NULL);
    if (handed) {
        const struct special *s = &HANDOVER->kept.special;
        if (s->who) {                                   /* course.py made them all with Knuckles. Place, bytes, data of what differs */
            get("I_00", s->who, samples, sizeof samples, NULL);
            for (const uint32_t *p = (const uint32_t *)samples; p[0]; p += 2 + p[1] / 4) memcpy(p[0] < 0x6040000 ? (void *)p[0] : (uint8_t *)colours + (p[0] - 0x6040000), p + 2, p[1]);
        }
        *(uint8_t *)0x6007DF0 = s->rings && s->rings < 200 ? s->rings : 200;
    }
    for (int i = 0; i < 256; i++) ((volatile uint16_t *)RAW(registers + 0x200))[i] = colours[i];
    *(volatile uint16_t *)RAW(won) = 0;
    special_blank = 0x6001280;
    patch();
    planes_reset();
    forget();
    step = steps[0].flats = special_flat = 0;
    ending = between = 0;
    result.pictures = 0;
    music_start(&music, NULL, 0, song, notes, result.pal);
    music_mute(0);
    asked = 0;
    quiet = 0;
    planes_on = 1;
    *(volatile uint16_t *)0x25F80020 = 3;
    side = made;
    begin();
    cpu_perf_clear(&perf);
    cpu_perf_start(&perf);
    /* Into the original's main loop, on its own stack. */
    __asm__ volatile("mov %0,r15\njmp @%1\nnop" : : "r"(0x603FFBC), "r"(0x6001152));
    for (;;) ;
}

void main(void)
{
    static uint32_t start;
    uint32_t bytes;
    result.magic = 0x4B435350;
    result.pal = *(volatile uint16_t *)VDP2(TVSTAT) & 1;
    handed = HANDOVER->kept.magic == TO_SPECIAL;
    HANDOVER->kept.magic = 0;
    disc_init();
    cpu_perf_init();                                    /* after disc_init: the other way round its interrupt was not counted */
    music_init();
    if (disc_find("SPECIAL.PAK", &start, &bytes)) need(PACK_IO);
    need(pack_open(&pack, read_disc, &start, bytes, directory));
    if (!pack_load(&pack, "TEST", test, sizeof test, NULL)) log = test;
    get("PLAN", ~0u, &planes, sizeof planes, NULL);
    get("PAGE", ~0u, page, sizeof page, NULL);
    get("FX_D", ~0u, effect, sizeof effect, NULL);
    get("FX_W", ~0u, samples, sizeof samples, &bytes);
    effects_start(&effects, samples, bytes, effect, result.pal);
    get("N_14", ~0u, song, sizeof song, &notes);
    get("W_14", ~0u, samples, sizeof samples, &bytes);
    music_copy(0, samples, bytes);

    planes_start(&planes.data);
    vdp2_sprite_priority_set(3, 4);
    vdp2_regs_get()->spctl = 0;                         /* type 0: two priority bits, 11 colour bits */
    vdp2_scrn_back_color_set(VDP2_VRAM_ADDR(3, 0x1FFFE), (rgb1555_t){.raw = 0x8000});
    vdp2_sync();
    vdp2_sync_wait();
    *(volatile uint16_t *)0x25F80020 = 0;
    static const uint16_t frame[] = {16 * 2, 4, 303 * 2, 219};      /* black outside for both planes, sprites of the Genesis there */
    for (int i = 0; i < 4; i++) ((volatile uint16_t *)0x25F800C0)[i] = frame[i];
    *(volatile uint16_t *)0x25F800D0 = 0x0303;
    static const uint16_t setup[2][16] = {{9, 0, 0, 0, 0, 0, 0, 0, 0, 0, 319, 223}, {0x8000}};      /* clip, then the end: VDP1 draws in every field until the first list is ready */
    for (int i = 0; i < 32; i++) COMMAND(0)[i] = setup[i / 16][i % 16];
    VDP1REG(0) = VDP1REG(6) = VDP1REG(8) = 0;
    VDP1REG(10) = 320 / 8 << 9 | 223;
    VDP1REG(4) = 2;                                     /* draw after each change */
    vdp2_tvmd_vblank_in_next_wait(3);                   /* what was drawn before is done, and its interrupt is forgotten */
    scu_ic_status_chg(~(SCU_IC_IST_SPRITE_END | SCU_IC_IST_TIMER_0), 0);
    scu_ic_ihr_set(SCU_IC_INTERRUPT_SPRITE_END, finished);
    scu_ic_ihr_set(SCU_IC_INTERRUPT_TIMER_0, turn);         /* for what came ready inside the blank */
    *(volatile uint32_t *)0x25FE0090 = 4;               /* lines after the blank */
    *(volatile uint32_t *)0x25FE0098 = 1;
    scu_ic_mask_chg(~(SCU_IC_MASK_SPRITE_END | SCU_IC_MASK_TIMER_0), 0);
    special_play(handed ? HANDOVER->kept.special.course : log ? log[1] : 0);
}
